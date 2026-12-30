// text between windows' wide strings (utf-32 here, wchar_t being 4 bytes) and utf-8
#pragma once

#include <cstddef>
#include <string>

namespace kero::text {

/**
 * a wide string as utf-8
 *
 * @param in the text
 * @param n its length, or npos up to its 0
 * @param bad set when a character can't be encoded (a lone surrogate, past U+10FFFF): it becomes U+FFFD
 *
 * @returns {std::string} the utf-8
 */
std::string utf8(const wchar_t* in, size_t n = std::string::npos, bool* bad = nullptr);

/**
 * utf-8 as a wide string
 *
 * @param in the text
 * @param n its length, or npos up to its 0
 * @param bad set when a byte isn't valid utf-8: each such byte becomes U+FFFD
 *
 * @returns {std::wstring} the wide text
 */
std::wstring wide(const char* in, size_t n = std::string::npos, bool* bad = nullptr);

inline std::string utf8(const std::wstring& in) { return utf8(in.data(), in.size()); }
inline std::wstring wide(const std::string& in) { return wide(in.data(), in.size()); }

}  // namespace kero::text
