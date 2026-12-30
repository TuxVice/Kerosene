/**
 * __try / __except on linux, over vicehook's faultGuard (pengvin's fault guard)
 *
 * __try takes a __builtin_setjmp in the function, then starts the guard on a small stack of its own: the guarded
 * function switches straight back, and the body runs where it is written, so a return, break or continue in it leaves
 * the body as on windows. a fault lands in the guard, on its own stack, which jumps back to the __try: the __except
 * block runs. leaving the body any other way ends the guard in Try's destructor.
 *
 * as with msvc, nothing in a __try may need a destructor, and a body must not wait (scriptWait): the guard belongs to
 * the thread, not to the script's fiber
 */
#pragma once

#include <cstdint>

namespace kero::seh {

/** the stack pointer a context was left at */
struct Context {
    void* sp;
};

struct Stack;

/** one __try: its jump buffer, and the guard on its own stack while the body runs */
class Try {
public:
    Try() = default;
    Try(const Try&) = delete;
    Try& operator=(const Try&) = delete;
    ~Try();

    /** __builtin_setjmp's buffer: five words */
    void* jump[5];

    /**
     * start the guard, then go on with the body
     *
     * when no guard can be had, the fault path is taken: the __except block runs and the body never does
     */
    void arm();

    /**
     * after a fault: the __except block takes it, or the __try around this one does
     *
     * @param filter the __except filter's value: EXCEPTION_EXECUTE_HANDLER (1) takes it here, EXCEPTION_CONTINUE_SEARCH
     * (0) raises it again for the __try around this one
     */
    void caught(long filter);

    // the side stack's own steps (try.cpp)
    void onSide();
    void guarded();

private:
    Context body_{};
    Context side_{};
    Stack* stack_ = nullptr;
    int state_ = 0;
};

/** the code of the last fault a __try on this thread caught (GetExceptionCode) */
uint32_t lastCode();

/** a fault on purpose, for the guard around this one: what raising an exception again does */
[[noreturn]] void raise();

/** side stacks made so far, in use or free, for the tests */
int stacksMade();

}  // namespace kero::seh

// __try { body } __except (filter) { handler }: the body under the guard, the handler after a fault. __try opens a
// block that __except closes, so a __try needs its __except (there is no __finally). the filter may hold a comma.
// libstdc++ has a __try of its own (try), used inside its headers: every standard header must be read before this one
#undef __try
#undef __except
#define __try                                                              \
    if (::kero::seh::Try kero_try_; __builtin_setjmp(kero_try_.jump) == 0) { \
        kero_try_.arm();
#define __except(...) \
    }                 \
    else if (kero_try_.caught(static_cast<long>((__VA_ARGS__))); true)
