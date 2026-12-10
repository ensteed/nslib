#pragma once
#include "render_defs.h"
#include "math/primitives.h"
#include "comps/comp_defs.h"

namespace nslib
{

enum view_target_type
{
    VIEW_TARGET_TYPE_TEXTURE,
    VIEW_TARGET_TYPE_BUFFER,
};

struct view_target_clear_value
{
    vec4 color;
    f32 depth;
    u32 stencil;
};

pup_func(view_target_clear_value)
{
    pup_member(color);
    pup_member(depth);
    pup_member(stencil);
}

struct view_target_assignment
{
    view_target_type type;
    rid target_id;
    view_target_clear_value clear_val;
};

pup_func(view_target_assignment)
{
    pup_member(type);
    pup_member(target_id);
    pup_member(clear_val);
}

struct scene_viewport_pass
{
    rid bp_pass;
    rid draw_cb; // optional; invalid = use the pass default
    rect render_area{0.0f, 0.0f, 1.0f, 1.0f};
    // Optional and owned by the sim side. When this viewport pass is snapshotted, this pointer is handed to the pass SSBO's
    // capture_user_data_func (sim thread), which copies whatever it needs into a fixed size block owned by the renderer. That copy - never
    // this pointer - is what fill_block_func receives on the render thread. Ignored if the pass SSBO is configured with a user_data_sz of
    // 0.
    void *ssbo_sim_user;
    static_array<view_target_assignment, MAX_BP_PASS_SLOT_COUNT> targets;
};

pup_func(scene_viewport_pass)
{
    pup_member(bp_pass);
    pup_member(draw_cb);
    pup_member(targets);
}

struct scene_viewport
{
    rid bp;
    ent_id camera;
    rect vp{0.0f, 0.0f, 1.0f, 1.0f};
    vec2 depth_mm;
    rect scissor{0.0f, 0.0f, 1.0f, 1.0f};
    u32 layer_mask;
    // Optional and owned by the sim side. When this viewport is snapshotted, this pointer is handed to the view SSBO's
    // capture_user_data_func (sim thread), which copies whatever it needs into a fixed size block owned by the renderer. That copy - never
    // this pointer - is what fill_block_func receives on the render thread. Ignored if the view SSBO is configured with a user_data_sz of
    // 0.
    void *ssbo_sim_user;
    static_array<scene_viewport_pass, MAX_VIEWPORT_PASS_COUNT> passes;
};

pup_func(scene_viewport)
{
    pup_member(bp);
    pup_member(camera);
    pup_member(passes);
}
} // namespace nslib
