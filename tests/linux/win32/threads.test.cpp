// threads, events and waits, and a thread that ends with its library gone (FreeLibraryAndExitThread)
#include "support/check.h"

#include <dlfcn.h>
#include <time.h>

#include <atomic>
#include <cstdint>

#include <windows.h>

namespace {

std::atomic<int> g_ran{0};

DWORD WINAPI count(LPVOID arg) {
    g_ran++;
    return static_cast<DWORD>(reinterpret_cast<uintptr_t>(arg));
}

DWORD WINAPI waitThenSet(LPVOID event) {
    Sleep(30);
    SetEvent(static_cast<HANDLE>(event));
    return 0;
}

uint64_t nowMs() {
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return static_cast<uint64_t>(t.tv_sec) * 1000 + static_cast<uint64_t>(t.tv_nsec) / 1000000;
}

}  // namespace

int main(int argc, char** argv) {
    // a thread: its handle signaled at its end, with its code
    DWORD id = 0;
    HANDLE t = CreateThread(nullptr, 0, count, reinterpret_cast<LPVOID>(uintptr_t{42}), 0, &id);
    CHECK(t && id != 0);
    CHECK(WaitForSingleObject(t, 5000) == WAIT_OBJECT_0);
    DWORD code = 0;
    CHECK(GetExitCodeThread(t, &code) && code == 42 && g_ran == 1);
    CHECK(CloseHandle(t));

    // made suspended: still active until resumed
    t = CreateThread(nullptr, 0, count, nullptr, CREATE_SUSPENDED, nullptr);
    CHECK(WaitForSingleObject(t, 50) == WAIT_TIMEOUT);
    CHECK(GetExitCodeThread(t, &code) && code == STILL_ACTIVE && g_ran == 1);
    CHECK(ResumeThread(t) == 1);
    CHECK(WaitForSingleObject(t, 5000) == WAIT_OBJECT_0 && g_ran == 2);
    CHECK(CloseHandle(t));

    // an auto-reset event lets one wait through, a manual one all
    HANDLE once = CreateEventW(nullptr, FALSE, TRUE, nullptr);
    CHECK(WaitForSingleObject(once, 0) == WAIT_OBJECT_0 && WaitForSingleObject(once, 0) == WAIT_TIMEOUT);
    HANDLE all = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    CHECK(SetEvent(all) && WaitForSingleObject(all, 0) == WAIT_OBJECT_0 && WaitForSingleObject(all, 0) == WAIT_OBJECT_0);
    CHECK(ResetEvent(all) && WaitForSingleObject(all, 0) == WAIT_TIMEOUT);

    // a wait that times out takes its time
    const uint64_t start = nowMs();
    CHECK(WaitForSingleObject(all, 60) == WAIT_TIMEOUT && nowMs() - start >= 55);

    // set from another thread while waited on
    t = CreateThread(nullptr, 0, waitThenSet, once, 0, nullptr);
    CHECK(WaitForSingleObject(once, 5000) == WAIT_OBJECT_0);
    CHECK(WaitForSingleObject(t, 5000) == WAIT_OBJECT_0 && CloseHandle(t));

    // any of several: the first one set
    HANDLE list[] = {all, once};
    CHECK(SetEvent(once) && WaitForMultipleObjects(2, list, FALSE, 1000) == WAIT_OBJECT_0 + 1);
    CHECK(WaitForMultipleObjects(2, list, FALSE, 20) == WAIT_TIMEOUT);
    CHECK(SetEvent(all) && SetEvent(once) && WaitForMultipleObjects(2, list, TRUE, 1000) == WAIT_OBJECT_0);

    // named: the second is the first, and says it was there
    HANDLE n1 = CreateEventW(nullptr, TRUE, FALSE, L"kero-threads-test");
    CHECK(n1 && GetLastError() == ERROR_SUCCESS);
    HANDLE n2 = CreateEventW(nullptr, FALSE, FALSE, L"kero-threads-test");
    CHECK(n2 && n2 != n1 && GetLastError() == ERROR_ALREADY_EXISTS);
    CHECK(SetEvent(n2) && WaitForSingleObject(n1, 0) == WAIT_OBJECT_0);
    HANDLE n3 = OpenEventW(EVENT_ALL_ACCESS, FALSE, L"kero-threads-test");
    CHECK(n3 && CloseHandle(n3));
    CHECK(CloseHandle(n1) && CloseHandle(n2));
    CHECK(!OpenEventW(EVENT_ALL_ACCESS, FALSE, L"kero-threads-test") && GetLastError() == ERROR_FILE_NOT_FOUND);
    CHECK(CloseHandle(once) && CloseHandle(all));
    CHECK(WaitForSingleObject(once, 0) == WAIT_FAILED);

    // no script of kerosene's runs here
    CHECK(GetCurrentFiber() == nullptr);

    // a thread whose library lets itself go: its code kept, the library gone
    if (argc > 1) {
        void* lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
        CHECK(lib != nullptr);
        auto run = lib ? reinterpret_cast<LPTHREAD_START_ROUTINE>(dlsym(lib, "unloadableRun")) : nullptr;
        CHECK(run != nullptr);
        if (run) {
            t = CreateThread(nullptr, 0, run, reinterpret_cast<LPVOID>(&FreeLibraryAndExitThread), 0, nullptr);
            CHECK(WaitForSingleObject(t, 5000) == WAIT_OBJECT_0);
            CHECK(GetExitCodeThread(t, &code) && code == 7);
            CHECK(CloseHandle(t));
            // the end is signaled just before the library goes
            bool gone = false;
            for (int i = 0; i < 500 && !gone; i++) {
                void* h = dlopen(argv[1], RTLD_NOW | RTLD_NOLOAD);
                if (h) dlclose(h), Sleep(2);
                else gone = true;
            }
            CHECK(gone);
        }
    }
    RESULT();
}
