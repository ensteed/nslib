#pragma once
#include "assets/geometry.h"
#include "assets/texture.h"
#include "assets/material.h"
#include "assets/technique.h"
#include "assets/shader.h"
#include "scene_viewport.h"
#include "comps/transform.h"
#include "comps/static_mesh.h"
#include "render_manifest.h"

namespace nslib
{
// 20 million triangles... thats a lot - works on desktop
const u32 MAX_STATIC_TRIANGLE_COUNT = 2000000;
const u32 MAX_SKINNED_TRIANGLE_COUNT = 200000;
// Default ind buffer size (holding all of our inds) in ind count (not byte size)
const u32 MAX_TOTAL_GEOM_IND_COUNT = (MAX_STATIC_TRIANGLE_COUNT + MAX_SKINNED_TRIANGLE_COUNT) * 3;
// Default vert buffer size (holding all of our verts) in vert count (not byte size)
// Gemeni showed me that on average we will have 2 : 1 triangle to vert ratio
const u32 MAX_STATIC_GEOM_VERT_COUNT = MAX_STATIC_TRIANGLE_COUNT / 2;
const u32 MAX_SKINNED_GEOM_VERT_COUNT = MAX_SKINNED_TRIANGLE_COUNT / 2;

intern constexpr const char *MAIN_GEOM_STREAM_GP = "main";
intern const rid MAIN_GEOM_STREAM_GP_ID = make_rid(MAIN_GEOM_STREAM_GP);

struct mem_arena;
struct renderer;
struct sim_region;
struct rmanifest;
struct static_mesh;
struct sim_snapshot;
struct platform_snapshot;

enum rvert_stream
{
    RVERT_STREAM_POS_COL,
    RVERT_STREAM_NORM_TAN_UV,
    RVERT_STREAM_SKINNED_POS_COL,
    RVERT_STREAM_SKINNED_NORM_TAN_UV,
    RVERT_STREAM_SKINNED_BONES_WEIGHT_ID,
    RVERT_STREAM_COUNT,
};

enum rvert_layout : u32
{
    RVERT_LAYOUT_STATIC_GEOM,
    RVERT_LAYOUT_SKINNED_GEOM,
    RVERT_LAYOUT_COUNT
};

struct rgeom_vert_pos_col
{
    vec3 pos;
    u32 col;
};

struct rgeom_vert_norm_tan_uv
{
    vec3 norm;
    vec3 tangent;
    vec2 uv;
};

struct rgeom_vert_bone_weights_ids
{
    // TODO: Pack these to unorm weights and u8 bonde ids
    vec4 bone_weights;
    uvec4 bone_ids;
};

using fill_render_job_user_data = void(void *render_user_data, const void *sim_user_data);
using get_render_job_user_data_size = sizet(const void *sim_user_data);

struct render_job_cb_entry
{
    render_job_cb *render_func;
    // This user data is accessed freely on the sim thread, so it cannot be passed to the render thread directly
    void *sim_user_data;
    // This callback is to tell the snapshot builder how big of a chunk you need for the user data passed to the draw
    // function. You can use sim_user_data to help determine that size.
    get_render_job_user_data_size *get_render_user_data_size;
    // Once the snapshot build creates a chunk for the render user data on the snapshot using the above, this function
    // is called so you can fill the render user data that is passed to the draw func. Keep in mind, the draw func runs
    // on the render thread, so any data needed MUST BE COPIED BY VALUE. We can't have pointers to sim data in here.
    fill_render_job_user_data *set_render_user_data;
};

using render_job_cb_hmap = hmap<rid, render_job_cb_entry>;

struct snapshot_prep_params {
    renderer *rndr;
    asset_cache *ac;
    comp_db *cdb;
    u32 geom_stream_gp;
    u32 confirmed_step;
    mem_arena *scratch;
};

struct build_sim_snapshot_params
{
    u32 step;
    s64 step_anchor_ns;
    const sim_region *sr;
    const asset_cache *cg;
    const render_job_cb_hmap *rjob_cbs;
    array_view<scene_viewport> vps;
    const renderer *rndr;
};

struct build_platform_snapshot_params
{
    u32 frame;
    f32 dt;
    f64 elapsed;
    svec2 window_pixel_size;
};

struct material_ssbo_user_data
{
    vec4 col;
};

// Setup vert/index buffers (stream group) for this geometry type and get the runtime id for it
u32 setup_geometry_stream_group(renderer *rndr);

bool push_upsert_geometry(renderer *rndr, geometry *geom, u32 stream_gp, mem_arena *arena);
u32 push_upsert_geometries(renderer *rndr, geometry_pool *geoms, u32 stream_gp, mem_arena *scratch);
u32 push_upsert_geometries(renderer *rndr, geometry *const geoms[], u32 count, u32 stream_gp, mem_arena *scratch);
bool push_destroy_geometry(renderer *rndr, geometry *geom);
u32 push_destroy_geometries(renderer *rndr, asset_pool<geometry> *geom_pool);
u32 push_destroy_geometries(renderer *rndr, geometry *const geoms[], u32 count);

bool push_upsert_texture(renderer *rndr, texture *tex, mem_arena *scratch);
u32 push_upsert_textures(renderer *rndr, texture_pool *tex_pool, mem_arena *scratch);
u32 push_upsert_textures(renderer *rndr, texture *const textures[], u32 count, mem_arena *scratch);
bool push_destroy_texture(renderer *rndr, texture *tex);
u32 push_destroy_textures(renderer *rndr, texture_pool *tex_pool);
u32 push_destroy_textures(renderer *rndr, texture *const textures[], u32 count);

bool push_upsert_technique(renderer *rndr, technique *tech, const shader_pool &sp, mem_arena *scratch);
u32 push_upsert_techniques(renderer *rndr, technique_pool *tech_pool, const shader_pool &sp, mem_arena *scratch);
u32 push_upsert_techniques(renderer *rndr, technique *const techs[], u32 count, const shader_pool &sp, mem_arena *scratch);
bool push_destroy_technique(renderer *rndr, technique *tech);
u32 push_destroy_techniques(renderer *rndr, technique_pool *tech_pool);
u32 push_destroy_techniques(renderer *rndr, technique *const techs[], u32 count);

void capture_material_ssbo_user_data(void *user_data, const void *mat);
bool push_upsert_material(renderer *rndr, material *mat, const texture_pool &txpool, const technique_pool &tpool, mem_arena *scratch);
u32 push_upsert_materials(renderer *rndr, material_pool *mat_pool, const texture_pool &txpool, const technique_pool &tpool, mem_arena *scratch);
u32 push_upsert_materials(renderer *rndr,
                          material *const mats[],
                          u32 count,
                          const texture_pool &txpool,
                          const technique_pool &tpool,
                          mem_arena *scratch);
bool push_destroy_material(renderer *rndr, material *mat);
u32 push_destroy_materials(renderer *rndr, material_pool *mat_pool);
u32 push_destroy_materials(renderer *rndr, material *const mats[], u32 count);

bool push_upsert_shader(renderer *rndr, shader *shdr, mem_arena *scratch);
u32 push_upsert_shaders(renderer *rndr, shader_pool *shdr_pool, mem_arena *scratch);
u32 push_upsert_shaders(renderer *rndr, shader *const shdrs[], u32 count, mem_arena *scratch);
bool push_destroy_shader(renderer *rndr, shader *shdr);
u32 push_destroy_shaders(renderer *rndr, shader_pool *shdr_pool);
u32 push_destroy_shaders(renderer *rndr, shader *const shdrs[], u32 count);

bool push_upsert_drawable(renderer *rndr, static_mesh *sm);
u32 push_upsert_drawables(renderer *rndr, static_mesh_tbl *sm_tbl);
u32 push_upsert_drawables(renderer *rndr, static_mesh *const sms[], u32 count);
bool push_destroy_drawable(renderer *rndr, static_mesh *sm);
u32 push_destroy_drawables(renderer *rndr, static_mesh_tbl *sm_tbl);
u32 push_destroy_drawables(renderer *rndr, static_mesh *const sms[], u32 count);

// Remove transforms from the render dirty bitfield that have been confirmed by the renderer and register
// transforms that are not registered yet
void prepare_geometries(renderer *rndr, geometry_pool *geoms, u32 stream_gp, mem_arena *scratch);
void prepare_textures(renderer *rndr, texture_pool *tex_pool, mem_arena *scratch);
void prepare_shaders(renderer *rndr, shader_pool *shdrs, mem_arena *scratch);
void prepare_techniques(renderer *rndr, technique_pool *techs, const shader_pool &sp, mem_arena *scratch);
void prepare_materials(renderer *rndr, material_pool *mats, const texture_pool &txpool, const technique_pool &tpool, mem_arena *scratch);

void prepare_transforms(renderer *rndr, transform_tbl *tbl, u32 confirmed_step);

void prepare_assets(renderer *rndr, asset_cache *ac, u32 geom_stream_gp, mem_arena *scratch);
void prepare_components(renderer *rndr, comp_db *cdb, u32 confirmed_step);
void prepare_for_snapshot(const snapshot_prep_params &p);

void build_snapshot(sim_snapshot *ss, const build_sim_snapshot_params &ssp);
void build_snapshot(platform_snapshot *ss, const build_platform_snapshot_params &ssp);

} // namespace nslib
