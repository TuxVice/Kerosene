// time: ticks, the performance counter, sleeping, the clock and file times
#include <sched.h>
#include <sys/resource.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>
#include <ctime>

#include <windows.h>

namespace {

// from 1601, windows' epoch, to 1970 in 100 ns steps
constexpr uint64_t kEpochDiff = 11644473600ull * 10000000ull;

uint64_t monotonicNs() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return static_cast<uint64_t>(t.tv_sec) * 1000000000ull + static_cast<uint64_t>(t.tv_nsec);
}

FILETIME fileTime(uint64_t steps) {
    FILETIME f;
    f.dwLowDateTime = static_cast<DWORD>(steps);
    f.dwHighDateTime = static_cast<DWORD>(steps >> 32);
    return f;
}

uint64_t steps(const FILETIME& f) { return (static_cast<uint64_t>(f.dwHighDateTime) << 32) | f.dwLowDateTime; }

FILETIME fromUnix(uint64_t seconds, uint64_t ns) { return fileTime(kEpochDiff + seconds * 10000000ull + ns / 100); }

void fill(const tm& t, unsigned ms, LPSYSTEMTIME out) {
    out->wYear = static_cast<WORD>(t.tm_year + 1900);
    out->wMonth = static_cast<WORD>(t.tm_mon + 1);
    out->wDayOfWeek = static_cast<WORD>(t.tm_wday);
    out->wDay = static_cast<WORD>(t.tm_mday);
    out->wHour = static_cast<WORD>(t.tm_hour);
    out->wMinute = static_cast<WORD>(t.tm_min);
    out->wSecond = static_cast<WORD>(t.tm_sec);
    out->wMilliseconds = static_cast<WORD>(ms);
}

void systemTime(LPSYSTEMTIME out, bool local) {
    timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    tm t{};
    if (local) localtime_r(&now.tv_sec, &t);
    else gmtime_r(&now.tv_sec, &t);
    fill(t, static_cast<unsigned>(now.tv_nsec / 1000000), out);
}

/** when this process started, from /proc: its start in ticks after the boot, and the boot's time */
bool processStart(uint64_t* seconds, uint64_t* ns) {
    char buf[1024] = "";
    FILE* f = fopen("/proc/self/stat", "r");
    if (!f) return false;
    const size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = '\0';
    // the fields after the name, which may hold spaces, start at its last ')': starttime is the 20th of them
    const char* p = strrchr(buf, ')');
    unsigned long long ticks = 0;
    if (!p || sscanf(p + 2, "%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %*u %*u %*d %*d %*d %*d %*d %*d %llu", &ticks) != 1)
        return false;
    unsigned long long boot = 0;
    if (FILE* s = fopen("/proc/stat", "r")) {
        char line[256];
        while (fgets(line, sizeof line, s))
            if (sscanf(line, "btime %llu", &boot) == 1) break;
        fclose(s);
    }
    const long hz = sysconf(_SC_CLK_TCK);
    if (!boot || hz <= 0) return false;
    *seconds = boot + ticks / static_cast<unsigned long long>(hz);
    *ns = (ticks % static_cast<unsigned long long>(hz)) * 1000000000ull / static_cast<unsigned long long>(hz);
    return true;
}

FILETIME duration(const timeval& t) {
    return fileTime(static_cast<uint64_t>(t.tv_sec) * 10000000ull + static_cast<uint64_t>(t.tv_usec) * 10);
}

}  // namespace

DWORD GetTickCount() { return static_cast<DWORD>(monotonicNs() / 1000000); }

ULONGLONG GetTickCount64() { return monotonicNs() / 1000000; }

BOOL QueryPerformanceCounter(LARGE_INTEGER* count) {
    if (!count) return FALSE;
    count->QuadPart = static_cast<LONGLONG>(monotonicNs());
    return TRUE;
}

BOOL QueryPerformanceFrequency(LARGE_INTEGER* frequency) {
    if (!frequency) return FALSE;
    frequency->QuadPart = 1000000000;
    return TRUE;
}

void Sleep(DWORD ms) {
    if (ms == 0) {
        sched_yield();
        return;
    }
    timespec t{static_cast<time_t>(ms / 1000), static_cast<long>(ms % 1000) * 1000000};
    while (nanosleep(&t, &t) != 0) {
    }
}

void GetLocalTime(LPSYSTEMTIME out) { systemTime(out, true); }

void GetSystemTime(LPSYSTEMTIME out) { systemTime(out, false); }

void GetSystemTimeAsFileTime(LPFILETIME out) {
    timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    *out = fromUnix(static_cast<uint64_t>(now.tv_sec), static_cast<uint64_t>(now.tv_nsec));
}

LONG CompareFileTime(const FILETIME* a, const FILETIME* b) {
    const uint64_t x = steps(*a), y = steps(*b);
    return x < y ? -1 : x > y ? 1 : 0;
}

BOOL FileTimeToSystemTime(const FILETIME* in, LPSYSTEMTIME out) {
    const uint64_t s = steps(*in);
    if (s < kEpochDiff) return FALSE;
    const time_t seconds = static_cast<time_t>((s - kEpochDiff) / 10000000ull);
    tm t{};
    if (!gmtime_r(&seconds, &t)) return FALSE;
    fill(t, static_cast<unsigned>((s / 10000) % 1000), out);
    return TRUE;
}

BOOL GetProcessTimes(HANDLE process, LPFILETIME creation, LPFILETIME exit, LPFILETIME kernel, LPFILETIME user) {
    uint64_t seconds = 0, ns = 0;
    if (process != GetCurrentProcess() || !processStart(&seconds, &ns)) {
        SetLastError(ERROR_NOT_SUPPORTED);
        return FALSE;
    }
    rusage use{};
    getrusage(RUSAGE_SELF, &use);
    if (creation) *creation = fromUnix(seconds, ns);
    if (exit) *exit = fileTime(0);
    if (kernel) *kernel = duration(use.ru_stime);
    if (user) *user = duration(use.ru_utime);
    return TRUE;
}
