// faultGuard as pengvin's guard does it, for tests that link no vicehook: the guarded call's callee-saved registers and
// stack pointer are kept, and a fault is sent back there by changing the signal context's rip. no longjmp, so landing
// on another stack than the fault's is fine, as in the game
#include <vicehook/main.h>

#include <signal.h>
#include <ucontext.h>

#include <cstdint>
#include <initializer_list>

namespace {

/** the guarded call's registers: rbx rbp r12-r15 rsp rip, then mxcsr, and what the fault was */
struct Buf {
    uint64_t regs[8];
    uint32_t mxcsr;
    uint32_t faulted;
    uint32_t signal;
};

thread_local Buf* t_active;

}  // namespace

extern "C" void kero_test_guard_enter(Buf* buf, void (*fn)(void*), void* arg);
extern "C" void kero_test_guard_land();

asm(R"(
    .text
    .p2align 4
    .globl kero_test_guard_enter
    .hidden kero_test_guard_enter
kero_test_guard_enter:
    mov %rbx, 0x00(%rdi)
    mov %rbp, 0x08(%rdi)
    mov %r12, 0x10(%rdi)
    mov %r13, 0x18(%rdi)
    mov %r14, 0x20(%rdi)
    mov %r15, 0x28(%rdi)
    lea 8(%rsp), %rax
    mov %rax, 0x30(%rdi)
    mov (%rsp), %rax
    mov %rax, 0x38(%rdi)
    stmxcsr 0x40(%rdi)
    mov %rdx, %rdi
    jmp *%rsi

    .p2align 4
    .globl kero_test_guard_land
    .hidden kero_test_guard_land
kero_test_guard_land:
    mov 0x00(%rdi), %rbx
    mov 0x08(%rdi), %rbp
    mov 0x10(%rdi), %r12
    mov 0x18(%rdi), %r13
    mov 0x20(%rdi), %r14
    mov 0x28(%rdi), %r15
    mov 0x30(%rdi), %rsp
    ldmxcsr 0x40(%rdi)
    mov 0x38(%rdi), %rax
    jmp *%rax
)");

namespace {

void onFault(int sig, siginfo_t*, void* context) {
    Buf* buf = t_active;
    if (!buf) {
        signal(sig, SIG_DFL);
        return;  // the fault happens again, with nothing to catch it
    }
    buf->faulted = 1;
    buf->signal = static_cast<uint32_t>(sig);
    auto* uc = static_cast<ucontext_t*>(context);
    uc->uc_mcontext.gregs[REG_RDI] = reinterpret_cast<greg_t>(buf);
    uc->uc_mcontext.gregs[REG_RIP] = reinterpret_cast<greg_t>(&kero_test_guard_land);
}

}  // namespace

extern "C" BOOL faultGuard(void (*fn)(void*), void* arg, int* signal) {
    static const bool installed = [] {
        struct sigaction sa{};
        sa.sa_sigaction = onFault;
        sa.sa_flags = SA_SIGINFO | SA_NODEFER;
        for (const int s : {SIGSEGV, SIGBUS, SIGILL, SIGFPE}) sigaction(s, &sa, nullptr);
        return true;
    }();
    (void)installed;
    Buf buf{};
    Buf* const outer = t_active;
    t_active = &buf;
    kero_test_guard_enter(&buf, fn, arg);
    t_active = outer;
    if (signal) *signal = buf.faulted ? static_cast<int>(buf.signal) : 0;
    return buf.faulted ? FALSE : TRUE;
}
