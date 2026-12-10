#pragma once

#include "archive_common.h"

namespace nslib
{

struct version_info
{
    int major;
    int minor;
    int patch;
};
pup_func(version_info)
{
    pup_member(major);
    pup_member(minor);
    pup_member(patch);
}

template<class F, class S>
struct key_val_pair
{
    F key;
    S value;
};

template<class F, class S>
struct pair
{
    F first;
    S second;
};

u64 generate_rand_seed();
u64 generate_unique_id();
u16 get_username_hash();

constexpr size_t align_up(size_t block, size_t alignment)
{
    return ((block + alignment - 1) / alignment) * alignment;
}

constexpr u32 log2_pow2(u64 v)
{
    u32 n = 0;
    while (v > 1) {
        v >>= 1;
        ++n;
    }
    return n;
}

template<typename T>
inline constexpr u32 BITSET_SHIFT = log2_pow2(sizeof(T) * 8); // u64 -> 6, u32 -> 5, u8 -> 3

template<typename T>
inline constexpr T BITSET_MASK = (T)(sizeof(T) * 8 - 1); // u64 -> 63

template<typename T = u64>
u32 bitset_entry_count(u32 total_bits)
{
    constexpr u32 bits_per_entry = sizeof(T) * 8;
    return (total_bits + bits_per_entry - 1) / bits_per_entry;
}

// Sets the bit bit_i in a bitset array where T is some type of integer if unset and returns true,
// otherwise returns false if already set
template<integral T = u64>
bool bitset_set_bit(idx_t bit_i, T *bitset)
{
    u32 dirty_ind = bit_i >> BITSET_SHIFT<T>;    // Divide by 64
    T flag = ((T)1 << (bit_i & BITSET_MASK<T>)); //  & 63 is same as % 64 since 64 is power of 2
    if (test_flags(bitset[dirty_ind], flag)) return false;
    set_flags(bitset[dirty_ind], flag);
    return true;
}

// Checks bit bit_i in a bitset array where T is some type of integer
// Returns if bit is set (true) or not (false)
template<integral T = u64>
bool bitset_test_bit(idx_t bit_i, T *bitset)
{
    u32 dirty_ind = bit_i >> BITSET_SHIFT<T>;    // Divide by 64
    T flag = ((T)1 << (bit_i & BITSET_MASK<T>)); //  & 63 is same as % 64 since 64 is power of 2
    return test_flags(bitset[dirty_ind], flag);
}

// Clears the bit bit_i in a bitset array where T is some type of integer if set and returns true,
// otherwise returns false if already cleared
template<integral T = u64>
bool bitset_clear_bit(idx_t bit_i, T *bitset)
{
    u32 dirty_ind = bit_i >> BITSET_SHIFT<T>;    // Divide by power of 2
    T flag = ((T)1 << (bit_i & BITSET_MASK<T>)); // Mod by power of 2
    if (!test_flags(bitset[dirty_ind], flag)) return false;
    unset_flags(bitset[dirty_ind], flag);
    return true;
}

// Copy the bit from src_bit_i to dest_bit_i and clear src_bit_i
template<integral T = u64>
void bitset_copy_clear(idx_t dest_bit_i, idx_t src_bit_i, T *bitset)
{
    // Now we also need to swap our dirty bits
    u32 dest_i = dest_bit_i >> BITSET_SHIFT<T>; // divide by 64
    u32 src_i = src_bit_i >> BITSET_SHIFT<T>;
    T dest_flag = (T)1 << (dest_bit_i & BITSET_MASK<T>);
    T src_flag = (T)1 << (src_bit_i & BITSET_MASK<T>);

    // Get if the src bit was set, clear both src and dest bits, then set dest bit if src was set
    b8 was_set = test_flags(bitset[src_i], src_flag);
    unset_flags(bitset[src_i], src_flag);
    unset_flags(bitset[dest_i], dest_flag);
    if (was_set && src_bit_i != dest_bit_i) set_flags(bitset[dest_i], dest_flag);
}

// Returns the number of set bits in x
inline u32 popcount(u64 x)
{
#if defined(_MSC_VER) && defined(_M_X64)
    return (u32)__popcnt64(x);
#elif defined(__GNUC__) || defined(__clang__)
    return (u32)__builtin_popcountll(x);
#else
    x = x - ((x >> 1) & 0x5555555555555555ull);
    x = (x & 0x3333333333333333ull) + ((x >> 2) & 0x3333333333333333ull);
    x = (x + (x >> 4)) & 0x0f0f0f0f0f0f0f0full;
    return (u32)((x * 0x0101010101010101ull) >> 56);
#endif
}

// Returns the number of set bits in the first total_bits bits of bitset. Any bits at index >= total_bits in the final
// entry are ignored
template<integral T = u64>
u32 bitset_count(u32 total_bits, const T *bitset)
{
    u32 full_entries = total_bits >> BITSET_SHIFT<T>; // Divide by power of 2
    u32 count = 0;
    for (u32 i = 0; i < full_entries; ++i) {
        count += popcount(bitset[i]);
    }

    // Mask off anything past total_bits in the final partial entry
    u32 tail_bits = total_bits & (u32)BITSET_MASK<T>; // Mod by power of 2
    if (tail_bits) {
        T mask = (T)(((T)1 << tail_bits) - 1);
        count += popcount((T)(bitset[full_entries] & mask));
    }
    return count;
}

pup_func_tt(key_val_pair)
{
    pup_member(key);
    pup_member(value);
}

pup_func_tt(pair)
{
    pup_member(first);
    pup_member(second);
}

} // namespace nslib
