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
    vec4 color{};
    f32 depth{0.0f};
    u32 stencil{0};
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
    vec2 depth_mm{0.0f, 1.0f};
    rect scissor{0.0f, 0.0f, 1.0f, 1.0f};
    // This determines which static meshes are included in this viewport. A static mesh's "layers" bitfield must include
    // at least one bit that the viewport has set.
    u32 layer_mask{0xFFFFFFFF}; 
    static_array<scene_viewport_pass, MAX_VIEWPORT_PASS_COUNT> passes;
};

pup_func(scene_viewport)
{
    pup_member(bp);
    pup_member(camera);
    pup_member(passes);
}
} // namespace nslib
