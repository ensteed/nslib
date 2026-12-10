#pragma once
#include "assets/material.h"
#include "math/vector4.h"
#include "math/matrix4.h"

namespace nslib
{
// GPU block layouts shared between the engine and the shaders. The renderer core treats these as opaque bytes sized by
// the configured block sizes, so it does not need to include this header.
struct per_view_render_data;
struct per_pass_render_data;
struct per_frame_render_data;
struct per_transform_render_data;
struct per_material_render_data;

struct transform_ssbo_data
{
    mat4 model;
    mat4 prev_model;
};

struct material_ssbo_texture
{
    idx_t pool;
    idx_t sampler;
    idx_t layer;
    u32 flags; // we want 16 bytes for this struct
};

struct material_ssbo_data
{
    material_ssbo_texture textures[MAT_SAMPLER_SLOT_COUNT];
    vec4 col;
};

struct view_ssbo_data
{
    mat4 view;
    mat4 proj;
    mat4 proj_view;
    mat4 inv_proj_view;
};

struct pass_ssbo_data
{
    vec2 resolution;
    vec2 inv_resolution;
};

// This data is used in uniform buffer - needs to be aligned to 16 bytes
struct frame_ubo_data
{
    f64 sim_elapsed;
    f32 sim_dt;
    u32 sim_frame_count;
    f64 render_elapsed;
    f32 render_dt;
    u32 render_frame_count;
};

void fill_transform_ssbo_block(void *ssbo_item, const per_transform_render_data &rd, const void *ssbo_user_data);
void fill_material_ssbo_block(void *ssbo_item, const per_material_render_data &rd, const void *ssbo_user_data);
void fill_view_ssbo_block(void *ssbo_item, const per_view_render_data &rd, const void *ssbo_user_data);
void fill_pass_ssbo_block(void *ssbo_item, const per_pass_render_data &rd, const void *ssbo_user_data);
void fill_frame_ubo_block(void *ubo_item, const per_frame_render_data &rd, const void *ssbo_user_data);

} // namespace nslib
