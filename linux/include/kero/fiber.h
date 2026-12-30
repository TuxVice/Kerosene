/**
 * which of kerosene's scripts runs, for GetCurrentFiber
 *
 * ViceHook runs every script on the script thread, a fiber each, and switches only in scriptWait. kerosene_linux.h
 * sends kerosene's scriptRegister and scriptWait (WAIT too) here: a script's own start and each wait's return say it
 * runs again, a wait says it doesn't. off kerosene's scripts (a keyboard handler, another thread) none runs
 */
#pragma once

#include <vicehook/main.h>

namespace kero::fiber {

/**
 * scriptRegister, keeping track of the script
 *
 * @param module the plugin
 * @param main the script
 */
void add(HMODULE module, void (*main)());

/**
 * scriptWait, keeping track of the script
 *
 * @param ms how long
 */
void wait(DWORD ms);

/** the script running now: one of kerosene's, or null */
void* current();

}  // namespace kero::fiber
