// modules: the game's image, libViceHook.so, kerosene's own copy and other linux libraries, by their load address
#pragma once

#include <string>

#include <windows.h>

namespace kero::modules {

/** this copy of kerosene: its load address */
HMODULE self();

/** the game's image (getGameBase) */
HMODULE game();

/** the process's own program (pengvin's): what GetModuleHandle(null) is */
HMODULE process();

/** libViceHook.so */
HMODULE vicehook();

/**
 * the module an address is in
 *
 * @param address the address
 *
 * @returns {HMODULE} its module, or null
 */
HMODULE at(const void* address);

/**
 * the dlopen handle of a linux library, with no reference taken: good while the library stays
 *
 * @param module the library's load address
 *
 * @returns {void*} the handle, null for the game's image or what isn't a library
 */
void* handleOf(HMODULE module);

/**
 * take a reference on a module, as LoadLibrary and GetModuleHandleEx do
 *
 * @param module the module
 * @param pin whether it stays for good
 *
 * @returns {bool} false when it isn't a module (the game's image and the program need none: true)
 */
bool take(HMODULE module, bool pin);

/**
 * a module's file as windows names it: the program, the game's exe, kerosene's plugin file (not the copy it runs from)
 *
 * @param module the module
 *
 * @returns {std::string} its linux path, or ""
 */
std::string fileOf(HMODULE module);

/** ViceHook's folder (where its log is), without a / at the end */
std::string vicehookDir();

}  // namespace kero::modules
