#pragma once

#include "comp_db.h" // IWYU pragma: export
#include "comp_macros.h"
#include "../containers/slot_handle.h" // IWYU pragma: export
#include "../math/primitives.h"
#include "../render_defs.h"


namespace nslib
{
    
struct tf_heirarchy
{
    idx_t parent{INVALID_IDX};
    idx_t first_child{INVALID_IDX};
    idx_t next_sibling{INVALID_IDX};
    idx_t prev_sibling{INVALID_IDX};
};

struct transform
{
    COMP(TRANSFORM)
    transform_trs local;
    transform_trs world;
    transform_trs prev_world;
    rtransform_handle rhndl;
    tf_heirarchy h;
    // Optional and owned by the sim side. When this transform is snapshotted, this pointer is handed to the transform SSBO's
    // capture_user_data_func (sim thread), which copies whatever it needs into a fixed size block owned by the renderer. That copy - never
    // this pointer - is what fill_block_func receives on the render thread. Ignored if the transform SSBO is configured with a user_data_sz
    // of 0.
    void *ssbo_sim_user;
};

struct removed_transform_entry
{
    rtransform_handle rhndl;
    u32 step;
};

struct transform_system
{
    array<u64> render_dirty;
    array<removed_transform_entry> pending_removes;
};

COMP_TBL(transform, transform_system, null_type);
COMP_EMPTY_INIT_TERM(transform);
void comp_added(transform_tbl *tbl, transform_system *sys, idx_t comp_i);
void comp_removed(transform_tbl *tbl, transform_system *sys, idx_t comp_i);
void init_comp_system(const transform_tbl *tbl, transform_system *sys, const null_type &);
void terminate_comp_system(const transform_tbl *tbl, transform_system *sys);
void calc_world(transform_tbl *tbl, idx_t comp_i);
transform_trs peek_world(const transform_tbl &tbl, idx_t comp_i);
void update_world_transforms(transform_tbl *tbl);
void mark_transform_dirty(transform_tbl *tbl, idx_t comp);
void update_transform_pos(transform_tbl *tbl, idx_t tform, const vec3 &pos);
void update_transform_orientation(transform_tbl *tbl, idx_t tform, const quat &q);
void update_transform_scale(transform_tbl *tbl, idx_t tform, const vec3 &s);

} // namespace nslib
