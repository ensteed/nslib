#include "../platform.h"
#include "camera.h"

namespace nslib
{

void update_projection_mats(camera_tbl *tbl)
{
    for (u32 i = 0; i < tbl->st.dirty.size; ++i) {
        auto word = tbl->st.dirty[i];
        while (word) {
            u32 bit = ctz(word);
            idx_t comp_i = (i << BITSET_SHIFT<u64>)+bit; // mult i by 64
            asrt(comp_i < tbl->entries.size);
            auto cam = get_camera(tbl, comp_i);
            u64 flag = make_flag<u64>(bit);

            if (cam->ptype == CAMERA_PROJ_TYPE_PERSPECTIVE) {
                cam->cached.proj = cam->fov_type == CAMERA_FOV_TYPE_VERTICAL
                                       ? math::perspective_vfov(cam->fov, cam->aspect, cam->near_far.x, cam->near_far.y)
                                       : math::perspective_hfov(cam->fov, cam->aspect, cam->near_far.x, cam->near_far.y);
            }
            else {
                f32 half_h, half_w;
                if (cam->fov_type == CAMERA_FOV_TYPE_VERTICAL) {
                    half_h = cam->fov * 0.5f;
                    half_w = half_h * cam->aspect;
                }
                else {
                    half_w = cam->fov * 0.5f;
                    half_h = half_w / cam->aspect;
                }
                cam->cached.proj = math::ortho(-half_w, half_w, half_h, -half_h, cam->near_far.x, cam->near_far.y);
            }

            cam->step_updated = *tbl->st.cur_step;
            unset_flags(word, flag);
        }
        tbl->st.dirty[i] = word;
    }
}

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

} // namespace nslib
