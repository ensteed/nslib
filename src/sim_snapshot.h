#pragma once
#include "renderer.h"

namespace nslib
{

struct drawable_ss_update
{
    rdrawable_handle hndl;
    rdrawable d;
};

struct transform_ss_update
{
    rtransform_handle hndl;
    transform_trs prev_step;
    transform_trs cur_step;
    // Which simulation step was this transform updated on
    u32 step;
    void *fill_ssbo_block_userp;
};

struct viewport_ss_entry_pass
{
    rid rbpp;
    rect rndr_area;
    static_array<mpass_slot_assignment, MAX_BP_PASS_SLOT_COUNT> targets;
    
    // Draw func and it's user param
    render_job_cb *draw_func; // optional; invalid = use the pass default
    void *draw_func_userp;
    
    // Allocated on the snapshot and filled using the renderer's pass ssbo meta fill block userp callback and block
    // userp size. This get's passed to the fill pass ssbo block callback (from same ssbo meta struct) on the render thread
    void *fill_ssbo_block_userp;
};

struct viewport_ss_entry
{
    rblueprint_handle rbp;
    mview_meta vdata;
    mat4 proj;
    rtransform_handle tf;
    static_array<viewport_ss_entry_pass, MAX_VIEWPORT_PASS_COUNT> passes;
    
    // Allocated on the snapshot and filled using the renderer's view ssbo meta fill block userp callback and block
    // userp size. This get's passed to the fill view ssbo block callback (from same ssbo meta struct) on the render thread
    void *fill_ssbo_block_userp;
};

struct transform_ss_removal
{
    rtransform_handle rhndl;
    u32 step;
};

struct sim_snapshot
{
    mem_arena arena;
    u32 step;
    s64 step_anchor_ns;
    
    // Allocated on the snapshot and filled using the renderer's frame ssbo meta fill block userp callback and block
    // userp size. This get's passed to the fill frame ssbo block callback (from same ssbo meta struct) on the render thread
    void *fill_ssbo_block_userp;

    drawable_ss_update *draw_updates;
    u32 draw_update_count;

    transform_ss_update *tf_updates;
    u32 tf_update_count;

    viewport_ss_entry *viewports;
    u32 viewport_ss_count;

    transform_ss_removal *tf_removes;
    u32 tf_remove_count;
};

struct platform_snapshot
{
    mem_arena arena;

    u32 frame;
    f64 elapsed;
    f32 dt;
    svec2 window_pixel_size;
#ifdef USE_IMGUI
    void *imgui_data;
#endif
};

void build_manifest(rmanifest *m, const sim_snapshot &ss, const platform_snapshot &pf_ss);
void apply_sim_snapshot(renderer *r, const sim_snapshot &ss);
void apply_platform_snapshot(renderer *r, const platform_snapshot &ss);

} // namespace nslib
