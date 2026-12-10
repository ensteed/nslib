#pragma once
#include "comps/comp_db.h"

namespace nslib
{
struct sim_region
{
    array<entity> ents;
    hmap<ent_id, idx_t> entmap;
    comp_db cdb;
    ent_id last_id{};
};


// ENTITY
void init_sim_region(sim_region *reg, mem_arena *arena);
void terminate_sim_region(sim_region *reg);
sizet add_entities(sim_region *reg, sizet count);
entity *add_entity(sim_region *reg, const entity &copy);
entity *add_entity(sim_region *reg, const char *name);
entity *get_entity(sim_region *reg, ent_id entity);
const entity *get_entity(const sim_region &reg, ent_id entity);
bool remove_entity(sim_region *reg, ent_id entity);
bool remove_entity(sim_region *reg, entity *ent);

} // namespace nslib
