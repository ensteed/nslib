#include "sim_region.h"

namespace nslib
{
sizet add_entities(sim_region *reg, sizet count)
{
    idx_t ind = reg->ents.size;
    arr_resize(&reg->ents, ind + count);
    for (idx_t i = 0; i < count; ++i) {
        reg->ents[ind + i].id = ++reg->last_id;
        reg->ents[ind + i].cdb = &reg->cdb;
        auto iter = hmap_insert(&reg->entmap, reg->ents[ind + i].id, ind + i);
        asrt(iter);
    }
    return ind;
}

entity *add_entity(sim_region *reg, const entity &copy)
{
    idx_t ind = reg->ents.size;
    arr_emplace_back(&reg->ents, copy);
    reg->ents[ind].id = ++reg->last_id;
    reg->ents[ind].cdb = &reg->cdb;
    auto iter = hmap_insert(&reg->entmap, reg->ents[ind].id, ind);
    asrt(iter);
    return &reg->ents[ind];
}

entity *add_entity(sim_region *reg, const char *name)
{
    idx_t ind = reg->ents.size;
    // Name lives in the same arena as the array that owns the entity
    arr_emplace_back(&reg->ents, entity{++reg->last_id, string(reg->ents.arena, name), &reg->cdb});
    auto iter = hmap_insert(&reg->entmap, reg->ents[ind].id, ind);
    asrt(iter);
    return &reg->ents[ind];
}

entity *get_entity(sim_region *reg, ent_id entity)
{
    auto fiter = hmap_find(&reg->entmap, entity);
    if (fiter) {
        return &reg->ents[fiter->val];
    }
    return nullptr;
}

const entity *get_entity(const sim_region &reg, ent_id entity)
{
    auto fiter = hmap_find(&reg.entmap, entity);
    if (fiter) {
        return &reg.ents[fiter->val];
    }
    return nullptr;
}

bool remove_entity(sim_region *reg, ent_id entity)
{
    idx_t ent_ind{};
    auto rem = hmap_remove(&reg->entmap, entity, &ent_ind);
    if (!rem) {
        return rem;
    }
    asrt(ent_ind != INVALID_IDX);
    asrt(ent_ind < reg->ents.size);
    // Remove all components for this entity
    for (u32 cti = 0; cti < reg->cdb.comp_tables.size; ++cti) {
        reg->cdb.comp_tables[cti].rem_func(&reg->cdb, entity);
    }
    // Remove the entity
    if (arr_swap_remove(&reg->ents, ent_ind)) {
        if (ent_ind < reg->ents.size) {
            // Update the entry for this entity that has been swapped to have the correct index in to the entity array
            hmap_set(&reg->entmap, reg->ents[ent_ind].id, ent_ind);
        }
        return true;
    }
    return false;
}

bool remove_entity(sim_region *reg, entity *ent)
{
    return remove_entity(reg, ent->id);
}

void init_sim_region(sim_region *reg, mem_arena *arena)
{
    arr_init(&reg->ents, arena);
    init_comp_db(&reg->cdb, arena);
    hmap_init(&reg->entmap, arena);
}

void terminate_sim_region(sim_region *reg)
{
    hmap_terminate(&reg->entmap);
    terminate_comp_db(&reg->cdb);
    arr_terminate(&reg->ents);
}

} // namespace nslib
