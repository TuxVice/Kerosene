// modules: the program is pengvin's (here the test's), libraries are found by address and counted, and kerosene's
// resources are built in
#include "paths.h"
#include "support/check.h"

#include <dlfcn.h>
#include <unistd.h>

#include <cstdio>
#include <cwchar>
#include <filesystem>
#include <string>

#include <windows.h>

namespace fs = std::filesystem;

int main(int argc, char** argv) {
    // null is the program, and its file
    Dl_info info{};
    CHECK(dladdr(reinterpret_cast<void*>(&main), &info));
    CHECK(GetModuleHandleW(nullptr) == info.dli_fbase && GetModuleHandleA(nullptr) == info.dli_fbase);
    wchar_t path[4096];
    const DWORD n = GetModuleFileNameW(nullptr, path, 4096);
    CHECK(n > 0 && path == kero::paths::windows(fs::read_symlink("/proc/self/exe").string()));
    CHECK(GetModuleHandleW(fs::path(path).filename().wstring().c_str()) == info.dli_fbase);

    // too small: cut, ended, and said
    wchar_t small[4];
    CHECK(GetModuleFileNameW(nullptr, small, 4) == 4 && small[3] == 0 && GetLastError() == ERROR_INSUFFICIENT_BUFFER);

    // a library by an address in it, counted, and its exports
    HMODULE libc = nullptr;
    CHECK(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&std::printf), &libc));
    CHECK(dladdr(reinterpret_cast<void*>(&std::printf), &info) && libc == info.dli_fbase);
    CHECK(GetProcAddress(libc, "puts") == reinterpret_cast<FARPROC>(dlsym(RTLD_DEFAULT, "puts")));
    CHECK(GetProcAddress(libc, reinterpret_cast<LPCSTR>(uintptr_t{1})) == nullptr && GetLastError() == ERROR_PROC_NOT_FOUND);
    CHECK(FreeLibrary(libc));
    CHECK(GetModuleFileNameW(libc, path, 4096) > 0 && std::wcsstr(path, L"libc"));

    // what isn't loaded
    CHECK(GetModuleHandleW(L"vise_core.dll") == nullptr && GetLastError() == ERROR_MOD_NOT_FOUND);
    CHECK(LoadLibraryW(L"vise_core.dll") == nullptr);
    CHECK(!FreeLibrary(reinterpret_cast<HMODULE>(uintptr_t{0x1000})));

    // kerosene's own resources, as Kerosene.rc builds them in
    HMODULE self = vhThisModule();
    HRSRC list = FindResourceW(self, L"npclist", RT_RCDATA);
    CHECK(list != nullptr);
    if (list && argc > 1) {
        const auto want = fs::file_size(std::string(argv[1]) + "/src/npcclothes/list.bin");
        CHECK(SizeofResource(self, list) == want && LockResource(LoadResource(self, list)) != nullptr);
    }
    CHECK(FindResourceW(self, L"NPCPICS", RT_RCDATA) != nullptr);
    CHECK(FindResourceW(self, L"NONE", RT_RCDATA) == nullptr);
    RESULT();
}
