// __try / __except as kerosene writes them, under a guard that lands as pengvin's does: a fault runs the handler, a
// return, break or continue leaves the body as on windows, guards nest, and side stacks are reused. a local the body
// writes and the code after a fault reads is volatile, as with setjmp (tests/linux/seh/clobbers.test.py finds them)
#include <cstdint>
#include <stdexcept>
#include <thread>

#include "support/check.h"

// after every standard header, as kerosene_linux.h has it
#include "kero/seh.h"

namespace {

constexpr long EXCEPTION_EXECUTE_HANDLER = 1, EXCEPTION_CONTINUE_SEARCH = 0;
constexpr uint32_t kAccessViolation = 0xC0000005;

volatile int* volatile g_bad = reinterpret_cast<volatile int*>(uintptr_t{0x10});
int g_cell = 7;
volatile int* volatile g_good = &g_cell;

/** a read that faults when bad, a few calls down */
__attribute__((noinline)) int deepRead(volatile int* p, int depth) { return depth ? deepRead(p, depth - 1) + 0 : *p; }

/** the plain shape: read or say no */
bool readAt(volatile int* p, int* out) {
    __try {
        *out = deepRead(p, 5);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

/** a body that falls through, and a local it changed before the fault */
int stepsBeforeFault(volatile int* p) {
    volatile int steps = 0;
    __try {
        steps = 1;
        steps += deepRead(g_good, 2) == 7;
        steps += deepRead(p, 2) * 0 + 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        steps += 100;
    }
    return steps;
}

/** continue and break out of a body inside a loop */
int sumUntil(int stopAt) {
    volatile int sum = 0;
    for (int i = 0; i < 10; i++) {
        __try {
            if (i % 2) continue;
            if (i == stopAt) break;
            sum += i;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            sum = -1;
        }
    }
    return sum;
}

/** an inner guard takes its own fault; the outer one goes on, then takes one of its own */
int nested() {
    volatile int seen = 0;
    __try {
        __try {
            (void)*g_bad;
            seen += 1000;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            seen += 1;
        }
        seen += 10;
        (void)*g_bad;
        seen += 1000;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        seen += 100;
    }
    return seen;
}

/** an inner __except that passes, so the outer one has it */
int passedOn() {
    volatile int seen = 0;
    __try {
        __try {
            (void)*g_bad;
        } __except (EXCEPTION_CONTINUE_SEARCH) {
            seen += 1000;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        seen += 1;
    }
    return seen;
}

/** the filter reads the code, as addons.cpp does */
uint32_t codeInFilter() {
    uint32_t code = 0;
    __try {
        (void)*g_bad;
    } __except (code = ::kero::seh::lastCode(), EXCEPTION_EXECUTE_HANDLER) {
    }
    return code;
}

/** a c++ exception goes through the body as on windows' /EHsc, and the guard ends on the way */
bool throwsThrough() {
    try {
        __try {
            throw std::runtime_error("through");
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    } catch (const std::runtime_error&) {
        return true;
    }
    return false;
}

/** a division by zero is a fault too */
int divide(volatile int by) {
    __try {
        return 100 / by;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

}  // namespace

int main() {
    int v = 0;
    CHECK(readAt(g_good, &v) && v == 7);
    CHECK(!readAt(g_bad, &v));
    CHECK(::kero::seh::lastCode() == kAccessViolation);
    CHECK(readAt(g_good, &v) && v == 7);  // the guard after a fault is a fresh one

    CHECK(stepsBeforeFault(g_good) == 3);
    CHECK(stepsBeforeFault(g_bad) == 102);  // the two steps before the fault are kept

    CHECK(sumUntil(99) == 0 + 2 + 4 + 6 + 8);
    CHECK(sumUntil(6) == 0 + 2 + 4);

    CHECK(nested() == 111);
    CHECK(passedOn() == 1);
    CHECK(codeInFilter() == kAccessViolation);
    CHECK(throwsThrough());
    CHECK(divide(4) == 25 && divide(0) == -1);

    // a body that returned left no guard behind: a fault now, with no __try, would end the test, so prove it with one
    // more guarded fault that lands in its own handler and not in an old one
    CHECK(!readAt(g_bad, &v) && readAt(g_good, &v));

    // side stacks are reused: many guards, few stacks
    const int before = ::kero::seh::stacksMade();
    for (int i = 0; i < 100000; i++) readAt(i % 3 ? g_good : g_bad, &v);
    CHECK(::kero::seh::stacksMade() - before <= 1);

    // threads each have their own
    int okA = 0, okB = 0;
    std::thread a([&] {
        for (int i = 0; i < 20000; i++) okA += !readAt(g_bad, &v) && nested() == 111;
    });
    std::thread b([&] {
        int w = 0;
        for (int i = 0; i < 20000; i++) okB += readAt(g_good, &w) && w == 7;
    });
    a.join(), b.join();
    CHECK(okA == 20000 && okB == 20000);
    RESULT();
}
