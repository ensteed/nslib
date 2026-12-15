#pragma once
#define COMP(type)                                                                                                                         \
    static constexpr const char *type_str = #type;                                                                                         \
    static constexpr const u32 type_id = COMP_TYPE_##type;                                                                                 \
    ent_id entity;                                                                                                                         \
    u64 flags;                                                                                                                             \
    u32 step_updated;                                                                                                                      \
    void *user;

#define PUP_COMP_COMMON                                                                                                                    \
    pup_member(entity);                                                                                                                    \
    pup_member(flags)

#define COMP_TBL(comp_name, system_t, system_cfg_t)                                                                                        \
    using comp_name##_tbl = comp_table<comp_name, system_t>;                                                                               \
    inline comp_name##_tbl *add_##comp_name##_tbl(comp_db *cdb, sizet initial_capacity = 64, const system_cfg_t &sys_cfg = {})             \
    {                                                                                                                                      \
        return add_comp_tbl<comp_name, system_t>(cdb, initial_capacity, sys_cfg);                                                          \
    }                                                                                                                                      \
    inline comp_name##_tbl *get_##comp_name##_tbl(comp_db *cdb)                                                                            \
    {                                                                                                                                      \
        return get_comp_tbl<comp_name, system_t>(cdb);                                                                                     \
    }                                                                                                                                      \
    inline const comp_name##_tbl *get_##comp_name##_tbl(const comp_db &cdb)                                                                \
    {                                                                                                                                      \
        return get_comp_tbl<comp_name, system_t>(cdb);                                                                                     \
    }                                                                                                                                      \
    inline bool remove_##comp_name##_tbl(comp_db *cdb)                                                                                     \
    {                                                                                                                                      \
        return remove_comp_tbl<comp_name, system_t>(cdb);                                                                                  \
    }                                                                                                                                      \
    inline idx_t add_##comp_name(comp_name##_tbl *ctbl, ent_id entity, const comp_name *copy = nullptr)                                    \
    {                                                                                                                                      \
        return add_comp<comp_name, system_t>(ctbl, entity, copy);                                                                          \
    }                                                                                                                                      \
    inline idx_t add_##comp_name(comp_db *cdb, ent_id entity, const comp_name *copy = nullptr)                                             \
    {                                                                                                                                      \
        return add_comp<comp_name, system_t>(cdb, entity, copy);                                                                           \
    }                                                                                                                                      \
    inline idx_t add_##comp_name(entity *ent, const comp_name *copy = nullptr)                                                             \
    {                                                                                                                                      \
        return add_comp<comp_name, system_t>(ent, copy);                                                                                   \
    }                                                                                                                                      \
    inline idx_t find_##comp_name(const comp_name##_tbl &ctbl, ent_id entity)                                                              \
    {                                                                                                                                      \
        return find_comp<comp_name, system_t>(ctbl, entity);                                                                               \
    }                                                                                                                                      \
    inline idx_t find_##comp_name(const comp_db &cdb, ent_id entity)                                                                       \
    {                                                                                                                                      \
        return find_comp<comp_name, system_t>(cdb, entity);                                                                                \
    }                                                                                                                                      \
    inline idx_t find_##comp_name(const entity &ent)                                                                                       \
    {                                                                                                                                      \
        return find_comp<comp_name, system_t>(ent);                                                                                        \
    }                                                                                                                                      \
    inline comp_name *get_##comp_name(comp_name##_tbl *ctbl, idx_t comp_idx)                                                               \
    {                                                                                                                                      \
        return get_comp(ctbl, comp_idx);                                                                                                   \
    }                                                                                                                                      \
    inline const comp_name *get_##comp_name(const comp_name##_tbl &ctbl, idx_t comp_idx)                                                   \
    {                                                                                                                                      \
        return get_comp(ctbl, comp_idx);                                                                                                   \
    }                                                                                                                                      \
    inline idx_t get_##comp_name##_ind(const comp_name##_tbl *ctbl, const comp_name &comp)                                                 \
    {                                                                                                                                      \
        return get_comp_ind<comp_name, system_t>(ctbl, comp);                                                                              \
    }                                                                                                                                      \
    inline idx_t get_##comp_name##_ind(const comp_db &cdb, const comp_name &comp)                                                          \
    {                                                                                                                                      \
        return get_comp_ind<comp_name, system_t>(cdb, comp);                                                                               \
    }                                                                                                                                      \
    inline bool remove_##comp_name(comp_name##_tbl *ctbl, ent_id entity)                                                                   \
    {                                                                                                                                      \
        return remove_comp<comp_name, system_t>(ctbl, entity);                                                                             \
    }                                                                                                                                      \
    inline bool remove_##comp_name(comp_db *cdb, ent_id entity)                                                                            \
    {                                                                                                                                      \
        return remove_comp<comp_name, system_t>(cdb, entity);                                                                              \
    }                                                                                                                                      \
    inline bool remove_##comp_name(entity *ent)                                                                                            \
    {                                                                                                                                      \
        return remove_comp<comp_name, system_t>(ent);                                                                                      \
    }

#define COMP_TBL_EMPTY_HOOKS(comp_name, system_t)                                                                                          \
    inline void comp_added(comp_name##_tbl *, system_t *, idx_t)                                                                           \
    {}                                                                                                                                     \
    inline void comp_removed(comp_name##_tbl *, system_t *, idx_t)                                                                         \
    {}

#define COMP_DEFAULT_COPY(comp_type)                                                                                                       \
    inline void copy_comp(comp_type *dst, const comp_type *src)                                                                            \
    {                                                                                                                                      \
        *dst = *src;                                                                                                                       \
    }

#define COMP_EMPTY_INIT_TERM(comp_type)                                                                                                    \
    inline void init_comp(comp_type *, mem_arena *)                                                                                        \
    {}                                                                                                                                     \
    inline void terminate_comp(comp_type *)                                                                                                \
    {}
