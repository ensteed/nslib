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
    // Render dirty for those types that use it
    array<u64> render_dirty{};
};

template<typename PoolType, typename HandleType>
void init_asset_ext(PoolType *pt, renderer_asset_ext<HandleType> *ext)
{
    arr_init(&ext->removed, &pt->fl, pt->assets.slots.size);
    u32 entry_cnt = bitset_entry_count(pt->assets.slots.size);
    arr_init(&ext->render_dirty, &pt->fl, entry_cnt);
    arr_resize(&ext->render_dirty, entry_cnt);
}

template<typename PoolType, typename HandleType>
void terminate_asset_ext(PoolType *pt, renderer_asset_ext<HandleType> *ext)
{
    arr_terminate(&ext->render_dirty);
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
    bitset_clear_bit(ahndl.sid.si, ext->render_dirty.data);
    if (is_valid(ast->rhndl)) arr_emplace_back(&ext->removed, ast->rhndl);
}

template<typename T, typename Ext>
void process_render_asset_updates(asset_pool<T, Ext> *apool)
{
    for (u32 di = 0; di < apool->dirty.size; ++di) {
        u64 word = apool->dirty[di];
        while (word) {
            u32 bit = ctz(word);
            auto flag = make_flag<u64>(bit);
            // Mark render update
            set_flags(apool->ext.render_dirty[di], flag);
            unset_flags(word, flag);
        }
        apool->dirty[di] = word;
    }
}

} // namespace nslib
