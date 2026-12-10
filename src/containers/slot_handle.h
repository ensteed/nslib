#pragma once
#include "../basic_types.h"

namespace nslib {

struct slot_id
{
    union
    {
        // Combined id
        u64 id;
        struct
        {
            // Slot index
            idx_t si;
            // Generation id
            u32 gen_id;
        };
    };
};

op_eq_func(slot_id)
{
    return lhs.id == rhs.id;
}

op_neq_func(slot_id);

inline bool is_valid(const slot_id &h)
{
    return h.gen_id != 0;
}
    
// A slot_id typed by what it names so handles into different pools can't be mixed up
template<typename T>
struct slot_handle
{
    slot_id sid;
};

op_eq_func_tt(slot_handle)
{
    return lhs.sid == rhs.sid;
}

op_neq_func_tt(slot_handle);

template<typename T>
bool is_valid(slot_handle<T> h)
{
    return is_valid(h.sid);
}

template<typename T>
struct slot_pool_item
{
    T item{};
    u32 gen_id{};
};

template<typename T>
struct slot_item_ref
{
    slot_handle<T> hndl;
    T *item;
};


template<typename T>
struct slot_item_const_ref
{
    slot_handle<T> hndl;
    const T *item;
};

op_eq_func_tt(slot_item_ref)
{
    return lhs.item == rhs.item && lhs.hndl == rhs.hndl;
}

op_neq_func_tt(slot_item_ref);

template<typename T>
bool is_valid(const slot_item_ref<T> &ref)
{
    return is_valid(ref.hndl) && ref.item;
}

template<typename T>
bool is_valid(const slot_item_const_ref<T> &ref)
{
    return is_valid(ref.hndl) && ref.item;
}
    
}
