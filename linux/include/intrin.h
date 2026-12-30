/**
 * intrin.h for kerosene on linux: msvc's intrinsics as gcc and clang have them
 *
 * __readgsqword knows one offset, 0x58, the game's TLS block, which vicehook gives (getGameTls)
 */
#pragma once

#include <vicehook/main.h>

#include <x86intrin.h>

#include <cstdint>
#include <type_traits>

#define _ReturnAddress() __builtin_return_address(0)
#define _AddressOfReturnAddress() (static_cast<void*>(static_cast<char*>(__builtin_frame_address(0)) + sizeof(void*)))
#define __debugbreak() __builtin_trap()
#define __assume(e) ((e) ? (void)0 : __builtin_unreachable())

inline uint64_t __readgsqword(unsigned long offset) {
    return offset == 0x58 ? reinterpret_cast<uint64_t>(getGameTls()) : 0;
}

inline long _InterlockedIncrement(volatile long* p) { return __atomic_add_fetch(p, 1, __ATOMIC_SEQ_CST); }
inline long _InterlockedDecrement(volatile long* p) { return __atomic_sub_fetch(p, 1, __ATOMIC_SEQ_CST); }
inline long _InterlockedExchange(volatile long* p, long v) { return __atomic_exchange_n(p, v, __ATOMIC_SEQ_CST); }
inline long _InterlockedCompareExchange(volatile long* p, long exchange, long comparand) {
    __atomic_compare_exchange_n(p, &comparand, exchange, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    return comparand;
}
inline int32_t _InterlockedIncrement(volatile int32_t* p) { return __atomic_add_fetch(p, 1, __ATOMIC_SEQ_CST); }
inline int32_t _InterlockedDecrement(volatile int32_t* p) { return __atomic_sub_fetch(p, 1, __ATOMIC_SEQ_CST); }
inline int32_t _InterlockedExchange(volatile int32_t* p, int32_t v) { return __atomic_exchange_n(p, v, __ATOMIC_SEQ_CST); }
inline int32_t _InterlockedCompareExchange(volatile int32_t* p, int32_t exchange, int32_t comparand) {
    __atomic_compare_exchange_n(p, &comparand, exchange, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    return comparand;
}
// the 64 bit ones take long long as on windows, or int64_t (long on linux)
template <typename T>
using KeroWord64 = std::enable_if_t<std::is_integral_v<T> && sizeof(T) == 8, T>;
template <typename T>
inline KeroWord64<T> _InterlockedIncrement64(volatile T* p) { return __atomic_add_fetch(p, 1, __ATOMIC_SEQ_CST); }
template <typename T>
inline KeroWord64<T> _InterlockedDecrement64(volatile T* p) { return __atomic_sub_fetch(p, 1, __ATOMIC_SEQ_CST); }
template <typename T>
inline KeroWord64<T> _InterlockedExchange64(volatile T* p, long long v) { return __atomic_exchange_n(p, T(v), __ATOMIC_SEQ_CST); }
template <typename T>
inline KeroWord64<T> _InterlockedExchangeAdd64(volatile T* p, long long v) { return __atomic_fetch_add(p, T(v), __ATOMIC_SEQ_CST); }
template <typename T>
inline KeroWord64<T> _InterlockedOr64(volatile T* p, long long v) { return __atomic_fetch_or(p, T(v), __ATOMIC_SEQ_CST); }
template <typename T>
inline KeroWord64<T> _InterlockedAnd64(volatile T* p, long long v) { return __atomic_fetch_and(p, T(v), __ATOMIC_SEQ_CST); }
template <typename T>
inline KeroWord64<T> _InterlockedCompareExchange64(volatile T* p, long long exchange, long long comparand) {
    T expected = T(comparand);
    __atomic_compare_exchange_n(p, &expected, T(exchange), false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    return expected;
}

/** cmpxchg16b: dest (16 aligned) becomes high:low when it holds what result holds, else result gets what it holds */
template <typename T, typename R>
inline std::enable_if_t<sizeof(T) == 8 && sizeof(R) == 8, unsigned char> _InterlockedCompareExchange128(
    volatile T* dest, long long high, long long low, R* result) {
    unsigned char ok;
    asm volatile("lock cmpxchg16b %1"
                 : "=@ccz"(ok), "+m"(*reinterpret_cast<volatile __int128*>(dest)), "+a"(result[0]), "+d"(result[1])
                 : "b"(low), "c"(high)
                 : "memory");
    return ok;
}

inline unsigned char _BitScanForward(unsigned long* index, unsigned long mask) {
    if (!mask) return 0;
    *index = static_cast<unsigned long>(__builtin_ctzl(mask));
    return 1;
}
inline unsigned char _BitScanReverse(unsigned long* index, unsigned long mask) {
    if (!mask) return 0;
    *index = static_cast<unsigned long>(63 - __builtin_clzl(mask));
    return 1;
}
inline unsigned char _BitScanForward64(unsigned long* index, uint64_t mask) {
    if (!mask) return 0;
    *index = static_cast<unsigned long>(__builtin_ctzll(mask));
    return 1;
}
inline unsigned char _BitScanReverse64(unsigned long* index, uint64_t mask) {
    if (!mask) return 0;
    *index = static_cast<unsigned long>(63 - __builtin_clzll(mask));
    return 1;
}
inline unsigned int __popcnt(unsigned int v) { return static_cast<unsigned int>(__builtin_popcount(v)); }
inline uint64_t __popcnt64(uint64_t v) { return static_cast<uint64_t>(__builtin_popcountll(v)); }
inline uint16_t _byteswap_ushort(uint16_t v) { return __builtin_bswap16(v); }
inline uint32_t _byteswap_ulong(uint32_t v) { return __builtin_bswap32(v); }
inline uint64_t _byteswap_uint64(uint64_t v) { return __builtin_bswap64(v); }
