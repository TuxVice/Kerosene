// threads, events, waits, slim locks and kerosene's scripts (GetCurrentFiber)
//
// a thread kerosene starts holds a reference on it and ends with FreeLibraryAndExitThread, as on windows, so it can't
// be unloaded under the thread. the last reference's dlclose unmaps kerosene, so it can't return into kerosene's code:
// a stub outside it calls dlclose, then pthread_exit
#include "handles.h"
#include "kept.h"
#include "modules.h"
#include "text.h"

#include <dlfcn.h>
#include <linux/futex.h>
#include <pthread.h>
#include <sched.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <climits>
#include <cstring>
#include <ctime>

#include <windows.h>

#include "kero/fiber.h"

using namespace kero;

namespace {

// ---- futexes ----------------------------------------------------------------------------------------------------

uint64_t nowMs() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return static_cast<uint64_t>(t.tv_sec) * 1000 + static_cast<uint64_t>(t.tv_nsec) / 1000000;
}

/**
 * sleep while WORD holds VALUE
 *
 * @param word the futex
 * @param value what it holds while waiting
 * @param ms how long at most, INFINITE for no end
 */
void futexWait(std::atomic<uint32_t>* word, uint32_t value, DWORD ms) {
    timespec t{};
    t.tv_sec = ms / 1000;
    t.tv_nsec = static_cast<long>(ms % 1000) * 1000000;
    syscall(SYS_futex, reinterpret_cast<uint32_t*>(word), FUTEX_WAIT_PRIVATE, value, ms == INFINITE ? nullptr : &t,
            nullptr, 0);
}

void futexWakeAll(std::atomic<uint32_t>* word) {
    syscall(SYS_futex, reinterpret_cast<uint32_t*>(word), FUTEX_WAKE_PRIVATE, INT_MAX, nullptr, nullptr, 0);
}

/** the ms left of a wait that started at START, INFINITE for no end */
DWORD left(uint64_t start, DWORD ms) {
    if (ms == INFINITE) return INFINITE;
    const uint64_t gone = nowMs() - start;
    return gone >= ms ? 0 : static_cast<DWORD>(ms - gone);
}

// ---- objects ----------------------------------------------------------------------------------------------------

struct Thread : handles::Object {
    static constexpr handles::Kind kKind = handles::Kind::Thread;
    Thread() : Object(kKind) {}

    LPTHREAD_START_ROUTINE start = nullptr;
    LPVOID arg = nullptr;
    std::atomic<uint32_t> done{0};     // a futex: 1 once it ended
    std::atomic<uint32_t> running{1};  // a futex: 0 while it was made suspended
    std::atomic<uint32_t> id{0};       // its thread id, once it has started
    DWORD code = STILL_ACTIVE;
};

struct Event : handles::Object {
    static constexpr handles::Kind kKind = handles::Kind::Event;
    explicit Event(kept::Event* e) : Object(kKind), event(e) {}
    ~Event() override { kept::releaseEvent(event); }

    kept::Event* const event;
};

thread_local Thread* t_self = nullptr;

/** the end of one of kerosene's threads: its code, its waiters woken, its own reference given back */
void finish(DWORD code) {
    Thread* t = t_self;
    if (!t) return;
    t_self = nullptr;
    t->code = code;
    t->done.store(1);
    futexWakeAll(&t->done);
    handles::release(t);
}

void* run(void* p) {
    auto* t = static_cast<Thread*>(p);
    t_self = t;
    t->id.store(static_cast<uint32_t>(gettid()));
    futexWakeAll(&t->id);
    while (!t->running.load()) futexWait(&t->running, 0, INFINITE);
    finish(t->start(t->arg));
    return nullptr;
}

/** whether an object is signaled: an auto-reset event that is gets reset, as a wait on it takes it */
bool signaled(handles::Object* o, bool take) {
    if (o->kind == handles::Kind::Thread) return static_cast<Thread*>(o)->done.load() != 0;
    kept::Event* e = static_cast<Event*>(o)->event;
    if (e->manual || !take) return e->state.load() != 0;
    uint32_t one = 1;
    return e->state.compare_exchange_strong(one, 0);
}

/** the object a wait is on: a thread's or an event's */
handles::Object* waitable(HANDLE h) {
    if (handles::Object* t = handles::take(h, handles::Kind::Thread)) return t;
    return handles::take(h, handles::Kind::Event);
}

std::atomic<uint32_t>* futexOf(handles::Object* o) {
    return o->kind == handles::Kind::Thread ? &static_cast<Thread*>(o)->done : &static_cast<Event*>(o)->event->state;
}

HANDLE eventHandle(kept::Event* e) {
    return e ? handles::add(new Event(e)) : nullptr;
}

// ---- the way out of a module ------------------------------------------------------------------------------------

/**
 * a stub outside kerosene: dlclose(rdi) through rsi, then pthread_exit(0) through rdx. it has no unwind data, so
 * pthread_exit's unwinding stops at it and never looks at kerosene's frames once kerosene is gone
 */
void* exitStub() {
    static void* stub = [] {
        static const unsigned char code[] = {
            0x48, 0x89, 0xD3,        // mov rbx, rdx
            0x48, 0x83, 0xE4, 0xF0,  // and rsp, -16
            0xFF, 0xD6,              // call rsi (dlclose)
            0x31, 0xFF,              // xor edi, edi
            0xFF, 0xD3,              // call rbx (pthread_exit)
            0x0F, 0x0B,              // ud2
        };
        // kept for good: it runs after this copy is gone
        void* at = mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (at == MAP_FAILED) return static_cast<void*>(nullptr);
        std::memcpy(at, code, sizeof code);
        if (mprotect(at, 4096, PROT_READ | PROT_EXEC) != 0) {
            munmap(at, 4096);
            return static_cast<void*>(nullptr);
        }
        return at;
    }();
    return stub;
}

// ---- kerosene's scripts -------------------------------------------------------------------------------------------

constexpr int kScripts = 8;

void (*g_scripts[kScripts])() = {};
thread_local void* t_script = nullptr;

template <int I>
void script() {
    t_script = &g_scripts[I];
    g_scripts[I]();
    t_script = nullptr;
}

using Main = void (*)();
const Main kMains[kScripts] = {script<0>, script<1>, script<2>, script<3>, script<4>, script<5>, script<6>, script<7>};

}  // namespace

namespace kero::fiber {

void add(HMODULE module, void (*main)()) {
    for (int i = 0; i < kScripts; ++i)
        if (!g_scripts[i] || g_scripts[i] == main) {
            g_scripts[i] = main;
            ::scriptRegister(module, kMains[i]);
            return;
        }
    logLine("[Kerosene] more scripts than the linux layer keeps track of: this one runs as it is");
    ::scriptRegister(module, main);
}

void wait(DWORD ms) {
    void* const me = t_script;
    t_script = nullptr;
    ::scriptWait(ms);
    t_script = me;
}

void* current() { return t_script; }

}  // namespace kero::fiber

PVOID GetCurrentFiber() { return fiber::current(); }

// ---- threads ------------------------------------------------------------------------------------------------------

HANDLE CreateThread(LPSECURITY_ATTRIBUTES security, SIZE_T stack, LPTHREAD_START_ROUTINE start, LPVOID arg, DWORD flags,
                    LPDWORD id) {
    if (!start) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return nullptr;
    }
    auto* t = new Thread();
    t->start = start;
    t->arg = arg;
    t->running.store((flags & CREATE_SUSPENDED) ? 0 : 1);
    handles::retain(t);  // the thread's own
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    size_t now = 0;
    if (stack && pthread_attr_getstacksize(&attr, &now) == 0 && stack > now) pthread_attr_setstacksize(&attr, stack);
    pthread_t p;
    const int e = pthread_create(&p, &attr, run, t);
    pthread_attr_destroy(&attr);
    if (e != 0) {
        handles::release(t);
        handles::release(t);
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return nullptr;
    }
    while (!t->id.load()) futexWait(&t->id, 0, INFINITE);
    if (id) *id = t->id.load();
    return handles::add(t);
}

DWORD ResumeThread(HANDLE thread) {
    Thread* t = handles::take<Thread>(thread);
    if (!t) return static_cast<DWORD>(-1);
    const DWORD was = t->running.exchange(1) ? 0 : 1;
    futexWakeAll(&t->running);
    handles::release(t);
    return was;
}

BOOL GetExitCodeThread(HANDLE thread, LPDWORD code) {
    Thread* t = handles::take<Thread>(thread);
    if (!t || !code) return FALSE;
    *code = t->done.load() ? t->code : STILL_ACTIVE;
    handles::release(t);
    return TRUE;
}

BOOL CloseHandle(HANDLE handle) {
    if (handle == GetCurrentProcess() || handle == GetCurrentThread()) return TRUE;
    if (handles::close(handle)) return TRUE;
    SetLastError(ERROR_INVALID_HANDLE);
    return FALSE;
}

DWORD GetCurrentThreadId() { return static_cast<DWORD>(gettid()); }

DWORD GetCurrentProcessId() { return static_cast<DWORD>(getpid()); }

HANDLE GetCurrentProcess() { return reinterpret_cast<HANDLE>(static_cast<intptr_t>(-1)); }

HANDLE GetCurrentThread() { return reinterpret_cast<HANDLE>(static_cast<intptr_t>(-2)); }

BOOL SetThreadPriority(HANDLE thread, int priority) { return TRUE; }

BOOL SwitchToThread() { return sched_yield() == 0; }

BOOL DisableThreadLibraryCalls(HMODULE module) { return TRUE; }

void ExitThread(DWORD code) {
    finish(code);
    pthread_exit(nullptr);
}

void FreeLibraryAndExitThread(HMODULE module, DWORD code) {
    void* const h = modules::handleOf(module);
    void* const stub = exitStub();
    finish(code);
    if (!h || !stub) {
        if (module != modules::game()) logLine("[Kerosene] FreeLibraryAndExitThread: the thread ends, its module stays");
        pthread_exit(nullptr);
    }
    using Exit = void (*)(void*, int (*)(void*), void (*)(void*));
    reinterpret_cast<Exit>(stub)(h, dlclose, pthread_exit);
    __builtin_unreachable();
}

// ---- events -------------------------------------------------------------------------------------------------------

HANDLE CreateEventW(LPSECURITY_ATTRIBUTES security, BOOL manualReset, BOOL initial, LPCWSTR name) {
    if (!name) {
        SetLastError(ERROR_SUCCESS);
        return eventHandle(kept::newEvent(manualReset, initial));
    }
    bool made = false;
    kept::Event* e = kept::namedEvent(text::utf8(name).c_str(), manualReset, initial, true, &made);
    if (!e) {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return nullptr;
    }
    HANDLE h = eventHandle(e);
    SetLastError(made ? ERROR_SUCCESS : ERROR_ALREADY_EXISTS);
    return h;
}

HANDLE OpenEventW(DWORD access, BOOL inherit, LPCWSTR name) {
    kept::Event* e = name ? kept::namedEvent(text::utf8(name).c_str(), false, false, false, nullptr) : nullptr;
    if (!e) {
        SetLastError(ERROR_FILE_NOT_FOUND);
        return nullptr;
    }
    return eventHandle(e);
}

BOOL SetEvent(HANDLE event) {
    Event* e = handles::take<Event>(event);
    if (!e) return FALSE;
    e->event->state.store(1);
    futexWakeAll(&e->event->state);
    handles::release(e);
    return TRUE;
}

BOOL ResetEvent(HANDLE event) {
    Event* e = handles::take<Event>(event);
    if (!e) return FALSE;
    e->event->state.store(0);
    handles::release(e);
    return TRUE;
}

// ---- waits ----------------------------------------------------------------------------------------------------------

DWORD WaitForSingleObject(HANDLE handle, DWORD ms) {
    handles::Object* o = waitable(handle);
    if (!o) return WAIT_FAILED;
    const uint64_t start = nowMs();
    DWORD r = WAIT_TIMEOUT;
    for (;;) {
        if (signaled(o, true)) {
            r = WAIT_OBJECT_0;
            break;
        }
        const DWORD rest = left(start, ms);
        if (rest == 0) break;
        futexWait(futexOf(o), 0, rest);
    }
    handles::release(o);
    return r;
}

DWORD WaitForMultipleObjects(DWORD count, const HANDLE* list, BOOL all, DWORD ms) {
    if (!list || count == 0 || count > MAXIMUM_WAIT_OBJECTS) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return WAIT_FAILED;
    }
    handles::Object* objects[MAXIMUM_WAIT_OBJECTS] = {};
    for (DWORD i = 0; i < count; ++i)
        if (!(objects[i] = waitable(list[i]))) {
            for (DWORD k = 0; k < i; ++k) handles::release(objects[k]);
            return WAIT_FAILED;
        }
    // checked each ms: there's no futex for several words
    const uint64_t start = nowMs();
    DWORD r = WAIT_TIMEOUT;
    for (;;) {
        if (all) {
            bool every = true;
            for (DWORD i = 0; i < count && every; ++i) every = signaled(objects[i], false);
            if (every) {
                for (DWORD i = 0; i < count; ++i) signaled(objects[i], true);
                r = WAIT_OBJECT_0;
                break;
            }
        } else {
            DWORD i = 0;
            while (i < count && !signaled(objects[i], true)) ++i;
            if (i < count) {
                r = WAIT_OBJECT_0 + i;
                break;
            }
        }
        if (left(start, ms) == 0) break;
        const timespec t{0, 1000000};
        nanosleep(&t, nullptr);
    }
    for (DWORD i = 0; i < count; ++i) handles::release(objects[i]);
    return r;
}

// ---- slim locks: bit 0 a writer, the rest twice the readers -----------------------------------------------------

namespace {

uintptr_t* word(PSRWLOCK lock) { return reinterpret_cast<uintptr_t*>(&lock->Ptr); }

void backOff(int& spins) {
    if (++spins < 64) {
        __builtin_ia32_pause();
    } else {
        const timespec t{0, 50000};
        nanosleep(&t, nullptr);
    }
}

}  // namespace

void InitializeSRWLock(PSRWLOCK lock) { lock->Ptr = nullptr; }

void AcquireSRWLockExclusive(PSRWLOCK lock) {
    for (int spins = 0;; backOff(spins)) {
        uintptr_t none = 0;
        if (__atomic_compare_exchange_n(word(lock), &none, 1, false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return;
    }
}

BOOLEAN TryAcquireSRWLockExclusive(PSRWLOCK lock) {
    uintptr_t none = 0;
    return __atomic_compare_exchange_n(word(lock), &none, 1, false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED);
}

void ReleaseSRWLockExclusive(PSRWLOCK lock) { __atomic_store_n(word(lock), 0, __ATOMIC_RELEASE); }

void AcquireSRWLockShared(PSRWLOCK lock) {
    for (int spins = 0;; backOff(spins)) {
        uintptr_t v = __atomic_load_n(word(lock), __ATOMIC_RELAXED);
        if (!(v & 1) && __atomic_compare_exchange_n(word(lock), &v, v + 2, false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
            return;
    }
}

void ReleaseSRWLockShared(PSRWLOCK lock) { __atomic_fetch_sub(word(lock), 2, __ATOMIC_RELEASE); }
