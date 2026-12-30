// __try / __except on linux (kero/seh.h): the guard runs on a side stack while the body runs on its own
#include "kero/seh.h"

#include <vicehook/main.h>

#include <sys/mman.h>
#include <unistd.h>

#include <csignal>
#include <mutex>
#include <vector>

/**
 * switch stacks: the callee-saved registers, mxcsr and the x87 control word kept on this one, its stack pointer in
 * save, then the same taken back from to
 *
 * @param save where this context's stack pointer goes
 * @param to the context to go on with
 */
extern "C" void kero_seh_switch(kero::seh::Context* save, const kero::seh::Context* to);

/** where a new side stack starts: its Try in r12 */
extern "C" void kero_seh_start();

asm(R"(
    .text
    .p2align 4
    .globl kero_seh_switch
    .hidden kero_seh_switch
    .type kero_seh_switch, @function
kero_seh_switch:
    push %rbp
    push %rbx
    push %r12
    push %r13
    push %r14
    push %r15
    sub $8, %rsp
    stmxcsr (%rsp)
    fnstcw 4(%rsp)
    mov %rsp, (%rdi)
    mov (%rsi), %rsp
    ldmxcsr (%rsp)
    fldcw 4(%rsp)
    add $8, %rsp
    pop %r15
    pop %r14
    pop %r13
    pop %r12
    pop %rbx
    pop %rbp
    ret
    .size kero_seh_switch, .-kero_seh_switch

    .p2align 4
    .globl kero_seh_start
    .hidden kero_seh_start
    .type kero_seh_start, @function
kero_seh_start:
    mov %r12, %rdi
    and $-16, %rsp
    call kero_seh_side
    ud2
    .size kero_seh_start, .-kero_seh_start
)");

/** the side stack's first frame: the guard, then the jump back to the body */
extern "C" __attribute__((used)) void kero_seh_side(kero::seh::Try* t) { t->onSide(); }

namespace kero::seh {

/** a side stack: mapped once, with a guard page under it, then kept for the next __try of its thread */
struct Stack {
    Stack* next;
    char* low;
    size_t size;
};

namespace {

// room for the guard's own frames (vicehook's, pengvin's), and pengvin setting its guard up on the first call
constexpr size_t kStackSize = 128 * 1024;

constexpr int kIdle = 0, kArmed = 1, kFaulted = 2;

// windows' codes for what the signals stand for
constexpr uint32_t kAccessViolation = 0xC0000005, kIllegalInstruction = 0xC000001D, kDivideByZero = 0xC0000094,
                   kUnsuccessful = 0xC0000001;

// a thread's free side stacks and last fault code: plain values, so the library unloads with no thread-exit hooks
thread_local Stack* t_free;
thread_local uint32_t t_code;

std::mutex g_lock;
std::vector<Stack*>* g_all;

/** a side stack, from this thread's free ones or newly mapped; null when no memory is left */
Stack* take() {
    if (Stack* s = t_free) {
        t_free = s->next;
        return s;
    }
    const size_t page = static_cast<size_t>(sysconf(_SC_PAGESIZE));
    void* m = mmap(nullptr, kStackSize + page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_STACK, -1, 0);
    if (m == MAP_FAILED) return nullptr;
    mprotect(m, page, PROT_NONE);
    auto* s = new Stack{nullptr, static_cast<char*>(m), kStackSize + page};
    std::lock_guard<std::mutex> lock(g_lock);
    if (!g_all) g_all = new std::vector<Stack*>();
    g_all->push_back(s);
    return s;
}

void give(Stack* s) {
    s->next = t_free;
    t_free = s;
}

uint32_t codeOf(int sig) {
    switch (sig) {
        case SIGSEGV:
        case SIGBUS: return kAccessViolation;
        case SIGILL: return kIllegalInstruction;
        case SIGFPE: return kDivideByZero;
        default: return kUnsuccessful;
    }
}

/** the side stacks go with the library: no __try runs while it unloads */
__attribute__((destructor)) void unmapAll() {
    std::lock_guard<std::mutex> lock(g_lock);
    if (!g_all) return;
    for (Stack* s : *g_all) {
        munmap(s->low, s->size);
        delete s;
    }
    delete g_all;
    g_all = nullptr;
}

volatile int* volatile g_nowhere = reinterpret_cast<volatile int*>(uintptr_t{0x10});

}  // namespace

__attribute__((noinline)) void Try::arm() {
    stack_ = take();
    if (!stack_) {
        t_code = kUnsuccessful;
        state_ = kFaulted;
        __builtin_longjmp(jump, 1);
    }
    // the frame kero_seh_switch pops: mxcsr and the x87 control word, r15 to rbp, then kero_seh_start
    uint32_t mxcsr = __builtin_ia32_stmxcsr();
    uint16_t fpucw = 0;
    asm volatile("fnstcw %0" : "=m"(fpucw));
    auto* top = reinterpret_cast<uint64_t*>((reinterpret_cast<uintptr_t>(stack_->low + stack_->size)) & ~uintptr_t{15});
    uint64_t* sp = top - 8;
    sp[0] = mxcsr | (static_cast<uint64_t>(fpucw) << 32);
    sp[1] = sp[2] = sp[3] = 0;                     // r15, r14, r13
    sp[4] = reinterpret_cast<uint64_t>(this);       // r12: kero_seh_start's Try
    sp[5] = sp[6] = 0;                             // rbx, rbp
    sp[7] = reinterpret_cast<uint64_t>(&kero_seh_start);
    side_.sp = sp;
    state_ = kArmed;
    kero_seh_switch(&body_, &side_);
}

void Try::onSide() {
    int sig = 0;
    const BOOL ok = faultGuard([](void* p) { static_cast<Try*>(p)->guarded(); }, this, &sig);
    if (!ok) {
        // a fault in the body, or no guard at all: the stack is free again, and the __except block runs
        t_code = codeOf(sig);
        state_ = kFaulted;
        give(stack_);
        stack_ = nullptr;
        __builtin_longjmp(jump, 1);
    }
    // the body is over and ~Try waits: back to it, never to come here again
    state_ = kIdle;
    kero_seh_switch(&side_, &body_);
    __builtin_unreachable();
}

void Try::guarded() {
    // under the guard: the body runs on its own stack, until ~Try comes back here
    kero_seh_switch(&side_, &body_);
}

Try::~Try() {
    if (state_ != kArmed) return;
    kero_seh_switch(&body_, &side_);
    give(stack_);
    stack_ = nullptr;
}

void Try::caught(long filter) {
    // EXCEPTION_CONTINUE_SEARCH: the __try around this one has it. EXCEPTION_EXECUTE_HANDLER, and
    // EXCEPTION_CONTINUE_EXECUTION, which can't be done here, are this one's
    if (filter == 0) raise();
}

uint32_t lastCode() { return t_code; }

void raise() {
    (void)*g_nowhere;
    __builtin_trap();
}

int stacksMade() {
    std::lock_guard<std::mutex> lock(g_lock);
    return g_all ? static_cast<int>(g_all->size()) : 0;
}

}  // namespace kero::seh
