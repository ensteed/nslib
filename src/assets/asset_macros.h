#pragma once

#define ASSET(type, ext)                                                                                                                   \
    static constexpr const char *type_str = #type;                                                                                         \
    static constexpr const u32 type_id = ASSET_TYPE_##type;                                                                                \
    static constexpr const char *file_ext = "." #ext;                                                                                      \
    rid id;                                                                                                                                \
    string name;                                                                                                                           \
    u64 flags;                                                                                                                             \
    void *user;                                                                                                                            \
    mem_arena *fl;                                                                                                                         \
    mem_arena *frame_lin;                                                                                                                  \
    mem_arena *stack;

#define PUP_ASSET                                                                                                                          \
    pup_member(id);                                                                                                                        \
    pup_member(name);                                                                                                                      \
    pup_member(flags)

#define DEFINE_ASSET_POOL_TYPE(asset_type, ext_t)                                                                                           \
    using asset_type##_pool = asset_pool<asset_type, ext_t>;                                                                                \
    using asset_type##_handle = asset_handle<asset_type>;                                                                                   \
    using asset_type##_item_ref = asset_item_ref<asset_type>;                                                                               \
    using asset_type##_item_const_ref = asset_item_const_ref<asset_type>;                                                                   \
    inline asset_type##_pool *create_##asset_type##_pool(asset_cache *cache, sizet memory_budget, u32 item_budget)                          \
    {                                                                                                                                       \
        return create_asset_pool<asset_type, ext_t>(cache, memory_budget, item_budget);                                                     \
    }                                                                                                                                       \
    inline asset_type##_pool *get_##asset_type##_pool(asset_cache *cache)                                                                   \
    {                                                                                                                                       \
        return get_asset_pool<asset_type, ext_t>(cache);                                                                                    \
    }                                                                                                                                       \
    inline const asset_type##_pool *get_##asset_type##_pool(const asset_cache &cache)                                                       \
    {                                                                                                                                       \
        return get_asset_pool<asset_type, ext_t>(cache);                                                                                    \
    }                                                                                                                                       \
    inline bool destroy_##asset_type##_pool(asset_cache *cache)                                                                             \
    {                                                                                                                                       \
        return destroy_asset_pool<asset_type, ext_t>(cache);                                                                                \
    }                                                                                                                                       \
    inline asset_type##_item_ref create_##asset_type(asset_type##_pool *pool, const char *name = nullptr, const asset_type *copy = nullptr) \
    {                                                                                                                                       \
        return create_asset(pool, name, copy);                                                                                              \
    }                                                                                                                                       \
    inline asset_type##_item_ref create_##asset_type(asset_cache *cache, const char *name = nullptr, const asset_type *copy = nullptr)      \
    {                                                                                                                                       \
        return create_asset<asset_type, ext_t>(cache, name, copy);                                                                          \
    }                                                                                                                                       \
    inline asset_type *get_##asset_type(asset_type##_pool *pool, asset_type##_handle hndl)                                                  \
    {                                                                                                                                       \
        return get_asset(pool, hndl);                                                                                                       \
    }                                                                                                                                       \
    inline const asset_type *get_##asset_type(const asset_type##_pool &pool, asset_type##_handle hndl)                                      \
    {                                                                                                                                       \
        return get_asset(pool, hndl);                                                                                                       \
    }                                                                                                                                       \
    inline asset_type *get_##asset_type(asset_cache *cache, asset_type##_handle hndl)                                                       \
    {                                                                                                                                       \
        return get_asset<asset_type, ext_t>(cache, hndl);                                                                                   \
    }                                                                                                                                       \
    inline const asset_type *get_##asset_type(const asset_cache &cache, asset_type##_handle hndl)                                           \
    {                                                                                                                                       \
        return get_asset<asset_type, ext_t>(cache, hndl);                                                                                   \
    }                                                                                                                                       \
    inline asset_type##_item_ref find_##asset_type(asset_type##_pool *pool, rid id)                                                         \
    {                                                                                                                                       \
        return find_asset(pool, id);                                                                                                        \
    }                                                                                                                                       \
    inline asset_type##_item_ref find_##asset_type(asset_type##_pool *pool, const char *name)                                               \
    {                                                                                                                                       \
        return find_asset(pool, name);                                                                                                      \
    }                                                                                                                                       \
    inline asset_type##_item_const_ref find_##asset_type(const asset_type##_pool &pool, rid id)                                             \
    {                                                                                                                                       \
        return find_asset(pool, id);                                                                                                        \
    }                                                                                                                                       \
    inline asset_type##_item_const_ref find_##asset_type(const asset_type##_pool &pool, const char *name)                                   \
    {                                                                                                                                       \
        return find_asset(pool, name);                                                                                                      \
    }                                                                                                                                       \
    inline asset_type##_item_ref find_##asset_type(asset_cache *cache, rid id)                                                              \
    {                                                                                                                                       \
        return find_asset<asset_type, ext_t>(cache, id);                                                                                    \
    }                                                                                                                                       \
    inline asset_type##_item_ref find_##asset_type(asset_cache *cache, const char *name)                                                    \
    {                                                                                                                                       \
        return find_asset<asset_type, ext_t>(cache, name);                                                                                  \
    }                                                                                                                                       \
    inline asset_type##_item_const_ref find_##asset_type(const asset_cache &cache, rid id)                                                  \
    {                                                                                                                                       \
        return find_asset<asset_type, ext_t>(cache, id);                                                                                    \
    }                                                                                                                                       \
    inline asset_type##_item_const_ref find_##asset_type(const asset_cache &cache, const char *name)                                        \
    {                                                                                                                                       \
        return find_asset<asset_type, ext_t>(cache, name);                                                                                  \
    }                                                                                                                                       \
    inline bool destroy_##asset_type(asset_type##_pool *pool, asset_type##_handle hndl)                                                     \
    {                                                                                                                                       \
        return destroy_asset(pool, hndl);                                                                                                   \
    }                                                                                                                                       \
    inline bool destroy_##asset_type(asset_cache *cache, asset_type##_handle hndl)                                                          \
    {                                                                                                                                       \
        return destroy_asset<asset_type, ext_t>(cache, hndl);                                                                               \
    }

#define ASSET_DEFAULT_COPY(asset_type)                                                                                                     \
    inline void copy_asset(asset_type *dst, const asset_type *src)                                                                         \
    {                                                                                                                                      \
        *dst = *src;                                                                                                                       \
    }

#define ASSET_POOL_EMPTY_HOOKS(asset_type, ext_t)                                                                                          \
    inline void asset_created(asset_type##_pool *, ext_t *, const slot_handle<asset_type> &)                                               \
    {}                                                                                                                                     \
    inline void asset_destroyed(asset_type##_pool *, ext_t *, const slot_handle<asset_type> &)                                             \
    {}
