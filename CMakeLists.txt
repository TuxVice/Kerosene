cmake_minimum_required(VERSION 3.21)
project(Kerosene VERSION 0.15.5 LANGUAGES C CXX ASM)

# the Kerosene release this port follows (the upstream branch)
set(KEROSENE_UPSTREAM "0.15.5-alpha")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "Kerosene for Linux builds for x86-64 Linux only (build.bat and the Makefile make the Windows build)")
endif()

option(KEROSENE_TESTS "build the Linux layer's tests" ON)
option(KEROSENE_LAB "build the developer lab in (src/lab.cpp): never ship it" OFF)

# ---- the ViceHook for Linux sdk: its include/ and lib/libViceHook.so ----------------------------------------------
set(VICEHOOK_SDK "${CMAKE_CURRENT_SOURCE_DIR}/../ViceHook/dist/sdk" CACHE PATH "the ViceHook for Linux sdk folder")
if(NOT EXISTS "${VICEHOOK_SDK}/include/vicehook/main.h" OR NOT EXISTS "${VICEHOOK_SDK}/lib/libViceHook.so")
  message(FATAL_ERROR "no ViceHook for Linux sdk at ${VICEHOOK_SDK}: build and install ViceHook, or pass -DVICEHOOK_SDK=<dir>")
endif()
# a newer sdk header may bring new exports: configure again when it changes
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${VICEHOOK_SDK}/include/vicehook/main.h")
add_library(vicehook SHARED IMPORTED GLOBAL)
set_target_properties(vicehook PROPERTIES
  IMPORTED_LOCATION "${VICEHOOK_SDK}/lib/libViceHook.so"
  IMPORTED_NO_SONAME OFF
  INTERFACE_INCLUDE_DIRECTORIES "${VICEHOOK_SDK}/include")

set(KERO_WARNINGS -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  # a library whose inline statics are gnu unique objects can't be unloaded, and a plugin reload needs it gone
  set(KERO_NO_UNIQUE -fno-gnu-unique)
endif()

# ---- the Linux layer: win32 over ViceHook for Linux and the c library ----------------------------------------------
# plain Linux code (no _WIN32), with the stand-in headers in linux/include for the types it shares with Kerosene
# objects, not an archive: what the tests link too, so the entry ViceHook calls is apart (keroentry)
file(GLOB_RECURSE KERO_LINUX_SOURCES CONFIGURE_DEPENDS linux/src/*.cpp)
list(REMOVE_ITEM KERO_LINUX_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/linux/src/entry.cpp)
add_library(kerolinux OBJECT ${KERO_LINUX_SOURCES} linux/src/win32/resources.S)
target_include_directories(kerolinux PUBLIC linux/include "${VICEHOOK_SDK}/include")
target_compile_options(kerolinux PRIVATE $<$<COMPILE_LANGUAGE:CXX>:${KERO_WARNINGS} ${KERO_NO_UNIQUE}>)
add_library(keroentry OBJECT linux/src/entry.cpp)
target_include_directories(keroentry PRIVATE linux/include "${VICEHOOK_SDK}/include")
target_compile_options(keroentry PRIVATE ${KERO_WARNINGS} ${KERO_NO_UNIQUE})
# the resources Kerosene.rc builds into Kerosene.asi on windows: .incbin finds them under src/
set_source_files_properties(linux/src/win32/resources.S PROPERTIES
  COMPILE_OPTIONS "-Wa,-I${CMAKE_CURRENT_SOURCE_DIR}/src"
  OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/npcclothes/list.bin;${CMAKE_CURRENT_SOURCE_DIR}/src/npcclothes/pics.bin")

# ---- the plugin: Kerosene.so --------------------------------------------------------------------------------------
# what build.bat builds: src/*.cpp, and the four hook sources beside them
file(GLOB KERO_SOURCES CONFIGURE_DEPENDS src/*.cpp)
list(APPEND KERO_SOURCES
  src/barber/sync_hook.cpp
  src/drivetrain/vehicle_audio.cpp
  src/nails/hand_mix.cpp
  src/npcclothes/kit_hook.cpp)
add_library(Kerosene SHARED ${KERO_SOURCES})
set_target_properties(Kerosene PROPERTIES PREFIX "" OUTPUT_NAME Kerosene)
# the upstream sources see linux/include/kerosene_linux.h first: linux's own headers, then _WIN32
target_compile_options(Kerosene PRIVATE
  -include "${CMAKE_CURRENT_SOURCE_DIR}/linux/include/kerosene_linux.h"
  -w ${KERO_NO_UNIQUE})
target_include_directories(Kerosene PRIVATE "${VICEHOOK_SDK}/include/vicehook" src include)
if(KEROSENE_LAB)
  target_compile_definitions(Kerosene PRIVATE KEROSENE_LAB)
endif()
target_link_libraries(Kerosene PRIVATE kerolinux keroentry vicehook)
set(KERO_EXPORTS ${CMAKE_CURRENT_SOURCE_DIR}/linux/exports.map)
target_link_options(Kerosene PRIVATE -Wl,-z,defs -Wl,--version-script=${KERO_EXPORTS})
set_property(TARGET Kerosene APPEND PROPERTY LINK_DEPENDS ${KERO_EXPORTS})
# no rpath: the loader finds libViceHook.so by its soname, among what the game has loaded already
set_target_properties(Kerosene PROPERTIES SKIP_BUILD_RPATH ON)

# ---- tests -----------------------------------------------------------------------------------------------------
if(KEROSENE_TESTS)
  enable_testing()
  find_package(Threads REQUIRED)

  # the guard pengvin gives vicehook, for tests that run outside the game
  add_library(kerotestsupport STATIC tests/support/guard.cpp)
  target_include_directories(kerotestsupport PUBLIC tests "${VICEHOOK_SDK}/include")
  target_compile_options(kerotestsupport PRIVATE ${KERO_WARNINGS})

  add_executable(test_seh_try tests/linux/seh/try.test.cpp linux/src/seh/try.cpp)
  target_include_directories(test_seh_try PRIVATE linux/include)
  target_link_libraries(test_seh_try PRIVATE kerotestsupport Threads::Threads)
  target_compile_options(test_seh_try PRIVATE ${KERO_WARNINGS})
  add_test(NAME seh.try COMMAND test_seh_try)

  # the win32 layer, whole, over a ViceHook of the tests' own (tests/support/vicehook.cpp)
  add_library(unloadable SHARED tests/support/unloadable.cpp)
  foreach(area text paths system kept handles threads modules)
    add_executable(test_win32_${area} tests/linux/win32/${area}.test.cpp tests/support/vicehook.cpp $<TARGET_OBJECTS:kerolinux>)
    target_include_directories(test_win32_${area} PRIVATE linux/include linux/src/win32)
    target_link_libraries(test_win32_${area} PRIVATE kerotestsupport Threads::Threads dl)
    target_compile_options(test_win32_${area} PRIVATE ${KERO_WARNINGS})
  endforeach()
  add_dependencies(test_win32_threads unloadable)
  foreach(area text paths system kept handles)
    add_test(NAME win32.${area} COMMAND test_win32_${area})
  endforeach()
  add_test(NAME win32.threads COMMAND test_win32_threads $<TARGET_FILE:unloadable>)
  add_test(NAME win32.modules COMMAND test_win32_modules ${CMAKE_CURRENT_SOURCE_DIR})

  # checks over the upstream sources
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  add_test(NAME seh.clobbers COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tests/linux/seh/clobbers.test.py
                                     ${CMAKE_CURRENT_SOURCE_DIR}/src)
  add_test(NAME headers COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tests/linux/headers.test.py
                                ${CMAKE_CURRENT_SOURCE_DIR})
endif()

# ---- the package: plugins/ for ViceHook's package folder ---------------------------------------------------------
install(TARGETS Kerosene LIBRARY DESTINATION plugins)
