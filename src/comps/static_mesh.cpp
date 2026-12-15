#include "static_mesh.h"

namespace nslib
{

void init_comp_system(const static_mesh_tbl *tbl, static_mesh_system *sys, const null_type &)
{
    arr_init(&sys->render_dirty, tbl->entries.arena, bitset_entry_count(tbl->entries.capacity));
    arr_init(&sys->pending_removes, tbl->entries.arena, tbl->entries.capacity);
}

void terminate_comp_system(const static_mesh_tbl *tbl, static_mesh_system *sys)
{
    arr_terminate(&sys->render_dirty);
    arr_terminate(&sys->pending_removes);
}

void init_comp(static_mesh *sm, mem_arena *arena)
{
    arr_init(&sm->mat_mapping, arena);
}

void terminate_comp(static_mesh *sm)
{
    arr_terminate(&sm->mat_mapping);
}

void comp_added(static_mesh_tbl *tbl, static_mesh_system *sys, idx_t comp_i)
{
    arr_resize(&sys->render_dirty, bitset_entry_count(tbl->entries.size));
}

void comp_removed(static_mesh_tbl *tbl, static_mesh_system *sys, idx_t comp_i)
{
    asrt(tbl->st.cur_step);
    auto comp = get_static_mesh(*tbl, comp_i);
    if (is_valid(comp->rhndl)) arr_push_back(&sys->pending_removes, {.rhndl = comp->rhndl, .step = *tbl->st.cur_step});
    bitset_copy_clear(comp_i, tbl->entries.size - 1, sys->render_dirty.data);
    arr_resize(&sys->render_dirty, bitset_entry_count(tbl->entries.size - 1));
}

} // namespace nslib
