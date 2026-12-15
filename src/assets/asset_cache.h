#pragma once
#include "asset_defs.h"
#include "../containers/slot_pool.h"
#include "../containers/hmap.h"

namespace nslib
{
u32 ctz(u64);

template<typename T, typename Ext>
struct asset_pool
{
    using asset_t = T;
    using ext_t = Ext;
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
    // Per asset type extension data - see the asset ext hooks below
    Ext ext;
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

void process_default_asset_updates(asset_cache *cache);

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

// Called at the end of init_asset_pool - the pool arenas and containers are ready to use
template<typename PoolType>
void init_asset_ext(PoolType *pool, typename PoolType::ext_t *ext) = delete;
// Called in terminate_asset_pool after all assets are destroyed and before the pool containers are terminated
template<typename PoolType>
void terminate_asset_ext(PoolType *pool, typename PoolType::ext_t *ext) = delete;
// Called after the asset is created/added
template<typename PoolType>
void asset_created(PoolType *pool, typename PoolType::ext_t *ext, const slot_handle<typename PoolType::asset_t> &hndl) = delete;
// Called before the asset is actually destroyed/removed
template<typename PoolType>
void asset_destroyed(PoolType *pool, typename PoolType::ext_t *ext, const slot_handle<typename PoolType::asset_t> &hndl) = delete;
template<typename AssetType>
void init_asset(AssetType *) = delete;
template<typename AssetType>
void terminate_asset(AssetType *) = delete;
template<typename T>
void copy_asset(T *, const T *) = delete;

// NULL EXT TYPE
template<typename PoolType>
void init_asset_ext(PoolType *, null_type *)
{}
template<typename PoolType>
void terminate_asset_ext(PoolType *, null_type *)
{}
template<typename PoolType>
void asset_created(PoolType *, null_type *, const slot_handle<typename PoolType::asset_t> &)
{}
template<typename PoolType>
void asset_destroyed(PoolType *, null_type *, const slot_handle<typename PoolType::asset_t> &)
{}

template<typename T, typename Ext>
const asset_pool<T, Ext> *get_asset_pool(const asset_cache &cache)
{
    if (T::type_id < cache.pools.size) {
        return (asset_pool<T, Ext> *)cache.pools[T::type_id];
    }
    return nullptr;
}

template<typename T, typename Ext>
asset_pool<T, Ext> *get_asset_pool(asset_cache *cache)
{
    if (T::type_id < cache->pools.size) {
        return (asset_pool<T, Ext> *)cache->pools[T::type_id];
    }
    return nullptr;
}

template<typename T, typename Ext>
asset_pool<T, Ext>::iterator asset_pool_begin(asset_pool<T, Ext> *pool)
{
    return slot_pool_begin(&pool->assets);
}

template<typename T, typename Ext>
asset_pool<T, Ext>::const_iterator asset_pool_begin(const asset_pool<T, Ext> *pool)
{
    return slot_pool_begin(&pool->assets);
}

template<typename T, typename Ext>
asset_pool<T, Ext>::iterator asset_pool_rbegin(asset_pool<T, Ext> *pool)
{
    return slot_pool_rbegin(&pool->assets);
}

template<typename T, typename Ext>
asset_pool<T, Ext>::const_iterator asset_pool_rbegin(const asset_pool<T, Ext> *pool)
{
    return slot_pool_rbegin(&pool->assets);
}

template<typename T, typename Ext>
asset_pool<T, Ext>::iterator asset_pool_next(asset_pool<T, Ext> *pool, typename asset_pool<T, Ext>::iterator iter)
{
    return slot_pool_next(&pool->assets, iter);
}

template<typename T, typename Ext>
asset_pool<T, Ext>::const_iterator asset_pool_next(const asset_pool<T, Ext> *pool, typename asset_pool<T, Ext>::const_iterator iter)
{
    return slot_pool_next(&pool->assets, iter);
}

template<typename T, typename Ext>
asset_pool<T, Ext>::iterator asset_pool_prev(asset_pool<T, Ext> *pool, typename asset_pool<T, Ext>::iterator iter)
{
    return slot_pool_prev(&pool->assets, iter);
}

template<typename T, typename Ext>
asset_pool<T, Ext>::const_iterator asset_pool_prev(const asset_pool<T, Ext> *pool, typename asset_pool<T, Ext>::const_iterator iter)
{
    return slot_pool_prev(&pool->assets, iter);
}

template<typename T, typename Ext>
bool destroy_asset_pool(asset_cache *cache, asset_pool<T, Ext> *pool)
{
    asrt(pool);
    asrt(pool == cache->pools[T::type_id]);
    terminate_asset_pool(pool);
    mem_free(pool, cache->pools.arena);
    cache->pools[T::type_id] = {};
    return true;
}

template<typename T, typename Ext>
bool destroy_asset_pool(asset_cache *cache)
{
    asrt(cache);
    auto pool = get_asset_pool<T, Ext>(cache);
    return destroy_asset_pool(cache, pool);
}

template<typename T, typename Ext>
asset_item_ref<T> create_asset(asset_pool<T, Ext> *pool, const char *name = nullptr, const T *copy = nullptr)
{
    asrt(pool);
    auto aref = acquire_slot(&pool->assets);
    if (!is_valid(aref)) {
        return {};
    }

    rid id = generate_rid();
    auto item = hmap_insert(&pool->amap, id, aref.hndl);
    if (!item) {
        release_slot(&pool->assets, aref.hndl);
        wlog("Generated id %lu had collision", id.id);
        return {};
    }
    aref.item->fl = &pool->fl;
    aref.item->frame_lin = pool->frame_linear;
    aref.item->stack = pool->stack;

    str_init(&aref.item->name, aref.item->fl);
    init_asset(aref.item);

    // Assign after init - the owned containers already have the pool arena, so they deep copy the source in to it
    // rather than being wiped by init_asset
    if (copy) copy_asset(aref.item, copy);
    aref.item->fl = &pool->fl;
    aref.item->frame_lin = pool->frame_linear;
    aref.item->stack = pool->stack;
    aref.item->id = id;
    if (name) {
        str_copy(&aref.item->name, name);
    }
    mark_asset_dirty(pool, aref.hndl);
    asset_created(pool, &pool->ext, aref.hndl);
    return aref;
}

template<typename T, typename Ext>
asset_item_ref<T> create_asset(asset_cache *cache, const char *new_asset_name, const T *copy = nullptr)
{
    asrt(cache);
    auto pool = get_asset_pool<T, Ext>(cache);
    return pool ? create_asset(pool, new_asset_name, copy) : asset_item_ref<T>{};
}

template<typename T, typename Ext>
T *get_asset(asset_pool<T, Ext> *pool, asset_handle<T> hndl)
{
    asrt(pool);
    return get_slot_item(&pool->assets, hndl);
}

template<typename T, typename Ext>
const T *get_asset(const asset_pool<T, Ext> &pool, asset_handle<T> hndl)
{
    return get_slot_item(pool.assets, hndl);
}

template<typename T, typename Ext>
T *get_asset(asset_cache *cache, asset_handle<T> hndl)
{
    asrt(cache);
    auto pool = get_asset_pool<T, Ext>(cache);
    return pool ? get_asset(pool, hndl) : nullptr;
}

template<typename T, typename Ext>
const T *get_asset(const asset_cache &cache, asset_handle<T> hndl)
{
    auto pool = get_asset_pool<T, Ext>(cache);
    return pool ? get_asset(*pool, hndl) : nullptr;
}

template<typename T, typename Ext>
asset_item_ref<T> find_asset(asset_pool<T, Ext> *pool, rid id)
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

template<typename T, typename Ext>
asset_item_ref<T> find_asset(asset_pool<T, Ext> *pool, const char *name)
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

template<typename T, typename Ext>
asset_item_const_ref<T> find_asset(const asset_pool<T, Ext> &pool, rid id)
{
    asset_item_const_ref<T> ret{};
    auto item = hmap_find(&pool.amap, id);
    if (item) {
        ret.hndl = item->val;
        ret.item = get_asset(pool, ret.hndl);
    }
    return ret;
}

template<typename T, typename Ext>
asset_item_const_ref<T> find_asset(const asset_pool<T, Ext> &pool, const char *name)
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

template<typename T, typename Ext>
asset_item_ref<T> find_asset(asset_cache *cache, rid id)
{
    asrt(cache);
    auto pool = get_asset_pool<T, Ext>(cache);
    return pool ? find_asset(pool, id) : asset_item_ref<T>{};
}

template<typename T, typename Ext>
asset_item_ref<T> find_asset(asset_cache *cache, const char *name)
{
    asrt(cache);
    auto pool = get_asset_pool<T, Ext>(cache);
    return pool ? find_asset(pool, name) : asset_item_ref<T>{};
}

template<typename T, typename Ext>
asset_item_const_ref<T> find_asset(const asset_cache &cache, rid id)
{
    auto pool = get_asset_pool<T, Ext>(cache);
    return pool ? find_asset(*pool, id) : asset_item_const_ref<T>{};
}

template<typename T, typename Ext>
asset_item_const_ref<T> find_asset(const asset_cache &cache, const char *name)
{
    auto pool = get_asset_pool<T, Ext>(cache);
    return pool ? find_asset(*pool, name) : asset_item_const_ref<T>{};
}

template<typename T, typename Ext>
bool destroy_asset(asset_pool<T, Ext> *pool, asset_handle<T> hndl)
{
    asrt(pool);
    auto sl = get_asset(pool, hndl);
    if (!sl) {
        return false;
    }
    asset_destroyed(pool, &pool->ext, hndl);
    terminate_asset(sl);
    str_terminate(&sl->name);
    asrt(hmap_remove(&pool->amap, sl->id));
    asrt(release_slot(&pool->assets, hndl));
    bitset_clear_bit(hndl.sid.si, pool->dirty.data);
    bitset_clear_bit(hndl.sid.si, pool->render_dirty.data);
    return true;
}

template<typename T, typename Ext>
bool destroy_asset(asset_cache *cache, asset_handle<T> hndl)
{
    asrt(cache);
    auto pool = get_asset_pool<T, Ext>(cache);
    return pool ? destroy_asset(pool, hndl) : false;
}

template<typename T, typename Ext>
bool mark_asset_dirty(asset_pool<T, Ext> *pool, const slot_handle<T> &hndl)
{
    return bitset_set_bit(hndl.sid.si, pool->dirty.data);
}

// Initialize cache of type T with memory and item budget. If either go over we assert.
// The item budget determines approximately how much of the memory budget we use on the asset meta itself,
// the asset handles, and the id to handle map. The remainder is set aside for asset dynamic allocations (such
// as texture allocating pixels or geom allocating verts). When adding pool to a cache, this is automatically called
// passing in the cache's arena as upstream so the cache arena must be large enough to handle all pools
template<typename T, typename Ext>
void init_asset_pool(asset_pool<T, Ext> *pool, sizet memory_budget, u32 item_budget, const mem_arena_set &upstream)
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
    init_asset_ext(pool, &pool->ext);
}

template<typename T, typename Ext>
void terminate_asset_pool(asset_pool<T, Ext> *pool)
{
    asrt(pool);
    for (auto item = asset_pool_begin(pool); is_valid(item); item = asset_pool_next(pool, item)) {
        destroy_asset(pool, item.hndl);
    }
    terminate_asset_ext(pool, &pool->ext);
    arr_terminate(&pool->render_dirty);
    arr_terminate(&pool->dirty);
    asrt(hmap_empty(&pool->amap));
    hmap_terminate(&pool->amap);
    // This will invalidate any handles we have for this cache
    terminate_slot_pool(&pool->assets);
    asrt(pool->fl.used == 0 && "Terminating cache with resource memory in use (leak)");
    terminate_arena(&pool->fl);
}

template<typename T, typename Ext>
asset_pool<T, Ext> *create_asset_pool(asset_cache *cache, sizet memory_budget, u32 item_budget)
{
    asrt(cache);
    if ((T::type_id + 1) > cache->pools.size) {
        arr_resize(&cache->pools, T::type_id + 1);
    }
    // It's a bug if we add a pool that is already there.. don't want to allow that
    asrt(!cache->pools[T::type_id]);

    // Clear the pool mem when allocating
    auto pool = mem_calloc<asset_pool<T, Ext>>(1, &cache->arena);
    init_asset_pool(
        pool, memory_budget, item_budget, {.free_list = &cache->arena, .frame_linear = cache->frame_linear, .stack = cache->stack});
    cache->pools[T::type_id] = pool;

    return (asset_pool<T, Ext> *)cache->pools[T::type_id];
}

template<typename T, typename Ext>
void process_asset_updates(asset_pool<T, Ext> *apool)
{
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
template<typename T, typename Ext>
void process_asset_updates(asset_cache *cache)
{
    auto p = get_asset_pool<T, Ext>(cache);
    process_asset_updates(p);
}

} // namespace nslib
