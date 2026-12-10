#include "camera.h"
#include "../containers/slot_pool.h"

namespace nslib
{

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

}
