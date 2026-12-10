#pragma once
#include "asset_defs.h"
#include "../containers/slot_pool.h"
#include "../containers/hmap.h"

namespace nslib
{
u32 ctz(u64);

template<typename T>
struct asset_pool
{
    using asset_t = T;
    using iterator = asset_item_ref<T>;
    using const_iterator = asset_item_ref<const T>;

    // This is the total cache arena memory
    mem_arena fl{};
    // Usefuly for temporary allocs
    mem_arena *frame_linear{};
    mem_arena *stack{};

    // Asset id to slot handle
    hmap<rid, asset_handle<T>> amap{};
    slot_pool<T> assets{};
    // Sim dirty
    array<u64> dirty{};
    // Render dirty for those types that use it
    array<u64> render_dirty{};
};

struct mem_arena_set
{
    mem_arena *free_list;
    mem_arena *frame_linear;
    mem_arena *stack;
};

struct asset_cache
{
    small_str name{};
    // This contains the memory for all pools and should be large enough - will asrt if not
    mem_arena arena;
    // Usefuly for temporary allocs
    mem_arena *frame_linear{};
    mem_arena *stack{};

    array<void *> pools{};
};

// Initialize cache which will allocate a chunk of memory overall_mem_budget big for its arena using upstream passed in
// All pools added to cache will use the cache's arena as upstream, so overall mem budget must be large enough to fit
// all assets in all pools
void init_asset_cache(asset_cache *cache, sizet overall_mem_budget, const mem_arena_set &upstream, const char *name);

// Initialize asset pools for all asset types the engine knows about. If overall mem budget is 0, will use the budgets
// for each asset type. Both u32 and sizet budget pointers must be the same size as the number of default asset types
void init_asset_cache_default_types(asset_cache *cache,
                                    const char *name,
                                    const mem_arena_set &upstream,
                                    const u32 *item_budgets = ASSET_POOL_ITEM_BUDGETS,
                                    const sizet *mem_budgets = ASSET_POOL_MEMORY_BUDGETS,
                                    sizet overall_mem_budget = 0);

void terminate_asset_cache(asset_cache *cache);

// Terminate all of the default asset types from the above enum and typedefs
void terminate_asset_cache_default_types(asset_cache *cache);

template<typename T>
const asset_pool<T> *get_asset_pool(const asset_cache &cache)
{
    if (T::type_id < cache.pools.size) {
        return (asset_pool<T> *)cache.pools[T::type_id];
    }
    return nullptr;
}

template<typename T>
asset_pool<T> *get_asset_pool(asset_cache *cache)
{
    if (T::type_id < cache->pools.size) {
        return (asset_pool<T> *)cache->pools[T::type_id];
    }
    return nullptr;
}

template<typename T>
asset_pool<T>::iterator asset_pool_begin(asset_pool<T> *pool)
{
    return slot_pool_begin(&pool->assets);
}

template<typename T>
asset_pool<T>::const_iterator asset_pool_begin(const asset_pool<T> *pool)
{
    return slot_pool_begin(&pool->assets);
}

template<typename T>
asset_pool<T>::iterator asset_pool_rbegin(asset_pool<T> *pool)
{
    return slot_pool_rbegin(&pool->assets);
}

template<typename T>
asset_pool<T>::const_iterator asset_pool_rbegin(const asset_pool<T> *pool)
{
    return slot_pool_rbegin(&pool->assets);
}

template<typename T>
asset_pool<T>::iterator asset_pool_next(asset_pool<T> *pool, typename asset_pool<T>::iterator iter)
{
    return slot_pool_next(&pool->assets, iter);
}

template<typename T>
asset_pool<T>::const_iterator asset_pool_next(const asset_pool<T> *pool, typename asset_pool<T>::const_iterator iter)
{
    return slot_pool_next(&pool->assets, iter);
}

template<typename T>
asset_pool<T>::iterator asset_pool_prev(asset_pool<T> *pool, typename asset_pool<T>::iterator iter)
{
    return slot_pool_prev(&pool->assets, iter);
}

template<typename T>
asset_pool<T>::const_iterator asset_pool_prev(const asset_pool<T> *pool, typename asset_pool<T>::const_iterator iter)
{
    return slot_pool_prev(&pool->assets, iter);
}

template<typename T>
bool destroy_asset_pool(asset_cache *cache, asset_pool<T> *pool)
{
    asrt(pool);
    asrt(pool == cache->pools[T::type_id]);
    terminate_asset_pool(pool);
    mem_free(pool, cache->pools.arena);
    cache->pools[T::type_id] = {};
    return true;
}

template<typename T>
bool destroy_asset_pool(asset_cache *cache)
{
    asrt(cache);
    auto pool = get_asset_pool<T>(cache);
    return destroy_asset_pool(cache, pool);
}

template<typename T>
asset_item_ref<T> create_asset(asset_pool<T> *pool, const char *name)
{
    asrt(pool);
    auto aref = acquire_slot(&pool->assets);
    if (!is_valid(aref)) {
        return {};
    }

    aref.item->fl = &pool->fl;
    aref.item->frame_lin = pool->frame_linear;
    aref.item->stack = pool->stack;
    aref.item->id = generate_rid();
    auto item = hmap_insert(&pool->amap, aref.item->id, aref.hndl);
    if (!item) {
        release_slot(&pool->assets, aref.hndl);
        wlog("Generated id %lu had collision", aref.item->id.id);
        return {};
    }
    str_init(&aref.item->name, aref.item->fl);
    if (name) {
        str_copy(&aref.item->name, name);
    }
    init_asset(aref.item);
    mark_asset_dirty(pool, aref.hndl);
    return aref;
}

template<typename T>
asset_item_ref<T> create_asset(asset_pool<T> *pool, const T &copy, const char *new_asset_name)
{
    asrt(pool);
    auto dst = create_asset(pool, nullptr);
    if (is_valid(dst)) {
        rid gen_id = dst.item->id;
        *dst.item = copy;
        dst.item->fl = &pool->fl;
        dst.item->frame_lin = pool->frame_linear;
        dst.item->stack = pool->stack;
        dst.item->id = gen_id;
        if (new_asset_name) {
            str_copy(&dst.item->name, new_asset_name);
        }
    }
    return dst;
}

// Copy create for asset types that have a renderer handle (rhndl) - the copy should not share the source's handle
template<typename T>
asset_item_ref<T> create_render_asset_helper(asset_pool<T> *pool, const T &copy, const char *new_asset_name)
{
    asrt(pool);
    auto dst = create_asset<T>(pool, copy, new_asset_name);
    if (is_valid(dst)) {
        dst.item->rhndl = {};
    }
    return dst;
}

template<typename T>
asset_item_ref<T> create_asset(asset_cache *cache, const char *new_asset_name)
{
    asrt(cache);
    auto pool = get_asset_pool<T>(cache);
    return pool ? create_asset(pool, new_asset_name) : asset_item_ref<T>{};
}

template<typename T>
asset_item_ref<T> create_asset(asset_cache *cache, const T &copy, const char *new_asset_name)
{
    asrt(cache);
    auto pool = get_asset_pool<T>(cache);
    return pool ? create_asset(pool, copy, new_asset_name) : asset_item_ref<T>{};
}

template<typename T>
T *get_asset(asset_pool<T> *pool, asset_handle<T> hndl)
{
    asrt(pool);
    return get_slot_item(&pool->assets, hndl);
}

template<typename T>
const T *get_asset(const asset_pool<T> &pool, asset_handle<T> hndl)
{
    return get_slot_item(pool.assets, hndl);
}

template<typename T>
T *get_asset(asset_cache *cache, asset_handle<T> hndl)
{
    asrt(cache);
    auto pool = get_asset_pool<T>(cache);
    return pool ? get_asset(pool, hndl) : nullptr;
}

template<typename T>
const T *get_asset(const asset_cache &cache, asset_handle<T> hndl)
{
    auto pool = get_asset_pool<T>(cache);
    return pool ? get_asset(*pool, hndl) : nullptr;
}

template<typename T>
asset_item_ref<T> find_asset(asset_pool<T> *pool, rid id)
{
    asrt(pool);
    asset_item_ref<T> ret{};
    auto item = hmap_find(&pool->amap, id);
    if (item) {
        ret.hndl = item->val;
        ret.item = get_asset(pool, ret.hndl);
    }
    return ret;
}

template<typename T>
asset_item_ref<T> find_asset(asset_pool<T> *pool, const char *name)
{
    asrt(pool);
    for (auto iter = hmap_begin(&pool->amap); iter; iter = hmap_next(&pool->amap, iter)) {
        auto item = get_asset(pool, iter->val);
        if (strcmp(name, str_cstr(item->name)) == 0) {
            asset_item_ref<T> ret{};
            ret.hndl = iter->val;
            ret.item = item;
            return ret;
        }
    }
    return {};
}

template<typename T>
asset_item_const_ref<T> find_asset(const asset_pool<T> &pool, rid id)
{
    asset_item_const_ref<T> ret{};
    auto item = hmap_find(&pool.amap, id);
    if (item) {
        ret.hndl = item->val;
        ret.item = get_asset(pool, ret.hndl);
    }
    return ret;
}

template<typename T>
asset_item_const_ref<T> find_asset(const asset_pool<T> &pool, const char *name)
{
    for (auto iter = hmap_begin(&pool.amap); iter; iter = hmap_next(&pool.amap, iter)) {
        auto item = get_asset(pool, iter->val);
        if (strcmp(name, str_cstr(item->name)) == 0) {
            asset_item_const_ref<T> ret{};
            ret.hndl = iter->val;
            ret.item = item;
            return ret;
        }
    }
    return {};
}

template<typename T>
asset_item_ref<T> find_asset(asset_cache *cache, rid id)
{
    asrt(cache);
    auto pool = get_asset_pool<T>(cache);
    return pool ? find_asset(pool, id) : asset_item_ref<T>{};
}

template<typename T>
asset_item_ref<T> find_asset(asset_cache *cache, const char *name)
{
    asrt(cache);
    auto pool = get_asset_pool<T>(cache);
    return pool ? find_asset(pool, name) : asset_item_ref<T>{};
}

template<typename T>
asset_item_const_ref<T> find_asset(const asset_cache &cache, rid id)
{
    auto pool = get_asset_pool<T>(cache);
    return pool ? find_asset(*pool, id) : asset_item_const_ref<T>{};
}

template<typename T>
asset_item_const_ref<T> find_asset(const asset_cache &cache, const char *name)
{
    auto pool = get_asset_pool<T>(cache);
    return pool ? find_asset(*pool, name) : asset_item_const_ref<T>{};
}

template<typename T>
bool destroy_asset(asset_pool<T> *pool, asset_handle<T> hndl)
{
    asrt(pool);
    auto sl = get_asset(pool, hndl);
    if (!sl) {
        return false;
    }

    str_terminate(&sl->name);
    terminate_asset(sl);

    asrt(hmap_remove(&pool->amap, sl->id));
    asrt(release_slot(&pool->assets, hndl));
    bitset_clear_bit(hndl.sid.si, pool->dirty.data);
    bitset_clear_bit(hndl.sid.si, pool->render_dirty.data);
    return true;
}

template<typename T>
bool destroy_asset(asset_cache *cache, asset_handle<T> hndl)
{
    asrt(cache);
    auto pool = get_asset_pool<T>(cache);
    return pool ? destroy_asset(pool, hndl) : false;
}

template<typename AssetType>
bool mark_asset_dirty(asset_pool<AssetType> *pool, const slot_handle<AssetType> &hndl)
{
    return bitset_set_bit(hndl.sid.si, pool->dirty.data);
}

// Initialize cache of type T with memory and item budget. If either go over we assert.
// The item budget determines approximately how much of the memory budget we use on the asset meta itself,
// the asset handles, and the id to handle map. The remainder is set aside for asset dynamic allocations (such
// as texture allocating pixels or geom allocating verts). When adding pool to a cache, this is automatically called
// passing in the cache's arena as upstream so the cache arena must be large enough to handle all pools
template<typename T>
void init_asset_pool(asset_pool<T> *pool, sizet memory_budget, u32 item_budget, const mem_arena_set &upstream)
{
    asrt(pool);
    init_free_list_arena(&pool->fl, memory_budget, upstream.free_list, T::type_str);
    pool->frame_linear = upstream.frame_linear;
    pool->stack = upstream.stack;
    init_slot_pool(&pool->assets, item_budget, &pool->fl);
    hmap_init(&pool->amap, &pool->fl, HMAP_DEFAULT_BUCKET_COUNT);
    u32 entry_cnt = bitset_entry_count(item_budget);
    arr_init(&pool->dirty, &pool->fl, entry_cnt);
    arr_resize(&pool->dirty, entry_cnt);
    arr_init(&pool->render_dirty, &pool->fl, entry_cnt);
    arr_resize(&pool->render_dirty, entry_cnt);
}

template<typename T>
void terminate_asset_pool(asset_pool<T> *pool)
{
    asrt(pool);
    for (auto item = asset_pool_begin(pool); is_valid(item); item = asset_pool_next(pool, item)) {
        destroy_asset(pool, item.hndl);
    }
    arr_terminate(&pool->render_dirty);
    arr_terminate(&pool->dirty);
    asrt(hmap_empty(&pool->amap));
    hmap_terminate(&pool->amap);
    // This will invalidate any handles we have for this cache
    terminate_slot_pool(&pool->assets);
    asrt(pool->fl.used == 0 && "Terminating cache with resource memory in use (leak)");
    terminate_arena(&pool->fl);
}

template<typename T>
asset_pool<T> *create_asset_pool(asset_cache *cache, sizet memory_budget, u32 item_budget)
{
    asrt(cache);
    if ((T::type_id + 1) > cache->pools.size) {
        arr_resize(&cache->pools, T::type_id + 1);
    }
    // It's a bug if we add a pool that is already there.. don't want to allow that
    asrt(!cache->pools[T::type_id]);

    // Clear the pool mem when allocating
    auto pool = mem_calloc<asset_pool<T>>(1, &cache->arena);
    init_asset_pool(
        pool, memory_budget, item_budget, {.free_list = &cache->arena, .frame_linear = cache->frame_linear, .stack = cache->stack});
    cache->pools[T::type_id] = pool;

    return (asset_pool<T> *)cache->pools[T::type_id];
}

template<typename T>
void process_asset_updates(asset_pool<T> *apool) {
    for (u32 di = 0; di < apool->dirty.size; ++di) {
        u64 word = apool->dirty[di];
        while (word) {
            u32 bit = ctz(word);
            u64 flag = make_flag(bit);
            // Mark render update
            set_flags(apool->render_dirty[di], flag);
            unset_flags(word, flag);
        }
        apool->dirty[di] = word;
    }
}

} // namespace nslib
