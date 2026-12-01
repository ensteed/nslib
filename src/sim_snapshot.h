#pragma once
#include "render_shader_data.h"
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
};

struct viewport_ss_entry_pass
{
    rid rbpp;
    rect rndr_area;
    static_array<mpass_slot_assignment, MAX_BP_PASS_SLOT_COUNT> targets;
    render_job_cb *draw_cb; // optional; invalid = use the pass default
    void *cb_user;
};

struct viewport_ss_entry
{
    rblueprint_handle rbp;
    mview vdata;
    view_ssbo_data sdata;
    static_array<viewport_ss_entry_pass, MAX_VIEWPORT_PASS_COUNT> passes;
};

struct transform_removed_entry {
    rtransform_handle rhndl;
    u32 step;
};

struct sim_snapshot
{
    mem_arena arena;
    u32 step;
    s64 step_anchor_ns;

    drawable_ss_update *draw_updates;
    u32 draw_update_count;

    transform_ss_update *tf_updates;
    u32 tf_update_count;

    viewport_ss_entry *viewports;
    u32 viewport_ss_count;

    transform_removed_entry *tf_removes;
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
