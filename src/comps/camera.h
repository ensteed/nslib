#pragma once
#include "../math/matrix4.h"
#include "comp_macros.h"
#include "comp_db.h" // IWYU pragma: export

namespace nslib
{

enum camera_proj_type : u8
{
    CAMERA_PROJ_TYPE_PERSPECTIVE,
    CAMERA_PROJ_TYPE_ORTHO,
};

enum camera_fov_type : u8
{
    CAMERA_FOV_TYPE_VERTICAL,
    CAMERA_FOV_TYPE_HORIZONTAL,
};

struct camera_cached_sim_matrices
{
    // We actually send this to the sim snapshot
    mat4 proj;

    // But these are purely for gameplay/sim logic - updated when transform is dirty before the dirty is resolved with
    // update transforms, simply so we don't have to calculate on every gameplay call
    mat4 view;
    mat4 proj_view;
    mat4 inv_proj_view;
};

struct camera_proj_info
{
    // Degrees for perspective. For ortho, world-space size (half-height or half-width depending on fov_type) — change this to zoom in/out.
    f32 fov;
    f32 aspect;
    vec2 near_far;
    camera_proj_type ptype{CAMERA_PROJ_TYPE_PERSPECTIVE};
    camera_fov_type fov_type{CAMERA_FOV_TYPE_VERTICAL};
};

pup_func(camera_proj_info)
{
    pup_member(fov);
    pup_member(aspect);
    pup_member(near_far);
    pup_enum_member(camera_proj_type, u8, ptype);
    pup_enum_member(camera_fov_type, u8, fov_type);
}

struct camera
{
    COMP(CAMERA)
    camera_proj_info pi;
    // Cached - remade on update no need to serialize
    camera_cached_sim_matrices cached;
};

pup_func(camera)
{
    PUP_COMP_COMMON;
    pup_member(pi);
}

COMP_TBL(camera, null_type, null_type);
COMP_TBL_EMPTY_HOOKS(camera, null_type);
COMP_EMPTY_INIT_TERM(camera);
COMP_DEFAULT_COPY(camera);

void update_projection_mats(camera_tbl *tbl);
mat4 calculate_projection_mat(const camera_proj_info &cpi);

void set_camera_fov(camera_tbl *tbl, idx_t cam, f32 fov, camera_fov_type ft = CAMERA_FOV_TYPE_VERTICAL);
void set_camera_near_far(camera_tbl *tbl, idx_t cam, const vec2 &near_far);
void set_camera_aspect(camera_tbl *tbl, idx_t cam, f32 ar);
void set_camera_proj_type(camera_tbl *tbl, idx_t cam, camera_proj_type pt);

} // namespace nslib
