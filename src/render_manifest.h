#pragma once
#include "containers/slot_pool.h" // IWYU pragma: export
#include "render_defs.h"
#include "math/primitives.h"
#include "math/vector4.h"

#define MPASS_TEXTURE_SA_CCF_DS(phndl, clear_col_float, clear_depth, clear_stencil)                                                        \
    {                                                                                                                                      \
        .type = mslot_target_type::TEXTURE,                                                                                                \
        .t{                                                                                                                                \
            .hndl = phndl,                                                                                                                 \
            .clear_val{                                                                                                                    \
                .type = mpass_clear_value::COLOR_TYPE_FLOAT,                                                                               \
                .fc{clear_col_float},                                                                                                      \
                .depth = clear_depth,                                                                                                      \
                .stencil = clear_stencil,                                                                                                  \
            },                                                                                                                             \
        },                                                                                                                                 \
    }

#define MPASS_TEXTURE_SA_CCF(hndl, clear_col_float)                                                                                        \
    MPASS_TEXTURE_SA_CCF_DS(hndl, clear_col_float, DEFAULT_DEPTH_CLEAR, DEFAULT_STENCIL_CLEAR)

#define MPASS_TEXTURE_SA_DS(phndl, clear_depth, clear_stencil)                                                                             \
    {                                                                                                                                      \
        .type = mslot_target_type::TEXTURE,                                                                                                \
        .t{                                                                                                                                \
            .hndl = phndl,                                                                                                                 \
            .clear_val{                                                                                                                    \
                .depth = clear_depth,                                                                                                      \
                .stencil = clear_stencil,                                                                                                  \
            },                                                                                                                             \
        },                                                                                                                                 \
    }

#define MPASS_TEXTURE_SA(hndl)                                                                                                             \
    {                                                                                                                                      \
        .type = mslot_target_type::TEXTURE,                                                                                                \
        .t = hndl,                                                                                                                         \
    }

#define MPASS_TEXTURE_SA_CCS_DS(phndl, clear_col_signed_int, clear_depth, clear_stencil)                                                   \
    {                                                                                                                                      \
        .type = mslot_target_type::TEXTURE,                                                                                                \
        .t{                                                                                                                                \
            .t = phndl,                                                                                                                    \
            .clear_val{                                                                                                                    \
                .type = COLOR_TYPE_SINT,                                                                                                   \
                .sc{clear_col_signed_int},                                                                                                 \
                .depth = clear_depth,                                                                                                      \
                .stencil = clear_stencil,                                                                                                  \
            },                                                                                                                             \
        },                                                                                                                                 \
    }

#define MPASS_TEXTURE_SA_CCS(hndl, clear_col_signed_int)                                                                                   \
    MPASS_TEXTURE_SA_CCS_DS(hndl, clear_col_signed_int, DEFAULT_DEPTH_CLEAR, DEFAULT_STENCIL_CLEAR)

#define MPASS_TEXTURE_SA_CCU_DS(phndl, clear_col_unsigned_int, clear_depth, clear_stencil)                                                 \
    {                                                                                                                                      \
        .type = mslot_target_type::TEXTURE,                                                                                                \
        .t{                                                                                                                                \
            .t = phndl,                                                                                                                    \
            .clear_val{                                                                                                                    \
                .type = COLOR_TYPE_UINT,                                                                                                   \
                .uc{clear_col_unsigned_int},                                                                                               \
                .depth = clear_depth,                                                                                                      \
                .stencil = clear_stencil,                                                                                                  \
            },                                                                                                                             \
        },                                                                                                                                 \
    }

#define MPASS_TEXTURE_SA_CCU(hndl, clear_col_unsigned_int)                                                                                 \
    MPASS_TEXTURE_SA_CCU_DS(hndl, clear_col_unsigned_int, DEFAULT_DEPTH_CLEAR, DEFAULT_STENCIL_CLEAR)

#define MPASS_BUFFER_SA(hndl)                                                                                                              \
    {                                                                                                                                      \
        .type = mslot_target_type::BUFFER,                                                                                                 \
        .t = hndl,                                                                                                                         \
    }

namespace nslib
{

struct renderer;
struct rbuffer_target_fif;
struct rtexture_target_fif;

enum rtechnique_dyn_state_flag
{
    RTECHNIQUE_DYN_STATE_FLAG_CULL_BACK = RTECHNIQUE_FLAG_CULL_BACK,
    RTECHNIQUE_DYN_STATE_FLAG_CULL_FRONT = RTECHNIQUE_FLAG_CULL_FRONT,
    RTECHNIQUE_DYN_STATE_FLAG_STENCIL_TEST = RTECHNIQUE_FLAG_STENCIL_TEST,
};
using rtechnique_dyn_state_flags = u32;

struct rstencil_op_state
{
    rstencil_op on_fail;
    rstencil_op on_pass;
    rstencil_op on_depth_fail;
    rcompare_op comp;
    u32 comp_mask;
    u32 write_mask;
    u32 ref;
};

struct rdepth_bias
{
    float const_factor;
    float slope_factor;
    float clamp;
};

op_eq_func(rdepth_bias)
{
    return fequals(lhs.clamp, rhs.clamp) && fequals(lhs.const_factor, rhs.const_factor) && fequals(lhs.slope_factor, rhs.slope_factor);
}

op_neq_func(rdepth_bias);

struct rdraw_dyn_state
{
    rtechnique_dyn_state_flags dflags;
    rstencil_op_state stencil_front;
    rstencil_op_state stencil_back;
    vec4 blend_consts;
    rdepth_bias depth_b;
    // Should almost never be set to something different
    rfront_face_winding ffw{DEFAULT_FRONT_FACE_WINDING};
};

struct mdraw_ssbo_data
{
    idx_t transform_idx;
    idx_t material;
    idx_t view;
    idx_t pass;
};

struct mdraw_params
{
    idx_t transform_idx;
    rgeom_handle geom;
    idx_t subgeom;
    rmaterial_handle mat;
    rtechnique_handle tech;
    u32 layers;
};

struct mdraw_call
{
    idx_t transform_idx;
    idx_t geom;
    idx_t subgeom;
    idx_t mat;
    idx_t pl;
    // Dynamic pipeline state
    rdraw_dyn_state dstate;
    vec4 scissor_override{};
    // Computed sort key for the draw call - used to sort the draw calls in a render job before submission.
    // Feel free to override for custom sorting
    u64 sort_key;
    u32 inst_count;
};

enum struct mslot_target_type
{
    INVALID,
    TEXTURE,
    BUFFER
};

enum struct rect_size_mode
{
    NORMALIZED,
    ABSOLUTE
};

struct mpass_clear_value
{
    // 0 to 1 color value
    enum color_type
    {
        COLOR_TYPE_FLOAT,
        COLOR_TYPE_SINT,
        COLOR_TYPE_UINT
    } type{COLOR_TYPE_FLOAT};

    union
    {
        vec4 fc;
        svec4 sc;
        uvec4 uc;
    };

    // Depth component
    f32 depth{DEFAULT_DEPTH_CLEAR};
    // Stencil component
    u32 stencil{DEFAULT_STENCIL_CLEAR};
};

struct rtexture_target_meta
{
    rtexture_target_handle hndl;
    mpass_clear_value clear_val{};
};

struct mpass_slot_assignment
{
    // Is this a buffer or texture assignment
    mslot_target_type type{};
    // This specifies the value any attachments set to clear on load will be cleared to.
    union
    {
        rtexture_target_meta t{};
        rbuffer_target_handle b;
    };
};

struct mpass_params
{
    rblueprint_handle rbp;
    // Render blueprint pass idx
    rid rbpp;
    // Which rectangle area type to use
    rect_size_mode rsm{rect_size_mode::NORMALIZED};
    union
    {
        // Coordinates x,y and width/height of the render area normalized to the framebuffer size
        rect norm_render_area{0.0f, 0.0f, 1.0f, 1.0f};
        // Coordinates x,y and width/height of the render area in absolute pixels
        srect render_area;
    };
    const mpass_slot_assignment *assignments;
    sizet assignment_count;
    const void *ssbo_user_data;
};

struct mpass
{
    // These need to match exactly in size with the rbp slot count
    static_array<mpass_slot_assignment, MAX_BP_PASS_SLOT_COUNT> slot_assignments;
    // Render blueprint
    rblueprint_handle rbp;
    // Render blueprint pass idx
    idx_t rbpp;
    // This is calculated as the smallest attachment texture from assignments when adding the pass
    uvec2 dims;
    // Coordinates x,y and width/height of the render area normalized to the framebuffer size
    // Anything outside this area has no render operation
    rect_size_mode ra_size_mode{rect_size_mode::NORMALIZED};
    union
    {
        rect norm_render_area{0.0f, 0.0f, 1.0f, 1.0f};
        srect render_area;
    };
    const void *ssbo_user_data;
};

struct mview_meta {
    // Coordinates x,y and width/height of the viewport normalized to the framebuffer size
    // The scene is "squished" to fit
    rect_size_mode vp_size_mode{rect_size_mode::NORMALIZED};
    rect vp{0.0f, 0.0f, 1.0f, 1.0f};
    // How do we map the NDC to the depth buffer
    vec2 vp_depth_min_max{0.0f, 1.0f};
    // Coordinates x,y and width/height of a scissor normalized to the framebuffer size
    // The scene is cut off by the rasterizer to fit in this window
    rect_size_mode scissor_size_mode{rect_size_mode::NORMALIZED};
    union
    {
        rect norm_scissor{0.0f, 0.0f, 1.0f, 1.0f};
        srect scissor;
    };
    u32 layer_mask;
};

struct mview
{
    mview_meta vmeta;
    mat4 proj;
    // View is taken from interpolated transform inverse
    rtransform_handle view_tf;
    // If view_tf is invalid, this view is directly used
    mat4 view;
    // SSBO user data
    const void *ssbo_user_data;
};

struct mview_params
{
    // View
    const mview_meta *vmeta;
    const mat4 *proj;
    rtransform_handle view_tf;
    const mat4 *view;
    // SSBO user data
    const void *ssbo_user_data;
};

struct render_job_cb_params;
struct platform_snapshot;
using render_job_cb = void(const render_job_cb_params &, const void *user);

struct mrender_job
{
    // Manifest pass idx
    idx_t mp;
    // Manifest view idx
    idx_t mv;
    // Per job arena
    mem_arena arena;
    // Job draw calls
    array<mdraw_call> dcs;
    // Sorted draw calls - this is used to fill the instance SSBO
    array<idx_t> sorted_dcs;
    // Instanced draw calls - this is the pared down sorted_dcs with only unique draw calls. Will match sorted draw
    // calls exactly if there is nothing that can be instanced
    array<idx_t> instanced_dcs;
    // Callback draw function
    render_job_cb *cb;
    // Draw function param
    const void *cb_user;
};

struct mrender_job_params
{
    idx_t pass;
    idx_t view;
    u32 max_draw_calls;
    render_job_cb *cb;
    const void *cb_user;
};

struct rmanifest
{
    renderer *rndr;
    u8 fif;
    u32 sim_step;
    s64 sim_fixed_dt_ns;
    // Used for interpolation
    s64 sim_real_dt_ns;
    s64 sim_step_anchor_ns;
    // SSBO (for frame) user data
    const void *ssbo_user_data;
    array<rbuffer_target_fif> buffers;
    array<rtexture_target_fif> textures;
    array<mpass> passes;
    array<mview> views;
    array<mrender_job> jobs;
    const platform_snapshot *pf_ss;
};

struct create_rmanifest_params
{
    renderer *rndr;
    // Frame in flight
    u8 fif;
    // Which sim step are we rendering
    u32 sim_step;
    // How many ns does this step simulate (should be the sim fixed step)
    s64 sim_fixed_dt_ns;
    // How many real time ns does this step cover (for 1.0 time scale this is same as fixed step)
    s64 sim_real_dt_ns;
    // Step anchor ns what we should use to interpolate - includes any skipped frame ns to keep sim in sync with render
    // wall clock
    s64 sim_step_anchor_ns;
    // SSBO (for frame) user data
    const void *ssbo_user_data;
};

struct manifest_max_counts
{
    u32 passes;
    u32 views;
    u32 render_jobs;
    u32 draw_calls_per_job;
    u32 texture_targets;
    u32 buffer_targets;
};

// Draw funcs
#ifdef USE_IMGUI
void draw_imgui(const render_job_cb_params &, const void *);
#endif
void draw_geometry(const render_job_cb_params &, const void *);

rmanifest *create_manifest(const create_rmanifest_params &p);
// Records the manifest into the frame's command buffer. Called by end_render_frame - the recorded buffer is
// submitted and presented there.
bool execute_manifest(rmanifest *m);

void update_transform_data(rmanifest *m, idx_t transform, const void *data);
void update_material_data(rmanifest *m, rmaterial_handle mh, const void *data);

idx_t push_pass(rmanifest *m, const mpass_params &p);
u32 push_slot_assignment(rmanifest *m, idx_t pid, const mpass_slot_assignment &sa);
idx_t push_view(rmanifest *m, const mview_params &p);
idx_t push_render_job(rmanifest *m, const mrender_job_params &p);
u32 push_draw(rmanifest *m, const mdraw_params &dp);

} // namespace nslib
