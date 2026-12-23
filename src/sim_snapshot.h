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
    // Same as the pass/view ssbo_user_data below, but for the transform ssbo. Copied in to the renderer's transform user
    // data pool when the snapshot is applied.
    void *ssbo_user_data;
};

struct viewport_ss_entry_pass
{
    rid rbpp;
    rect rndr_area;
    static_array<mpass_slot_assignment, MAX_BP_PASS_SLOT_COUNT> targets;

    // Draw func and it's user param
    render_job_cb *draw_func; // optional; invalid = use the pass default
    void *draw_func_userp;

    // Allocated on the snapshot arena (pass ssbo user_data_sz bytes) and filled by the pass ssbo capture_user_data_func on the sim thread.
    // Passed to the pass ssbo fill_block_func on the render thread. Null if user_data_sz is 0.
    void *ssbo_user_data;
};

struct viewport_ss_entry
{
    rblueprint_handle rbp;
    mview_meta vdata;
    mat4 proj;
    rtransform_handle tf;
    mat4 view;
    static_array<viewport_ss_entry_pass, MAX_VIEWPORT_PASS_COUNT> passes;

    // Allocated on the snapshot arena (view ssbo user_data_sz bytes) and filled by the view ssbo capture_user_data_func on the sim thread.
    // Passed to the view ssbo fill_block_func on the render thread. Null if user_data_sz is 0.
    void *ssbo_user_data;
};

struct transform_ss_removal
{
    rtransform_handle rhndl;
    u32 step;
};

struct drawable_ss_removal
{
    rdrawable_handle rhndl;
    u32 step;
};

struct sim_snapshot
{
    mem_arena arena;
    u32 step;
    s64 step_anchor_ns;
    s64 real_step_ns;

    // Allocated on the snapshot arena (frame ssbo user_data_sz bytes) and filled by the frame ssbo capture_user_data_func on the sim
    // thread. Passed to the frame ssbo fill_block_func on the render thread. Null if user_data_sz is 0.
    void *ssbo_user_data;

    drawable_ss_update *draw_updates;
    u32 draw_update_count;

    transform_ss_update *tf_updates;
    u32 tf_update_count;

    viewport_ss_entry *scene_vps;
    u32 scene_vp_count;

    transform_ss_removal *tf_removes;
    u32 tf_remove_count;

    drawable_ss_removal *draw_removes;
    u32 draw_remove_count;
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
    viewport_ss_entry *editor_vps;
    u32 editor_vp_count;
};

template<typename T>
void *capture_ssbo_user_data(mem_arena *arena, const ssbo_meta<T> &meta, const void *ssbo_sim_user)
{
    if (meta.user_data_sz == 0) return nullptr;
    void *ret = mem_alloc(meta.user_data_sz, arena);
    return capture_ssbo_user_data(ret, meta.user_data_sz, meta, ssbo_sim_user);
}

void build_manifest(rmanifest *m, const sim_snapshot &ss, const platform_snapshot &pf_ss);
void apply_sim_snapshot(renderer *r, const sim_snapshot &ss);
void apply_platform_snapshot(renderer *r, const platform_snapshot &ss);

} // namespace nslib
