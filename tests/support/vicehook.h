/**
 * ViceHook as the linux layer's tests need it (vicehook.cpp): its folder, the keys and the window as a test sets them,
 * and no game
 */
#pragma once

#include <string>
#include <vector>

namespace kero::test::vicehook {

/** ViceHook's folder: getLogPath names its log in it */
inline std::string folder = "/tmp";

/** each line logged */
inline std::vector<std::string> logged;

/** the keys held now, by virtual-key code */
inline bool keys[256] = {};

/** the game's window: 0 x 0 before its first frame */
inline int width = 0, height = 0;

/** whether the game is in front */
inline bool inView = true;

}  // namespace kero::test::vicehook
