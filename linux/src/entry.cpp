// kerosene's DllMain, as ViceHook for linux starts and ends a plugin
//
// ViceHookOnLoad is the attach. the detach comes with the library's going, its last reference given back (ViceHook's,
// or a thread's: FreeLibraryAndExitThread), as on windows. destructor functions run before the static objects' (as
// DllMain's detach runs before the c runtime's), so kerosene's statics are all still there for it
#include <windows.h>

// src/main.cpp
BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved);

namespace {

bool g_attached = false;

__attribute__((destructor)) void detach() {
    if (!g_attached) return;
    g_attached = false;
    // null: a FreeLibrary, not the end of the process. at the game's end ViceHook unloads its plugins first
    DllMain(vhThisModule(), DLL_PROCESS_DETACH, nullptr);
}

}  // namespace

extern "C" __attribute__((visibility("default"))) void ViceHookOnLoad() {
    if (g_attached) return;
    g_attached = true;
    DllMain(vhThisModule(), DLL_PROCESS_ATTACH, nullptr);
}
