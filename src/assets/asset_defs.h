#pragma once
#include "../rid.h"

namespace nslib
{

template<typename T>
struct slot_handle;

template<typename T>
struct slot_item_ref;

template<typename T>
struct slot_item_const_ref;

enum asset_type : u32
{
    ASSET_TYPE_GEOMETRY,
    ASSET_TYPE_TEXTURE,
    ASSET_TYPE_MATERIAL,
    ASSET_TYPE_TECHNIQUE,
    ASSET_TYPE_SHADER,
    ASSET_TYPE_USER,
};

enum asset_bits : u32
{
    ASSET_LOADED_BIT,
    ASSET_USER_BASE_BIT,
};
using asset_flags = u32;

const sizet ASSET_POOL_MEMORY_BUDGETS[ASSET_TYPE_USER] = {
    1 * MB_SIZE,
    200 * MB_SIZE,
    1 * MB_SIZE,
    1 * MB_SIZE,
    100 * MB_SIZE,
};

const u32 ASSET_POOL_ITEM_BUDGETS[ASSET_TYPE_USER] = {
    256,
    20,
    256,
    128,
    128,
};

template<typename T>
using asset_handle = slot_handle<T>;

template<typename T>
using asset_item_ref = slot_item_ref<T>;

template<typename T>
using asset_item_const_ref = slot_item_const_ref<T>;

template<typename T>
struct asset_ref
{
    union
    {
        asset_handle<T> hndl;
        rid id;
    };
};

template<typename T, typename Ext>
struct asset_pool;

} // namespace nslib
