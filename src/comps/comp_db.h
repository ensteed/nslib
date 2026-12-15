#pragma once
#include "../containers/hmap.h"
#include "comp_defs.h"

namespace nslib
{

struct comp_sim_tracking
{
    array<u64> dirty;
    const u32 *cur_step;
};

template<typename T, typename SysData>
struct comp_table
{
    using CompType = T;
    using SysType = SysData;

    SysData sys;
    array<T> entries;
    hmap<ent_id, sizet> entc_hm;
    comp_sim_tracking st;
};

struct comp_table_cfg
{
    const u32 *cur_step;
    mem_arena *arena;
    sizet start_capacity;
};

struct comp_db;
using remove_func = bool(comp_db *cdb, ent_id entity);

struct comp_table_entry
{
    void *tbl;
    remove_func *rem_func;
};

struct comp_db
{
    array<comp_table_entry> comp_tables;
    u32 cur_step{1};
};

inline void init_comp_db(comp_db *cdb, mem_arena *arena)
{
    arr_init(&cdb->comp_tables, arena);
}

inline void terminate_comp_db(comp_db *cdb)
{
    arr_terminate(&cdb->comp_tables);
}

// Required functions for custom comp/system types
template<typename TableType, typename SysConfig>
void init_comp_system(const TableType *tbl, typename TableType::SysType *sys, const SysConfig &sys_cfg) = delete;
template<typename TableType>
void terminate_comp_system(const TableType *tbl, typename TableType::SysType *sys) = delete;
template<typename TableType>
void comp_added(TableType *tbl, typename TableType::SysType *sys, idx_t comp_i) = delete;
template<typename TableType>
void comp_removed(TableType *tbl, typename TableType::SysType *sys, idx_t comp_i) = delete;
template<typename T>
void init_comp(T *, mem_arena *) = delete;
template<typename T>
void terminate_comp(T *) = delete;
template<typename T>
void copy_comp(T *, const T *) = delete;

// NULL SYSTEM TYPE
template<typename TableType>
void init_comp_system(const TableType *, null_type *, const null_type &)
{}
template<typename TableType>
void terminate_comp_system(const TableType *, null_type *)
{}

template<typename T, typename SysData, typename SysConfig>
void init_comp_tbl(comp_table<T, SysData> *tbl, const comp_table_cfg &cfg, const SysConfig &sys_cfg)
{
    arr_init(&tbl->entries, cfg.arena, cfg.start_capacity);
    arr_init(&tbl->st.dirty, cfg.arena, bitset_entry_count(cfg.start_capacity));
    hmap_init(&tbl->entc_hm, cfg.arena);
    tbl->st.cur_step = cfg.cur_step;
    init_comp_system(tbl, &tbl->sys, sys_cfg);
}

template<typename T, typename SysData>
void terminate_comp_tbl(comp_table<T, SysData> *tbl)
{
    terminate_comp_system(tbl, &tbl->sys);
    hmap_terminate(&tbl->entc_hm);
    arr_terminate(&tbl->entries);
    arr_terminate(&tbl->st.dirty);
}

template<typename T, typename SysData>
bool remove_comp(comp_db *cdb, ent_id entity);

template<typename T, typename SysData, typename SysConfig>
comp_table<T, SysData> *add_comp_tbl(comp_db *cdb, sizet start_capacity, const SysConfig &sys_cfg)
{
    if ((T::type_id + 1) > cdb->comp_tables.size) {
        arr_resize(&cdb->comp_tables, T::type_id + 1);
    }
    if (!cdb->comp_tables[T::type_id].tbl) {
        auto ctbl = mem_calloc<comp_table<T, SysData>>(1, cdb->comp_tables.arena);
        init_comp_tbl(ctbl, {.cur_step = &cdb->cur_step, .arena = cdb->comp_tables.arena, .start_capacity = start_capacity}, sys_cfg);
        cdb->comp_tables[T::type_id].tbl = ctbl;
        cdb->comp_tables[T::type_id].rem_func = remove_comp<T, SysData>;
    }
    return (comp_table<T, SysData> *)cdb->comp_tables[T::type_id].tbl;
}

template<typename T, typename SysData>
comp_table<T, SysData> *get_comp_tbl(comp_db *cdb)
{
    if (T::type_id < cdb->comp_tables.size) {
        return (comp_table<T, SysData> *)cdb->comp_tables[T::type_id].tbl;
    }
    return nullptr;
}

template<typename T, typename SysData>
const comp_table<T, SysData> *get_comp_tbl(const comp_db &cdb)
{
    if (T::type_id < cdb.comp_tables.size) {
        return (const comp_table<T, SysData> *)cdb.comp_tables[T::type_id].tbl;
    }
    return nullptr;
}

template<typename T, typename SysData>
bool remove_comp_tbl(comp_db *cdb)
{
    auto ctbl = get_comp_tbl<T, SysData>(cdb);
    if (ctbl) {
        terminate_comp_tbl(ctbl);
        mem_free(ctbl, cdb->comp_tables.arena);
        cdb->comp_tables[T::type_id] = {};
        return true;
    }
    return false;
}

template<typename T, typename SysData>
idx_t add_comp(comp_table<T, SysData> *ctbl, ent_id entity, const T *copy = nullptr)
{
    idx_t cid = (idx_t)ctbl->entries.size;
    auto item = hmap_insert(&ctbl->entc_hm, entity, (sizet)cid);
    if (!item) {
        return INVALID_IDX;
    }

    // The push back might reallocate ctbl->entries which would invalidate our copy ptr, so we need to see of copy is in
    // this table and if so, get its index before and restore the pointer after
    idx_t copy_ind = copy ? get_comp_ind(ctbl, *copy) : INVALID_IDX;
    auto comp = arr_push_back(&ctbl->entries, T{});
    if (copy_ind != INVALID_IDX) copy = &ctbl->entries[copy_ind];
    
    // The component's owned containers come out of the same arena as the table that holds it
    init_comp(comp, ctbl->entries.arena);

    // Assign after init - the owned containers already have the table arena, so they deep copy the source in to it
    if (copy) copy_comp(comp, copy);

    comp->entity = entity;
    comp->step_updated = 0;
    
    arr_resize(&ctbl->st.dirty, bitset_entry_count(ctbl->entries.size));
    comp_added(ctbl, &ctbl->sys, cid);
    mark_comp_dirty(ctbl, cid);
    return cid;
}

template<typename T, typename SysData>
idx_t add_comp(comp_db *cdb, ent_id entity, const T *copy = nullptr)
{
    auto ctbl = get_comp_tbl<T, SysData>(cdb);
    return add_comp<T, SysData>(ctbl, entity, copy);
}

template<typename T, typename SysData>
idx_t add_comp(entity *ent, const T *copy = nullptr)
{
    return add_comp<T, SysData>(ent->cdb, ent->id, copy);
}

template<typename T, typename SysData>
idx_t find_comp(const comp_table<T, SysData> &ctbl, ent_id entity)
{
    auto fiter = hmap_find(&ctbl.entc_hm, entity);
    if (!fiter) {
        return INVALID_IDX;
    }
    return (idx_t)fiter->val;
}

template<typename T, typename SysData>
idx_t find_comp(const comp_db &cdb, ent_id entity)
{
    auto ctbl = get_comp_tbl<T, SysData>(cdb);
    return find_comp(*ctbl, entity);
}

template<typename T, typename SysData>
idx_t find_comp(const entity &ent)
{
    return find_comp<T, SysData>(*ent.cdb, ent.id);
}

template<typename T, typename SysData>
T *get_comp(comp_table<T, SysData> *ctbl, idx_t comp_idx)
{
    asrt(comp_idx < ctbl->entries.size);
    return &ctbl->entries[comp_idx];
}

template<typename T, typename SysData>
const T *get_comp(const comp_table<T, SysData> &ctbl, idx_t comp_idx)
{
    asrt(comp_idx < ctbl.entries.size);
    return &ctbl.entries[comp_idx];
}

template<typename T, typename SysData>
idx_t get_comp_ind(const comp_table<T, SysData> *ctbl, const T &comp)
{
    sizet offset = ((&comp) - ctbl->entries.data);
    return offset < ctbl->entries.size ? (idx_t)offset : INVALID_IDX;
}

template<typename T, typename SysData>
idx_t get_comp_ind(const comp_db &cdb, const T &comp)
{
    return get_comp_ind(get_comp_tbl<T, SysData>(cdb), comp);
}

// We remove by entity id because if we remove by comp_ind, we would still have to hmap_remove the entity id which is a
// lookup in that hashmap anyways
template<typename T, typename SysData>
bool remove_comp(comp_table<T, SysData> *ctbl, ent_id entity)
{
    auto fiter = hmap_find(&ctbl->entc_hm, entity);
    if (!fiter) return false;
    comp_removed(ctbl, &ctbl->sys, fiter->val);
    terminate_comp(&ctbl->entries[fiter->val]);
    asrt(arr_swap_remove(&ctbl->entries, fiter->val));

    bitset_copy_clear(fiter->val, ctbl->entries.size, ctbl->st.dirty.data);
    arr_resize(&ctbl->st.dirty, bitset_entry_count(ctbl->entries.size));

    // If we didn't just remove the last item, it means we swapped the last item into comp_i and so we need to
    // update our entity map so that the swapped comp's entity points to its new comp_i.
    if (fiter->val < ctbl->entries.size) {
        hmap_set(&ctbl->entc_hm, ctbl->entries[fiter->val].entity, fiter->val);
    }
    hmap_erase(&ctbl->entc_hm, fiter);
    return true;
}

template<typename T, typename SysData>
bool remove_comp(comp_db *cdb, ent_id entity)
{
    auto ctbl = get_comp_tbl<T, SysData>(cdb);
    return remove_comp(ctbl, entity);
}

template<typename T, typename SysData>
bool remove_comp(entity *ent)
{
    return remove_comp<T, SysData>(ent->cdb, ent->id);
}

template<typename CompTable>
bool mark_comp_dirty(CompTable *tbl, idx_t comp_i)
{
    return bitset_set_bit(comp_i, tbl->st.dirty.data);
}

} // namespace nslib
