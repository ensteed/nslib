#pragma once
#include <cstdint>
#include <cstddef>
#include <cassert>
#include "osdef.h"

// Check if all of the flags in provided flags
#define test_all_flags(bitmask, flags) (((bitmask) & (flags)) == (flags))

// Check if any of the bits provided in \param flags are set in \param bitmask
#define test_flags(bitmask, flags) (((bitmask) & (flags)) != 0)

// Unset all of the bits provided by \param flags in \param bitmask
#define unset_flags(bitmask, flags) ((bitmask) &= ~(flags))

// Set all of the bits provided by \param flags in \param bitmask
#define set_flags(bitmask, flags) ((bitmask) |= (flags))

#define set_flag_from_bool(bitmask, flag, boolval) ((boolval) ? set_flags(bitmask, flag) : unset_flags(bitmask, flag))

#define ARR_SIZE(x) (sizeof(x) / sizeof((x)[0]))

#define intern static

#define SMALL_STR_LEN 24

#define op_eq_func(type) inline bool operator==(const type &lhs, const type &rhs)

#define op_neq_func(type)                                                                                                                  \
    inline bool operator!=(const type &lhs, const type &rhs)                                                                               \
    {                                                                                                                                      \
        return !(lhs == rhs);                                                                                                              \
    }

#define op_eq_func_tt(type)                                                                                                                \
    template<typename T>                                                                                                                   \
    inline bool operator==(const type<T> &lhs, const type<T> &rhs)

#define op_neq_func_tt(type)                                                                                                               \
    template<typename T>                                                                                                                   \
    inline bool operator!=(const type<T> &lhs, const type<T> &rhs)                                                                         \
    {                                                                                                                                      \
        return !(lhs == rhs);                                                                                                              \
    }

#if defined(NDEBUG)
    #define asrt(param) (!(param)) ? elog("Assertion: " #param " failed") : (void)0
    #define asrt_break(msg) elog("Assertion break: " #msg)
#else
    #define asrt assert
    #define asrt_break(msg) assert(!msg)
#endif

#define asrt_log_msg(expr, msg, ...)                                                                                                       \
    do {                                                                                                                                   \
        b8 asrt_ok = (expr);                                                                                                               \
        if (!asrt_ok) {                                                                                                                    \
            elog(msg, __VA_ARGS__);                                                                                                        \
        }                                                                                                                                  \
        asrt(asrt_ok);                                                                                                                     \
    } while (0)

#define asrt_log(expr)                                                                                                                     \
    do {                                                                                                                                   \
        b8 asrt_ok = (expr);                                                                                                               \
        asrt(asrt_ok);                                                                                                                     \
        if (asrt_ok) {                                                                                                                     \
            ilog("asrt ok: %s", #expr);                                                                                                    \
        }                                                                                                                                  \
    } while (0)

namespace nslib
{
using s8 = int8_t;
using u8 = uint8_t;
using s16 = int16_t;
using u16 = uint16_t;
using s32 = int32_t;
using u32 = uint32_t;
using s64 = int64_t;
using u64 = uint64_t;
// For printing 64 bit values (handles etc) - cast to ull and use %llu/%llx, which is correct on every platform where
// u64 itself has no single printf specifier (unsigned long on 64 bit linux, unsigned long long on 32 bit arm/windows)
using ull = unsigned long long;
using uchar = unsigned char;
using wchar = wchar_t;
using c16 = char16_t;
using c32 = char32_t;
using sizet = std::size_t;
using f32 = float;
using f64 = double;
using f128 = long double;
using b8 = bool;
using b16 = u16;
using b32 = u32;
using cstr = const char *;
using uptr = uintptr_t;

const sizet KB_SIZE = 1024;
const sizet MB_SIZE = 1024 * KB_SIZE;

struct mem_arena_group_sizes
{
    sizet free_list{4000 * MB_SIZE};
    sizet stack{100 * MB_SIZE};
    sizet scratch_flinear{100 * MB_SIZE};
};

// Zero base
template<class T>
constexpr T make_flag(u32 bit)
{
    return T(1) << bit;
}

using idx_t = u32;
using key_t = u64;
using small_str = char[SMALL_STR_LEN];

#define get_idx_item(array, id) is_valid(id) ? &array[id] : nullptr
#define get_idxn_item(array, id, n) (id < n) ? &array[id] : nullptr
#define get_idxn_arr_item(array, id) get_idxn_item(array, id, array.size)

inline constexpr const u64 INVALID_ID = ~(0UL);
inline constexpr const sizet INVALID_SIZET_IDX = ~(0UL);
inline constexpr const idx_t INVALID_IDX = ~(0U);
inline constexpr const u8 INVALID_U8_IDX = ~((u8)0U);

struct null_type
{};

template<typename T>
struct array_view
{
    const T *items;
    sizet count;
};

#if defined(PLATFORM_APPLE_MACOS)
inline bool is_valid(u64 v)
{
    return (v != INVALID_SIZET_IDX);
}
#endif

inline bool is_valid(sizet v)
{
    return (v != INVALID_SIZET_IDX);
}
inline bool is_valid(u32 v)
{
    return (v != INVALID_IDX);
}

} // namespace nslib
