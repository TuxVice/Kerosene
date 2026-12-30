// text: utf-8 and wide strings, msvc's printf formats and the _s copies
#include "support/check.h"
#include "text.h"

#include <cstring>
#include <cwchar>
#include <string>

#include <windows.h>

using namespace kero;

int main() {
    // utf-8 and back, past the basic plane too
    const wchar_t* w = L"héllo €\U0001D11E";
    const std::string u = "h\xc3\xa9llo \xe2\x82\xac\xf0\x9d\x84\x9e";
    CHECK(text::utf8(w) == u);
    CHECK(text::wide(u) == w);

    // what can't be read becomes U+FFFD, and says so
    bool bad = false;
    CHECK(text::wide("a\xff" "b", std::string::npos, &bad) == L"a�b" && bad);
    const wchar_t lone[] = {L'a', static_cast<wchar_t>(0xD800), 0};
    bad = false;
    CHECK(text::utf8(lone, std::string::npos, &bad) == "a\xef\xbf\xbd" && bad);

    // MultiByteToWideChar: -1 counts the 0, a size of 0 asks for the length
    wchar_t buf[64];
    CHECK(MultiByteToWideChar(CP_UTF8, 0, "abc", -1, nullptr, 0) == 4);
    CHECK(MultiByteToWideChar(CP_UTF8, 0, "abc", -1, buf, 64) == 4 && std::wcscmp(buf, L"abc") == 0);
    CHECK(MultiByteToWideChar(CP_UTF8, 0, "abc", -1, buf, 2) == 0 && GetLastError() == ERROR_INSUFFICIENT_BUFFER);
    CHECK(MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, "a\xff", -1, buf, 64) == 0 && GetLastError() == 1113);
    char narrow[64];
    CHECK(WideCharToMultiByte(CP_UTF8, 0, L"é", -1, narrow, 64, nullptr, nullptr) == 3);
    CHECK(std::strcmp(narrow, "\xc3\xa9") == 0);

    // msvc's wide %s and %c are wide, %S narrow; %hs always narrow
    CHECK(swprintf_s(buf, 64, L"%s=%d %c", L"wide", 5, L'x') == 8 && std::wcscmp(buf, L"wide=5 x") == 0);
    CHECK(swprintf_s(buf, 64, L"%S|%hs|%ls", "narrow", "short", L"long") > 0 && std::wcscmp(buf, L"narrow|short|long") == 0);

    // long is 32 bits: %lu reads an int; %I64 is long long, %I a pointer's size
    CHECK(sprintf_s(narrow, 64, "%lu %ld", 4000000000u, -3) > 0 && std::strcmp(narrow, "4000000000 -3") == 0);
    CHECK(sprintf_s(narrow, 64, "%I64d %Iu", -5000000000ll, size_t{9}) > 0 && std::strcmp(narrow, "-5000000000 9") == 0);
    CHECK(sprintf_s(narrow, 64, "%S", L"wide") == 4 && std::strcmp(narrow, "wide") == 0);
    CHECK(sprintf_s(narrow, 64, "100%%") == 4 && std::strcmp(narrow, "100%") == 0);

    // too long: sprintf_s gives nothing, _snprintf fills it with no 0 and says -1
    char small[4];
    CHECK(sprintf_s(small, sizeof small, "%s", "toolong") == -1 && small[0] == '\0');
    std::memset(small, 'z', sizeof small);
    CHECK(_snprintf(small, sizeof small, "%s", "toolong") == -1 && std::memcmp(small, "tool", 4) == 0);
    std::memset(small, 'z', sizeof small);
    CHECK(_snprintf(small, sizeof small, "%s", "abcd") == 4 && std::memcmp(small, "abcd", 4) == 0);
    CHECK(_snprintf(small, sizeof small, "%d", 12) == 2 && std::strcmp(small, "12") == 0);
    CHECK(_snprintf(nullptr, 0, "%s", "abcdef") == 6);
    CHECK(_snprintf_s(narrow, 64, 3, "%s", "abcdef") == -1 && std::strcmp(narrow, "abc") == 0);

    // the _s copies: all or nothing, unless cut on purpose
    CHECK(strcpy_s(small, sizeof small, "abc") == 0 && std::strcmp(small, "abc") == 0);
    CHECK(strcpy_s(small, sizeof small, "abcd") == ERANGE && small[0] == '\0');
    CHECK(strncpy_s(small, sizeof small, "abcdef", _TRUNCATE) == 80 && std::strcmp(small, "abc") == 0);
    CHECK(strncpy_s(small, sizeof small, "abcdef", 2) == 0 && std::strcmp(small, "ab") == 0);
    CHECK(strcat_s(small, sizeof small, "c") == 0 && std::strcmp(small, "abc") == 0);
    CHECK(strcat_s(small, sizeof small, "d") == ERANGE);
    wchar_t wsmall[4];
    CHECK(wcscpy_s(wsmall, 4, L"abcd") == ERANGE && wsmall[0] == L'\0');
    CHECK(wcsncpy_s(wsmall, 4, L"abcdef", _TRUNCATE) == 80 && std::wcscmp(wsmall, L"abc") == 0);

    // case
    CHECK(_wcsicmp(L"Kerosene", L"KEROSENE") == 0 && _stricmp("a", "B") < 0);
    RESULT();
}
