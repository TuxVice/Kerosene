// handles: small numbers checked before use, as kerosene looks for the game's own files by trying every value
#include "support/check.h"

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <string>

#include <windows.h>

namespace fs = std::filesystem;

int main() {
    // every value kerosene tries names nothing yet, and nothing goes wrong asking
    int named = 0;
    for (uintptr_t v = 4; v <= 0x20000; v += 4)
        if (GetFileType(reinterpret_cast<HANDLE>(v)) != FILE_TYPE_UNKNOWN) named++;
    CHECK(named == 0);
    CHECK(GetFileType(INVALID_HANDLE_VALUE) == FILE_TYPE_UNKNOWN && GetFileType(nullptr) == FILE_TYPE_UNKNOWN);

    // a file: a multiple of 4, read to its end without an error
    char tmpl[] = "/tmp/kerosene-handles-XXXXXX";
    const std::string dir = mkdtemp(tmpl);
    const std::wstring path = fs::path(dir + "/file.bin").wstring();
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    CHECK(f != INVALID_HANDLE_VALUE && reinterpret_cast<uintptr_t>(f) % 4 == 0);
    CHECK(GetFileType(f) == FILE_TYPE_DISK);
    DWORD done = 0;
    CHECK(WriteFile(f, "abc", 3, &done, nullptr) && done == 3);
    LARGE_INTEGER zero{};
    CHECK(SetFilePointerEx(f, zero, nullptr, FILE_BEGIN));
    char buf[8];
    CHECK(ReadFile(f, buf, sizeof buf, &done, nullptr) && done == 3);
    CHECK(ReadFile(f, buf, sizeof buf, &done, nullptr) && done == 0);

    // closed once: gone, and a second close says so
    CHECK(CloseHandle(f));
    CHECK(GetFileType(f) == FILE_TYPE_UNKNOWN);
    CHECK(!CloseHandle(f) && GetLastError() == ERROR_INVALID_HANDLE);

    // read only: no writing
    f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    CHECK(f != INVALID_HANDLE_VALUE);
    CHECK(!WriteFile(f, "x", 1, &done, nullptr));
    CHECK(CloseHandle(f));

    // what isn't there
    CHECK(CreateFileW((path + L".none").c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr) == INVALID_HANDLE_VALUE);
    CHECK(GetLastError() == ERROR_FILE_NOT_FOUND);

    // the pseudo handles close as nothing
    CHECK(CloseHandle(GetCurrentProcess()) && CloseHandle(GetCurrentThread()));

    fs::remove_all(dir);
    RESULT();
}
