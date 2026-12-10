#pragma once
#include "comp_db.h"
#include "comp_macros.h"
#include "../render_defs.h"
#include "../containers/slot_pool.h"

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
    // Which layers this should be in
    u32 layers;
    array<material_subgeom_mapping> mat_mapping{};
    rdrawable_handle rhndl;
};

COMP_TBL(static_mesh, null_type, null_type);
COMP_EMPTY_TBL_HOOKS(static_mesh, null_type);
void init_comp(static_mesh *sm, mem_arena *arena);
void terminate_comp(static_mesh *sm);

} // namespace nslib
