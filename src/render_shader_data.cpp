#include "render_shader_data.h"
#include "renderer.h"

namespace nslib
{

void fill_transform_ssbo_block(void *ssbo_item, const per_transform_render_data &rd, const void *)
{
    auto ssbo_ptr = (transform_ssbo_data *)(ssbo_item);
    ssbo_ptr->model = rd.cur;
    ssbo_ptr->prev_model = rd.prev;
}

void fill_material_ssbo_block(void *ssbo_item, const per_material_render_data &rd, const void *ssbo_user_data)
{
    auto ssbo_ptr = (material_ssbo_data *)ssbo_item;
    ssbo_ptr->tex_pool_idx = rd.tex_pool_idx;
    ssbo_ptr->sampler_idx = rd.sampler_idx;
    ssbo_ptr->tex_layer = rd.tex_layer;
    ssbo_ptr->use_col = rd.use_col;
    ssbo_ptr->col = rd.col;
}

void fill_view_ssbo_block(void *ssbo_item, const per_view_render_data &rd, const void *)
{
    auto ssbo_ptr = (view_ssbo_data *)ssbo_item;
    ssbo_ptr->view = rd.view;
    ssbo_ptr->proj = rd.proj;
    ssbo_ptr->proj_view = ssbo_ptr->proj * ssbo_ptr->view;
    ssbo_ptr->inv_proj_view = math::inverse(ssbo_ptr->proj_view);
}

void fill_pass_ssbo_block(void *ssbo_item, const per_pass_render_data &rd, const void *)
{
    auto ssbo_ptr = (pass_ssbo_data *)ssbo_item;
    ssbo_ptr->resolution = rd.resolution;
    ssbo_ptr->inv_resolution = 1.0 / rd.resolution;
}

void fill_frame_ubo_block(void *ubo_item, const per_frame_render_data &rd, const void *)
{
    auto ssbo_ptr = (frame_ubo_data *)ubo_item;
    ssbo_ptr->sim_elapsed = rd.sim_elapsed;
    ssbo_ptr->sim_dt = rd.sim_dt;
    ssbo_ptr->sim_frame_count = rd.sim_frame_count;
    ssbo_ptr->render_elapsed = rd.render_elapsed;
    ssbo_ptr->render_dt = rd.render_dt;
    ssbo_ptr->render_frame_count = rd.render_frame_count;
}

} // namespace nslib
