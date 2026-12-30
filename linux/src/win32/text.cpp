// text: utf-8 and wide strings, case, and the msvc string and format functions kerosene uses
#include "text.h"

#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cwchar>
#include <cwctype>
#include <strings.h>

#include <windows.h>

namespace kero::text {

std::string utf8(const wchar_t* in, size_t n, bool* bad) {
    std::string out;
    if (!in) return out;
    if (n == std::string::npos) n = wcslen(in);
    out.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        uint32_t c = static_cast<uint32_t>(in[i]);
        if ((c >= 0xD800 && c <= 0xDFFF) || c > 0x10FFFF) {
            if (bad) *bad = true;
            c = 0xFFFD;
        }
        if (c < 0x80) {
            out += static_cast<char>(c);
        } else if (c < 0x800) {
            out += static_cast<char>(0xC0 | (c >> 6));
            out += static_cast<char>(0x80 | (c & 0x3F));
        } else if (c < 0x10000) {
            out += static_cast<char>(0xE0 | (c >> 12));
            out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (c & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (c >> 18));
            out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (c & 0x3F));
        }
    }
    return out;
}

std::wstring wide(const char* in, size_t n, bool* bad) {
    std::wstring out;
    if (!in) return out;
    if (n == std::string::npos) n = strlen(in);
    out.reserve(n);
    const auto* s = reinterpret_cast<const unsigned char*>(in);
    for (size_t i = 0; i < n;) {
        const unsigned char b = s[i];
        uint32_t c = 0;
        size_t more = 0;
        if (b < 0x80) c = b;
        else if ((b & 0xE0) == 0xC0) c = b & 0x1F, more = 1;
        else if ((b & 0xF0) == 0xE0) c = b & 0x0F, more = 2;
        else if ((b & 0xF8) == 0xF0) c = b & 0x07, more = 3;
        else more = 4;  // a stray continuation byte or 0xF8 and up
        bool ok = more < 4 && i + more < n;
        for (size_t k = 1; ok && k <= more; ++k) {
            if ((s[i + k] & 0xC0) != 0x80) ok = false;
            else c = (c << 6) | (s[i + k] & 0x3F);
        }
        // overlong forms and surrogates are not utf-8 either
        static const uint32_t least[] = {0, 0x80, 0x800, 0x10000};
        if (ok && more && (c < least[more] || (c >= 0xD800 && c <= 0xDFFF) || c > 0x10FFFF)) ok = false;
        if (!ok) {
            if (bad) *bad = true;
            out += static_cast<wchar_t>(0xFFFD);
            ++i;
            continue;
        }
        out += static_cast<wchar_t>(c);
        i += more + 1;
    }
    return out;
}

}  // namespace kero::text

namespace {

constexpr int kTruncated = 80;  // msvc's STRUNCATE: the text was cut to fit

/**
 * a wide string or utf-8 copied into a caller's buffer, as the win32 conversions do
 *
 * @param from what to copy
 * @param count its length
 * @param out the buffer, or null with size 0 to ask for the length
 * @param size the buffer's length
 *
 * @returns {int} the length copied or needed, 0 when it doesn't fit (ERROR_INSUFFICIENT_BUFFER)
 */
template <typename C>
int give(const C* from, size_t count, C* out, int size) {
    if (size == 0) return static_cast<int>(count);
    if (!out || size < 0 || count > static_cast<size_t>(size)) {
        SetLastError(ERROR_INSUFFICIENT_BUFFER);
        return 0;
    }
    std::memcpy(out, from, count * sizeof(C));
    return static_cast<int>(count);
}

/**
 * an msvc format as glibc reads it
 *
 * in msvc's wide functions %s and %c take wide text and %S and %C narrow, the other way round from glibc; %hs and %hc
 * are always narrow and %ls and %lc always wide. long is 32 bits on windows, so %ld, %lu and %lx read an int. %I64 is
 * %ll, %I32 nothing and %I alone the size of a pointer
 *
 * @param in the format
 * @param wide whether it's for a wide function
 *
 * @returns {std::wstring} glibc's form of it
 */
std::wstring msvcFormat(const wchar_t* in, bool wide) {
    std::wstring out;
    for (const wchar_t* p = in; *p;) {
        if (*p != L'%') {
            out += *p++;
            continue;
        }
        out += *p++;
        if (*p == L'%') {
            out += *p++;
            continue;
        }
        while (*p && wcschr(L"-+ #0123456789.*", *p)) out += *p++;
        std::wstring size;
        if (p[0] == L'I' && p[1] == L'6' && p[2] == L'4') size = L"ll", p += 3;
        else if (p[0] == L'I' && p[1] == L'3' && p[2] == L'2') p += 3;
        else if (p[0] == L'I') size = L"z", p += 1;
        else if (p[0] == L'h' && p[1] == L'h') size = L"hh", p += 2;
        else if (p[0] == L'l' && p[1] == L'l') size = L"ll", p += 2;
        else if (*p == L'h' || *p == L'l' || *p == L'z' || *p == L'j' || *p == L't' || *p == L'L') size = *p++;
        const wchar_t conv = *p;
        if (!conv) break;
        ++p;
        if (conv == L's' || conv == L'c' || conv == L'S' || conv == L'C') {
            const bool upper = conv == L'S' || conv == L'C';
            const bool isWide = size == L"l" || (size != L"h" && (wide != upper));
            out += isWide ? L"l" : L"";
            out += static_cast<wchar_t>(std::towlower(conv));
            continue;
        }
        if (size == L"l" && wcschr(L"diouxX", conv)) size.clear();
        out += size;
        out += conv;
    }
    return out;
}

std::string msvcFormat(const char* in) { return kero::text::utf8(msvcFormat(kero::text::wide(in).c_str(), false)); }

}  // namespace

int MultiByteToWideChar(UINT codePage, DWORD flags, LPCSTR in, int inSize, LPWSTR out, int outSize) {
    if (!in || inSize == 0 || (codePage != CP_UTF8 && codePage != CP_ACP)) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }
    const size_t n = inSize < 0 ? strlen(in) + 1 : static_cast<size_t>(inSize);
    bool bad = false;
    const std::wstring w = kero::text::wide(in, n, &bad);
    if (bad && (flags & MB_ERR_INVALID_CHARS)) {
        SetLastError(1113);  // ERROR_NO_UNICODE_TRANSLATION
        return 0;
    }
    return give(w.data(), w.size(), out, outSize);
}

int WideCharToMultiByte(UINT codePage, DWORD flags, LPCWSTR in, int inSize, LPSTR out, int outSize, LPCSTR defaultChar,
                        LPBOOL usedDefault) {
    if (!in || inSize == 0 || (codePage != CP_UTF8 && codePage != CP_ACP)) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (usedDefault) *usedDefault = FALSE;
    const size_t n = inSize < 0 ? wcslen(in) + 1 : static_cast<size_t>(inSize);
    bool bad = false;
    const std::string s = kero::text::utf8(in, n, &bad);
    if (bad && (flags & WC_ERR_INVALID_CHARS)) {
        SetLastError(1113);  // ERROR_NO_UNICODE_TRANSLATION
        return 0;
    }
    return give(s.data(), s.size(), out, outSize);
}

int LCMapStringEx(LPCWSTR locale, DWORD flags, LPCWSTR in, int inSize, LPWSTR out, int outSize, void* version,
                  LPVOID reserved, LPARAM sortHandle) {
    if (!in || !(flags & (LCMAP_LOWERCASE | LCMAP_UPPERCASE))) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }
    const size_t n = inSize < 0 ? wcslen(in) + 1 : static_cast<size_t>(inSize);
    std::wstring s(in, n);
    for (wchar_t& c : s)
        c = static_cast<wchar_t>((flags & LCMAP_LOWERCASE) ? std::towlower(c) : std::towupper(c));
    return give(s.data(), s.size(), out, outSize);
}

int _stricmp(const char* a, const char* b) { return strcasecmp(a, b); }

int _strnicmp(const char* a, const char* b, size_t n) { return strncasecmp(a, b, n); }

int _wcsicmp(const wchar_t* a, const wchar_t* b) { return wcscasecmp(a, b); }

int _wcsnicmp(const wchar_t* a, const wchar_t* b, size_t n) { return wcsncasecmp(a, b, n); }

wchar_t* _wcslwr(wchar_t* s) {
    for (wchar_t* p = s; p && *p; ++p) *p = static_cast<wchar_t>(std::towlower(*p));
    return s;
}

wchar_t* _wcsupr(wchar_t* s) {
    for (wchar_t* p = s; p && *p; ++p) *p = static_cast<wchar_t>(std::towupper(*p));
    return s;
}

uint64_t _strtoui64(const char* s, char** end, int base) { return strtoull(s, end, base); }

int64_t _strtoi64(const char* s, char** end, int base) { return strtoll(s, end, base); }

int _wtoi(const wchar_t* s) { return static_cast<int>(wcstol(s, nullptr, 10)); }

int vswprintf_s(wchar_t* out, size_t size, const wchar_t* format, va_list args) {
    if (!out || !size || !format) return -1;
    const std::wstring f = msvcFormat(format, true);
    const int n = vswprintf(out, size, f.c_str(), args);
    if (n < 0) out[0] = L'\0';
    return n;
}

int swprintf_s(wchar_t* out, size_t size, const wchar_t* format, ...) {
    va_list args;
    va_start(args, format);
    const int n = vswprintf_s(out, size, format, args);
    va_end(args);
    return n;
}

int _snwprintf(wchar_t* out, size_t size, const wchar_t* format, ...) {
    va_list args;
    va_start(args, format);
    const int n = vswprintf_s(out, size, format, args);
    va_end(args);
    return n;
}

int _snwprintf_s(wchar_t* out, size_t size, size_t count, const wchar_t* format, ...) {
    va_list args;
    va_start(args, format);
    const size_t room = count == _TRUNCATE || count + 1 > size ? size : count + 1;
    const int n = vswprintf_s(out, room, format, args);
    va_end(args);
    return n;
}

int vsprintf_s(char* out, size_t size, const char* format, va_list args) {
    if (!out || !size || !format) return -1;
    const std::string f = msvcFormat(format);
    const int n = vsnprintf(out, size, f.c_str(), args);
    if (n < 0 || static_cast<size_t>(n) >= size) {
        out[0] = '\0';
        return -1;
    }
    return n;
}

// as msvc's: what fits, with a 0 only when there's room for it. exactly full is its length, cut short -1
int _vsnprintf(char* out, size_t size, const char* format, va_list args) {
    const std::string f = msvcFormat(format);
    va_list again;
    va_copy(again, args);
    const int n = vsnprintf(nullptr, 0, f.c_str(), again);
    va_end(again);
    if (n < 0) return -1;
    std::string text(static_cast<size_t>(n) + 1, '\0');
    vsnprintf(text.data(), text.size(), f.c_str(), args);
    const size_t length = static_cast<size_t>(n);
    if (!out) return size ? -1 : n;
    std::memcpy(out, text.data(), length < size ? length + 1 : size);
    return length <= size ? n : -1;
}

int sprintf_s(char* out, size_t size, const char* format, ...) {
    va_list args;
    va_start(args, format);
    const int n = vsprintf_s(out, size, format, args);
    va_end(args);
    return n;
}

int _snprintf(char* out, size_t size, const char* format, ...) {
    va_list args;
    va_start(args, format);
    const int n = _vsnprintf(out, size, format, args);
    va_end(args);
    return n;
}

int _snprintf_s(char* out, size_t size, size_t count, const char* format, ...) {
    va_list args;
    va_start(args, format);
    const size_t room = count == _TRUNCATE || count + 1 > size ? size : count + 1;
    const std::string f = msvcFormat(format);
    const int n = vsnprintf(out, room, f.c_str(), args);
    va_end(args);
    return n < 0 || static_cast<size_t>(n) >= room ? -1 : n;
}

// the _s copies: the whole text or nothing (an empty out), unless count is _TRUNCATE
int strcpy_s(char* out, size_t size, const char* in) { return strncpy_s(out, size, in, size); }

int strncpy_s(char* out, size_t size, const char* in, size_t count) {
    if (!out || !size) return EINVAL;
    if (!in) {
        out[0] = '\0';
        return EINVAL;
    }
    const size_t n = strnlen(in, count < size ? count : size);
    if (n >= size) {
        if (count == _TRUNCATE) {
            std::memcpy(out, in, size - 1);
            out[size - 1] = '\0';
            return kTruncated;
        }
        out[0] = '\0';
        return ERANGE;
    }
    std::memcpy(out, in, n);
    out[n] = '\0';
    return 0;
}

int strcat_s(char* out, size_t size, const char* in) {
    if (!out || !size || !in) return EINVAL;
    const size_t have = strnlen(out, size);
    if (have == size) return EINVAL;
    return strcpy_s(out + have, size - have, in);
}

int wcsncpy_s(wchar_t* out, size_t size, const wchar_t* in, size_t count) {
    if (!out || !size) return EINVAL;
    if (!in) {
        out[0] = L'\0';
        return EINVAL;
    }
    const size_t n = wcsnlen(in, count < size ? count : size);
    if (n >= size) {
        if (count == _TRUNCATE) {
            std::wmemcpy(out, in, size - 1);
            out[size - 1] = L'\0';
            return kTruncated;
        }
        out[0] = L'\0';
        return ERANGE;
    }
    std::wmemcpy(out, in, n);
    out[n] = L'\0';
    return 0;
}

int wcscpy_s(wchar_t* out, size_t size, const wchar_t* in) { return wcsncpy_s(out, size, in, size); }

int wcscat_s(wchar_t* out, size_t size, const wchar_t* in) {
    if (!out || !size || !in) return EINVAL;
    const size_t have = wcsnlen(out, size);
    if (have == size) return EINVAL;
    return wcscpy_s(out + have, size - have, in);
}

int localtime_s(struct tm* out, const time_t* in) { return out && in && localtime_r(in, out) ? 0 : EINVAL; }

int gmtime_s(struct tm* out, const time_t* in) { return out && in && gmtime_r(in, out) ? 0 : EINVAL; }
