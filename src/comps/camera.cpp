#include "../platform.h"
#include "camera.h"

namespace nslib
{

mat4 calculate_projection_mat(const camera_proj_info &cpi)
{
    if (cpi.ptype == CAMERA_PROJ_TYPE_PERSPECTIVE) {
        return cpi.fov_type == CAMERA_FOV_TYPE_VERTICAL ? math::perspective_vfov(cpi.fov, cpi.aspect, cpi.near_far.x, cpi.near_far.y)
                                                        : math::perspective_hfov(cpi.fov, cpi.aspect, cpi.near_far.x, cpi.near_far.y);
    }
    else {
        f32 half_h, half_w;
        if (cpi.fov_type == CAMERA_FOV_TYPE_VERTICAL) {
            half_h = cpi.fov * 0.5f;
            half_w = half_h * cpi.aspect;
        }
        else {
            half_w = cpi.fov * 0.5f;
            half_h = half_w / cpi.aspect;
        }
        return math::ortho(-half_w, half_w, half_h, -half_h, cpi.near_far.x, cpi.near_far.y);
    }
}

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
            cam->cached.proj = calculate_projection_mat(cam->pi);
            cam->step_updated = *tbl->st.cur_step;
            unset_flags(word, flag);
        }
        tbl->st.dirty[i] = word;
    }
}

void set_camera_fov(camera_tbl *tbl, idx_t cam, f32 fov, camera_fov_type ft)
{
    tbl->entries[cam].pi.fov = fov;
    tbl->entries[cam].pi.fov_type = ft;
    mark_comp_dirty(tbl, cam);
}

void set_camera_near_far(camera_tbl *tbl, idx_t cam, const vec2 &near_far)
{
    tbl->entries[cam].pi.near_far = near_far;
    mark_comp_dirty(tbl, cam);
}

void set_camera_aspect(camera_tbl *tbl, idx_t cam, f32 ar)
{
    tbl->entries[cam].pi.aspect = ar;
    mark_comp_dirty(tbl, cam);
}

void set_camera_proj_type(camera_tbl *tbl, idx_t cam, camera_proj_type pt)
{
    tbl->entries[cam].pi.ptype = pt;
    mark_comp_dirty(tbl, cam);
}

} // namespace nslib
