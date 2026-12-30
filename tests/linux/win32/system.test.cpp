// the environment kerosene sees: its own variables over the real environment, which is read and never written, and
// the last error, one per thread
#include "support/check.h"

#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <thread>

#include <windows.h>

int main() {
    wchar_t buf[64];

    // set and read back, the name in any case
    CHECK(SetEnvironmentVariableW(L"KERO_TEST_MINE", L"value"));
    CHECK(GetEnvironmentVariableW(L"kero_test_mine", buf, 64) == 5 && std::wcscmp(buf, L"value") == 0);
    CHECK(std::getenv("KERO_TEST_MINE") == nullptr);

    // too small: the size it needs, with its 0
    CHECK(GetEnvironmentVariableW(L"KERO_TEST_MINE", buf, 3) == 6);
    CHECK(GetEnvironmentVariableW(L"KERO_TEST_MINE", nullptr, 0) == 6);

    // the real environment shows through until kerosene sets or clears one
    setenv("KERO_TEST_REAL", "real", 1);
    CHECK(GetEnvironmentVariableW(L"KERO_TEST_REAL", buf, 64) == 4 && std::wcscmp(buf, L"real") == 0);
    CHECK(SetEnvironmentVariableW(L"KERO_TEST_REAL", L"over"));
    CHECK(GetEnvironmentVariableW(L"KERO_TEST_REAL", buf, 64) == 4 && std::wcscmp(buf, L"over") == 0);
    CHECK(SetEnvironmentVariableW(L"KERO_TEST_REAL", nullptr));
    SetLastError(0);
    CHECK(GetEnvironmentVariableW(L"KERO_TEST_REAL", buf, 64) == 0 && GetLastError() == ERROR_ENVVAR_NOT_FOUND);
    CHECK(std::strcmp(std::getenv("KERO_TEST_REAL"), "real") == 0);

    // one that was never set, real or not, cleared: still not there, and set again after
    CHECK(SetEnvironmentVariableA("KERO_TEST_NONE", nullptr));
    CHECK(GetEnvironmentVariableA("KERO_TEST_NONE", nullptr, 0) == 0 && GetLastError() == ERROR_ENVVAR_NOT_FOUND);
    CHECK(SetEnvironmentVariableA("KERO_TEST_NONE", "back"));
    char narrow[16];
    CHECK(GetEnvironmentVariableA("KERO_TEST_NONE", narrow, 16) == 4 && std::strcmp(narrow, "back") == 0);

    // names windows turns away
    CHECK(!SetEnvironmentVariableW(L"A=B", L"x") && GetLastError() == ERROR_INVALID_PARAMETER);
    CHECK(!SetEnvironmentVariableW(L"", L"x"));

    // the last error is the thread's
    SetLastError(1234);
    DWORD other = 0;
    std::thread([&] {
        SetLastError(99);
        other = GetLastError();
    }).join();
    CHECK(GetLastError() == 1234 && other == 99);
    RESULT();
}
