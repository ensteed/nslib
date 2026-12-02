#include "engine_rendering.h"
#include "math/quaternion.h"
#include "sim_region.h"
#include "platform.h"

namespace nslib
{

struct renderer;

void set_camera_fov(camera_tbl *tbl, idx_t cam, f32 fov, camera_fov_type ft)
{
    tbl->entries[cam].fov = fov;
    tbl->entries[cam].fov_type = ft;
    mark_comp_dirty(tbl, cam);
}

void set_camera_near_far(camera_tbl *tbl, idx_t cam, const vec2 &near_far)
{
    tbl->entries[cam].near_far = near_far;
    mark_comp_dirty(tbl, cam);
}

void set_camera_aspect(camera_tbl *tbl, idx_t cam, f32 ar)
{
    tbl->entries[cam].aspect = ar;
    mark_comp_dirty(tbl, cam);
}

void set_camera_proj_type(camera_tbl *tbl, idx_t cam, camera_proj_type pt)
{
    tbl->entries[cam].ptype = pt;
    mark_comp_dirty(tbl, cam);
}

void init_comp_system(const transform_tbl *tbl, transform_system *system, const null_type &)
{
    arr_init(&system->render_dirty, tbl->entries.arena, bitset_entry_count(tbl->entries.capacity));
    arr_init(&system->pending_removes, tbl->entries.arena, tbl->entries.capacity);
    
}

void terminate_comp_system(const transform_tbl *tbl, transform_system *sys)
{
    arr_terminate(&sys->render_dirty);
    arr_terminate(&sys->pending_removes);
}

void comp_added(transform_tbl *tbl, transform_system *sys, idx_t comp_i)
{
    arr_resize(&sys->render_dirty, bitset_entry_count(tbl->entries.size));
    mark_transform_dirty(tbl, comp_i);
}

void comp_removed(transform_tbl *tbl, transform_system *sys, idx_t comp_i)
{
    asrt(tbl->st.cur_step);
    auto comp = get_transform(*tbl, comp_i);
    if (is_valid(comp->rhndl)) arr_push_back(&sys->pending_removes, {.rhndl=comp->rhndl, .step=*tbl->st.cur_step});
    bitset_copy_clear(comp_i, tbl->entries.size-1, sys->render_dirty.data);
    arr_resize(&sys->render_dirty, bitset_entry_count(tbl->entries.size-1));
}

void mark_transform_dirty(transform_tbl *tbl, idx_t comp_i)
{
    asrt(tbl->st.cur_step);

    // Already sim dirty means this whole subtree was marked earlier this step
    if (!mark_comp_dirty(tbl, comp_i)) return;

    // If this is the first time this step we have updated the transform, set our prev world. This isn't the same as
    // dirty because we may have applied the transform update multiple times mid frame (some things may require computed
    // world), and now we are marking it for another update. We would only want to set prev on the first update in the step.
    auto tf = &tbl->entries[comp_i];
    if (tf->step_updated != *tbl->st.cur_step) {
        tf->prev_world = tf->world;
        tf->step_updated = *tbl->st.cur_step;
    }

    // Now we need to recursively mark all of our heirarchy transforms dirty
    for (idx_t c = tf->h.first_child; is_valid(c); c = tbl->entries[c].h.next_sibling) {
        mark_transform_dirty(tbl, c);
    }
}

void update_transform_pos(transform_tbl *tbl, idx_t tform, const vec3 &pos)
{
    auto tf = &tbl->entries[tform];
    mark_transform_dirty(tbl, tform);
    tf->local.pos = pos;
}

void update_transform_orientation(transform_tbl *tbl, idx_t tform, const quat &q)
{
    auto tf = &tbl->entries[tform];
    mark_transform_dirty(tbl, tform);
    tf->local.orientation = q;
}

void update_transform_scale(transform_tbl *tbl, idx_t tform, const vec3 &s)
{
    auto tf = &tbl->entries[tform];
    mark_transform_dirty(tbl, tform);
    tf->local.scale = s;
}

void calc_world(transform_tbl *tbl, idx_t comp_i)
{
    if (!bitset_clear_bit(comp_i, tbl->st.dirty.data)) return;
    auto tf = &tbl->entries[comp_i];
    if (is_valid(tf->h.parent)) {
        calc_world(tbl, tf->h.parent);
        auto p = get_comp(tbl, tf->h.parent);
        tf->world = apply_trs(p->world, tf->local);
    }
    else {
        tf->world = tf->local;
    }
    // Mark dirty for renderer
    bitset_set_bit(comp_i, tbl->sys.render_dirty.data);
}

void update_world_transforms(transform_tbl *tbl)
{
    for (u32 i = 0; i < tbl->st.dirty.size; ++i) {
        auto cur = tbl->st.dirty[i];
        while (cur) {
            u32 lowest_set_bit = ctz(cur);
            idx_t comp_i = (i << BITSET_SHIFT<u64>)+lowest_set_bit; // mult i by 64

            // We should never have bits set above our current comp table size
            asrt(comp_i < tbl->entries.size);

            // This clears the bit
            calc_world(tbl, comp_i);
            cur = tbl->st.dirty[i];
        }
    }
}

void init_static_model(static_mesh *sm, mem_arena *arena)
{
    arr_init(&sm->mat_mapping, arena);
}

void init_comp(static_mesh *sm, mem_arena *arena)
{
    // add_comp can copy a populated component in - only claim an arena if there isn't one
    if (!sm->mat_mapping.arena) {
        init_static_model(sm, arena);
    }
}

void terminate_static_model(static_mesh *sm)
{
    arr_terminate(&sm->mat_mapping);
}

intern void init_comp_db(comp_db *cdb, mem_arena *arena)
{
    arr_init(&cdb->comp_tables, arena);
}

intern void terminate_comp_db(comp_db *cdb)
{
    arr_terminate(&cdb->comp_tables);
}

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

    add_static_mesh_tbl(&reg->cdb);
    add_camera_tbl(&reg->cdb, 64);
    add_transform_tbl(&reg->cdb, 5000);
}

void terminate_sim_region(sim_region *reg)
{
    remove_transform_tbl(&reg->cdb);
    remove_camera_tbl(&reg->cdb);
    remove_static_mesh_tbl(&reg->cdb);

    hmap_terminate(&reg->entmap);
    terminate_comp_db(&reg->cdb);
    arr_terminate(&reg->ents);
}

} // namespace nslib
