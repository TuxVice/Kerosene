// a library that ends its thread and lets itself go, as kerosene's unload thread does with FreeLibraryAndExitThread
// (tests/linux/win32/threads.test.cpp): it calls the layer through the pointer it's given, linking nothing of it
#include <dlfcn.h>

namespace {

using Exit = void (*)(void* module, unsigned code);

}  // namespace

/**
 * a thread's start: FreeLibraryAndExitThread on this library, with 7 as the thread's code
 *
 * @param exit the layer's FreeLibraryAndExitThread
 *
 * @returns {unsigned} never
 */
extern "C" __attribute__((visibility("default"))) unsigned unloadableRun(void* exit) {
    static char here;
    Dl_info info{};
    dladdr(&here, &info);
    reinterpret_cast<Exit>(exit)(info.dli_fbase, 7);
    return 1;
}
