// windows paths as linux has them
#pragma once

#include <string>

namespace kero::paths {

/**
 * a windows path as a linux one: utf-8, \ as /, and found whatever its case
 *
 * a part that isn't there as written is looked for in its folder without regard to case, as windows finds it. the
 * parts after the first one found in no case are kept as written, for a file or folder about to be made
 *
 * @param path the path, wide
 *
 * @returns {std::string} the linux path
 */
std::string native(const wchar_t* path);

/** the same for a narrow (utf-8) path */
std::string native(const char* path);

/**
 * a linux path as windows shows one: wide, with \ between its parts
 *
 * @param path the linux path
 *
 * @returns {std::wstring} the path kerosene sees
 */
std::wstring windows(const std::string& path);

}  // namespace kero::paths
