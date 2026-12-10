#include "../platform.h"
#include "transform.h"

namespace nslib {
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
    tbl->entries[comp_i].rhndl = {};
    tbl->entries[comp_i].step_updated = 0;
}

void comp_removed(transform_tbl *tbl, transform_system *sys, idx_t comp_i)
{
    asrt(tbl->st.cur_step);
    auto comp = get_transform(*tbl, comp_i);
    if (is_valid(comp->rhndl)) arr_push_back(&sys->pending_removes, {.rhndl = comp->rhndl, .step = *tbl->st.cur_step});
    bitset_copy_clear(comp_i, tbl->entries.size - 1, sys->render_dirty.data);
    arr_resize(&sys->render_dirty, bitset_entry_count(tbl->entries.size - 1));
}

void mark_transform_dirty(transform_tbl *tbl, idx_t comp_i)
{
    asrt(tbl->st.cur_step);

    // Already sim dirty means this whole subtree was marked earlier this step
    if (!mark_comp_dirty(tbl, comp_i)) return;

    // Now we need to recursively mark all of our heirarchy transforms dirty
    auto tf = &tbl->entries[comp_i];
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

    if (tf->step_updated != *tbl->st.cur_step) tf->prev_world = tf->world;

    // Calculate world recursively
    if (is_valid(tf->h.parent)) {
        calc_world(tbl, tf->h.parent);
        auto p = get_comp(tbl, tf->h.parent);
        tf->world = apply_trs(p->world, tf->local);
    }
    else {
        tf->world = tf->local;
    }

    // If this is the first one, our world was invalid before the update so set it after the update
    if (tf->step_updated == 0) tf->prev_world = tf->world;

    // Update our step updated
    tf->step_updated = *tbl->st.cur_step;

    // Mark dirty for renderer
    bitset_set_bit(comp_i, tbl->sys.render_dirty.data);
}

transform_trs peek_world(const transform_tbl &tbl, idx_t comp_i)
{
    auto tf = &tbl.entries[comp_i];
    if (!bitset_test_bit(comp_i, tbl.st.dirty.data)) return tf->world; // cached value is valid
    if (!is_valid(tf->h.parent)) return tf->local;
    return apply_trs(peek_world(tbl, tf->h.parent), tf->local);
}

void update_world_transforms(transform_tbl *tbl)
{
    for (u32 i = 0; i < tbl->st.dirty.size; ++i) {
        auto cur = tbl->st.dirty[i];
        while (cur) {
            u32 bit = ctz(cur);
            idx_t comp_i = (i << BITSET_SHIFT<u64>)+bit; // mult i by 64

            // We should never have bits set above our current comp table size
            asrt(comp_i < tbl->entries.size);

            // This clears the bit
            calc_world(tbl, comp_i);
            cur = tbl->st.dirty[i];
        }
    }
}

}
