#pragma once
#include "comp_db.h" // IWYU pragma: export
#include "comp_macros.h"
#include "../render_defs.h"
#include "../containers/slot_pool.h" // IWYU pragma: export

namespace nslib
{
struct material_subgeom_mapping
{
    rid mat_id;
    u32 sm_mat_slot;
};

struct static_mesh
{
    COMP(STATIC_MESH)
    rid geom_id;
    // Viewports have a "layer_mask" with bits set - this static mesh will only be included in viewports that share at
    // least one bit with layers.
    u32 layers{1};
    array<material_subgeom_mapping> mat_mapping{};
    rdrawable_handle rhndl;
};

struct removed_static_mesh_entry
{
    rdrawable_handle rhndl;
    u32 step;
};

struct static_mesh_system
{
    array<u64> render_dirty;
    array<removed_static_mesh_entry> pending_removes;
};

COMP_TBL(static_mesh, static_mesh_system, null_type);
void comp_added(static_mesh_tbl *tbl, static_mesh_system *sys, idx_t comp_i);
void comp_removed(static_mesh_tbl *tbl, static_mesh_system *sys, idx_t comp_i);

void init_comp_system(const static_mesh_tbl *tbl, static_mesh_system *sys, const null_type &);
void terminate_comp_system(const static_mesh_tbl *tbl, static_mesh_system *sys);
void update_static_meshes(static_mesh_tbl *tbl);

void init_comp(static_mesh *sm, mem_arena *arena);
void terminate_comp(static_mesh *sm);
inline void copy_comp(static_mesh *dst, const static_mesh *src)
{
    *dst = *src;
    dst->rhndl = {};
}

} // namespace nslib
