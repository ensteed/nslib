#pragma once
#include "../containers/array.h"
#include "../assets/asset_defs.h"

namespace nslib
{
template<typename HandleType>
struct asset_removal_entry
{
    HandleType rhndl;
};

template<typename HandleType>
struct renderer_asset_ext
{
    array<asset_removal_entry<HandleType>> removed;
};

template<typename PoolType, typename HandleType>
void init_asset_ext(PoolType *pt, renderer_asset_ext<HandleType> *ext)
{
    arr_init(&ext->removed, &pt->fl, pt->assets.slots.capacity);
}

template<typename PoolType, typename HandleType>
void terminate_asset_ext(PoolType *pt, renderer_asset_ext<HandleType> *ext)
{
    arr_terminate(&ext->removed);
}

template<typename PoolType, typename HandleType>
void asset_created(PoolType *pt, renderer_asset_ext<HandleType> *ext, const slot_handle<typename PoolType::asset_t> &ahndl)
{
    auto ast = get_asset(pt, ahndl);
    ast->rhndl = {};
}

template<typename PoolType, typename HandleType>
void asset_destroyed(PoolType *pt, renderer_asset_ext<HandleType> *ext, const slot_handle<typename PoolType::asset_t> &ahndl)
{
    auto ast = get_asset(pt, ahndl);
    if (is_valid(ast->rhndl)) arr_emplace_back(&ext->removed, ast->rhndl);
}

} // namespace nslib
