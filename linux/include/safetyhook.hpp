/**
 * safetyhook.hpp for kerosene on linux: the part of safetyhook 0.7 kerosene uses
 *
 * hooks are never made yet, so every create_* gives an empty hook and kerosene leaves the feature off. vicehook's
 * hookInstall takes their place later
 */
#pragma once

#include <cstdint>
#include <type_traits>
#include <utility>

namespace safetyhook {

/** an sse register, as the mid hook saved it */
struct Xmm {
    union {
        uint8_t u8[16];
        uint16_t u16[8];
        uint32_t u32[4];
        uint64_t u64[2];
        float f32[4];
        double f64[2];
    };
};

/** the registers at a mid hook, in safetyhook's x64 order */
struct Context64 {
    Xmm xmm0, xmm1, xmm2, xmm3, xmm4, xmm5, xmm6, xmm7, xmm8, xmm9, xmm10, xmm11, xmm12, xmm13, xmm14, xmm15;
    uintptr_t rflags, r15, r14, r13, r12, r11, r10, r9, r8, rdi, rsi, rdx, rcx, rbx, rax, rbp, rsp, trampoline_rsp, rip;
};
using Context = Context64;

using MidHookFn = void (*)(Context&);

namespace detail {

/**
 * an address given as an integer or a pointer
 *
 * @param at the address
 *
 * @returns {void*} it as a pointer
 */
template <typename T>
void* address(T at) {
    if constexpr (std::is_integral_v<T>) return reinterpret_cast<void*>(static_cast<uintptr_t>(at));
    else return const_cast<void*>(reinterpret_cast<const void*>(at));
}

}  // namespace detail

/** a hook over a function's first bytes, calling a detour */
class InlineHook {
public:
    enum Flags : int { Default = 0, StartDisabled = 1 };

    InlineHook() = default;
    InlineHook(const InlineHook&) = delete;
    InlineHook& operator=(const InlineHook&) = delete;
    InlineHook(InlineHook&& other) noexcept { *this = std::move(other); }
    InlineHook& operator=(InlineHook&& other) noexcept {
        if (this != &other) {
            reset();
            m_target = std::exchange(other.m_target, nullptr);
            m_destination = std::exchange(other.m_destination, nullptr);
            m_trampoline = std::exchange(other.m_trampoline, nullptr);
        }
        return *this;
    }
    ~InlineHook() { reset(); }

    explicit operator bool() const { return m_trampoline != nullptr; }

    bool enable() { return m_trampoline != nullptr; }
    bool disable() { return m_trampoline != nullptr; }
    void reset() { m_target = m_destination = m_trampoline = nullptr; }

    void* target() const { return m_target; }
    uintptr_t target_address() const { return reinterpret_cast<uintptr_t>(m_target); }
    void* destination() const { return m_destination; }

    /**
     * call the function under the hook
     *
     * @param args its arguments
     *
     * @returns {R} what it gives, or a zero R from an empty hook
     */
    template <typename R, typename... A>
    R call(A... args) {
        if (!m_trampoline) return R();
        return reinterpret_cast<R (*)(A...)>(m_trampoline)(args...);
    }
    template <typename R, typename... A>
    R unsafe_call(A... args) {
        return call<R>(args...);
    }

private:
    void* m_target = nullptr;
    void* m_destination = nullptr;
    void* m_trampoline = nullptr;
};

/** a hook partway through a function, handing its registers to a callback */
class MidHook {
public:
    enum Flags : int { Default = 0, StartDisabled = 1 };

    MidHook() = default;
    MidHook(const MidHook&) = delete;
    MidHook& operator=(const MidHook&) = delete;
    MidHook(MidHook&& other) noexcept { *this = std::move(other); }
    MidHook& operator=(MidHook&& other) noexcept {
        if (this != &other) {
            reset();
            m_target = std::exchange(other.m_target, nullptr);
            m_destination = std::exchange(other.m_destination, nullptr);
            m_installed = std::exchange(other.m_installed, false);
        }
        return *this;
    }
    ~MidHook() { reset(); }

    explicit operator bool() const { return m_installed; }

    bool enable() { return m_installed; }
    bool disable() { return m_installed; }
    void reset() {
        m_target = nullptr;
        m_destination = nullptr;
        m_installed = false;
    }

    void* target() const { return m_target; }
    uintptr_t target_address() const { return reinterpret_cast<uintptr_t>(m_target); }
    MidHookFn destination() const { return m_destination; }

private:
    void* m_target = nullptr;
    MidHookFn m_destination = nullptr;
    bool m_installed = false;
};

/**
 * hook a function's first bytes
 *
 * @param target the function
 * @param destination the detour
 * @param flags whether it starts off
 *
 * @returns {InlineHook} an empty hook: none are made on linux yet
 */
template <typename T, typename D>
InlineHook create_inline(T target, D destination, InlineHook::Flags flags = InlineHook::Default) {
    (void)detail::address(target);
    (void)detail::address(destination);
    (void)flags;
    return {};
}

/**
 * hook partway through a function
 *
 * @param target the instruction
 * @param destination the callback
 * @param flags whether it starts off
 *
 * @returns {MidHook} an empty hook: none are made on linux yet
 */
template <typename T>
MidHook create_mid(T target, MidHookFn destination, MidHook::Flags flags = MidHook::Default) {
    (void)detail::address(target);
    (void)destination;
    (void)flags;
    return {};
}

}  // namespace safetyhook

using SafetyHookContext = safetyhook::Context;
using SafetyHookInline = safetyhook::InlineHook;
using SafetyHookMid = safetyhook::MidHook;
