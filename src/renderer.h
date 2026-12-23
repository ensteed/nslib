#pragma once
#include "containers/spsc_queue.h"
#include "math/matrix4.h"
#include "stopwatch.h"
#include "containers/slot_pool.h"
#include "vkr_context.h"
#include "render_blueprint.h"
#include "render_manifest.h"
#include "rformat.h"
#include "rtexture_registry.h"

struct ImGuiContext;

namespace nslib
{

// The parts of technique pass state that can be overwritten by a material
enum rdraw_state_override_flag : u8
{
    RDRAW_STATE_OVERRIDE_FLAG_NONE = 0,
    RDRAW_STATE_OVERRIDE_FLAG_CULLING = make_flag<u8>(0),
    RDRAW_STATE_OVERRIDE_FLAG_STENCIL_TEST = make_flag<u8>(1),
    RDRAW_STATE_OVERRIDE_FLAG_STENCIL_OP_FRONT = make_flag<u8>(2),
    RDRAW_STATE_OVERRIDE_FLAG_STENCIL_OP_BACK = make_flag<u8>(3),
    RDRAW_STATE_OVERRIDE_FLAG_BLEND_CONSTANTS = make_flag<u8>(4),
    RDRAW_STATE_OVERRIDE_FLAG_DEPTH_BIAS = make_flag<u8>(5),
    RDRAW_STATE_OVERRIDE_FLAG_ALL =
        (RDRAW_STATE_OVERRIDE_FLAG_CULLING | RDRAW_STATE_OVERRIDE_FLAG_STENCIL_TEST | RDRAW_STATE_OVERRIDE_FLAG_STENCIL_OP_FRONT |
         RDRAW_STATE_OVERRIDE_FLAG_STENCIL_OP_BACK | RDRAW_STATE_OVERRIDE_FLAG_BLEND_CONSTANTS | RDRAW_STATE_OVERRIDE_FLAG_DEPTH_BIAS),
};
using rdraw_state_override_flags = u8;

enum renderer_flag : u32
{
    RENDERER_FLAG_NONE = 0,
    RENDERER_FLAG_WINDOW_RESIZED = make_flag<u32>(0),
};
using renderer_flags = u32;

template<typename T>
struct gpu_resource_entry
{
    T gpu_d;
    u64 key;
};

template<typename T>
struct gpu_resource_cache
{
    hmap<u64, slot_handle<gpu_resource_entry<T>>> key_lut;
    slot_pool<gpu_resource_entry<T>> items;
};

using rframebuffer_entry = gpu_resource_entry<vkr_framebuffer>;
using rframebuffer_handle = slot_handle<rframebuffer_entry>;
using rframebuffer_cache = gpu_resource_cache<vkr_framebuffer>;

using rpipeline_entry = gpu_resource_entry<gpu_handle>;
using rpipeline_handle = slot_handle<rpipeline_entry>;
using rpipeline_cache = gpu_resource_cache<gpu_handle>;

struct camera;
struct transform;
struct rsubgeom_range
{
    // Indice offset
    u32 offset;
    // Indice count
    u32 count;
};

struct rshader_stage_desc
{
    const void *src;
    sizet src_byte_size;
    const char *entry_point;
    rshader_stage_type stype;
};

struct rshader_desc
{
    const char *name;
    rshader_handle hndl;
    rshader_stage_desc *stages;
    u8 stage_cnt;
};

struct rbp_info
{
    // Pass id - must use rid as we cannot resolve the sim side rid without getting bp pointer (which would violate
    // thread boundary)
    rid pid;
    // Subpass ind
    idx_t spi{0};
};

struct rblend_info
{
    rblend_factor src;
    rblend_factor dst;
    rblend_op op;
};

struct rattachment_blend_info
{
    b8 blend_enable;
    rblend_info color;
    rblend_info alpha;
    rcolor_component_flags write_mask;
};

enum rtechnique_desc_flag
{
    RTECHNIQUE_DESC_FLAG_PRIMITIVE_RESTART_ENABLED = RTECHNIQUE_FLAG_PRIMITIVE_RESTART_ENABLED,
    RTECHNIQUE_DESC_FLAG_CLAMP_DEPTH = RTECHNIQUE_FLAG_CLAMP_DEPTH,
    RTECHNIQUE_DESC_FLAG_DISCARD_RASTERIZER = RTECHNIQUE_FLAG_DISCARD_RASTERIZER,
    RTECHNIQUE_DESC_FLAG_SAMPLE_SHADING = RTECHNIQUE_FLAG_SAMPLE_SHADING,
    RTECHNIQUE_DESC_FLAG_MS_ALPHA_TO_COVERAGE = RTECHNIQUE_FLAG_MS_ALPHA_TO_COVERAGE,
    RTECHNIQUE_DESC_FLAG_MS_ALPHA_TO_ONE = RTECHNIQUE_FLAG_MS_ALPHA_TO_ONE,
    RTECHNIQUE_DESC_FLAG_DEPTH_TEST = RTECHNIQUE_FLAG_DEPTH_TEST,
    RTECHNIQUE_DESC_FLAG_DEPTH_WRITE = RTECHNIQUE_FLAG_DEPTH_WRITE,
    RTECHNIQUE_DESC_FLAG_DEPTH_BOUNDS_TEST = RTECHNIQUE_FLAG_DEPTH_BOUNDS_TEST,
    RTECHNIQUE_DESC_FLAG_DEPTH_BIAS = RTECHNIQUE_FLAG_DEPTH_BIAS,
    RTECHNIQUE_DESC_FLAG_BLEND_LOGIC_OP = RTECHNIQUE_FLAG_BLEND_LOGIC_OP,
};
using rtechnique_desc_flags = u32;

// TODO: Add depth bias to dynamic state along with viewports and scissor
struct rtechnique_pass_desc
{
    rgeom_topology topology;
    rpolygon_mode poly_mode;
    u32 tess_patch_control_points;
    // Depth op
    rcompare_op depth_compare_op;
    // Should leave as this unless doing something with depth bounds test turned on. Otherwise this isn't even looked at.
    vec2 depth_bounds{0.0f, 1.0f};
    rlogic_op logic_op;

    // The same blending is used for all attachments, so we just need to store the one and copy it into each attachment
    // render side
    rattachment_blend_info atts_blending;

    rtechnique_desc_flags tmask;
    rshader_handle shader;

    rbp_info bp_info{};
    idx_t geom_buffer_layout;

    rdraw_dyn_state dstate;
    rdraw_state_override_flags dstate_can_override;
};

struct rtechnique_desc
{
    const rtechnique_pass_desc *passes;
    rtechnique_handle hndl;
    rblueprint_handle rbp;
    sizet pass_count;
    const char *name;
};

namespace err_code
{
enum render
{
    RENDER_NO_ERROR,
    RENDER_INIT_FAIL,
    RENDER_SETUP_GEOMETRY_BUFFERS_FAIL,
    RENDER_LOAD_SHADERS_FAIL,
    RENDER_ACQUIRE_IMAGE_FAIL,
    RENDER_INIT_IMAGE_FAIL,
    RENDER_UPLOAD_IMAGE_FAIL,
    RENDER_INIT_IMAGE_VIEW_FAIL,
    RENDER_ADD_IMAGE_FAIL,
    RENDER_WAIT_FENCE_FAIL,
    RENDER_RESET_FENCE_FAIL,
    RENDER_SUBMIT_QUEUE_FAIL,
    RENDER_PRESENT_KHR_FAIL,
};
}

// We use a single vertex and indice buffer for all geometries
struct rgeom_info
{
    // Attached to the vert_mem allocation
    small_str name;

    // Mem for stream 0 of the vert layout
    VmaVirtualAllocation vert_mem{VK_NULL_HANDLE};

    // This is the block that was used for the virtual block allocation above
    VmaVirtualBlock vert_block{VK_NULL_HANDLE};

    // This is determined by taking the byte offset / sizeof(stream element)
    u32 vert_offset;

    // Mem for index stream
    VmaVirtualAllocation ind_mem{VK_NULL_HANDLE};

    // This is the block that was used for the ind virtual block allocations
    VmaVirtualBlock ind_block{VK_NULL_HANDLE};

    // This is determined by taking the byte offset / sizeof(stream element)
    u32 ind_offset;

    // Indice range for each subgeometry
    static_array<rsubgeom_range, MAX_SUBGEOM_COUNT> subgeom_vert_ind_counts;
};

struct vert_attrib_desc
{
    u32 shader_location;
    rformat fmt;
};

struct vert_stream_desc
{
    const char *dbg_name;
    static_array<vert_attrib_desc, VKR_MAX_VERT_ATTRIBS> attribs;
};

struct geometry_vert_layout_desc
{
    static_array<vert_stream_desc, VKR_MAX_VERT_BINDINGS> streams;
    u32 max_vert_count;
};

struct geometry_stream_group_desc
{
    const char *name;
    static_array<geometry_vert_layout_desc, MAX_GEOMETRY_LAYOUT_COUNT> layouts;
    u32 max_ind_count;
};

struct rmaterial_texture_info
{
    u32 slot;
    rsampler_type sampler_type;
    rmaterial_texture_source_type src_type;
    union
    {
        rtexture_handle asset_rhndl{};
        rtexture_target_handle target_rhndl;
    };
};

struct rmaterial_info
{
    small_str name;
    rdraw_dyn_state dstate;
    rdraw_state_override_flags override_mask;
    static_array<rtechnique_handle, MAX_MATERIAL_TECHNIQUE_COUNT> techs;
    static_array<rmaterial_texture_info, MAX_MATERIAL_TEXTURE_COUNT> textures;
    // User data is stored in material active set pool
};

struct rshader_stage_info
{
    // Don't name your entry point longer than this
    small_str entry_point{};
    const VkSpecializationInfo *specialized_info{nullptr};
    VkShaderModule sm{0};
};

struct rshader_info
{
    small_str name;
    rshader_stage_info stages[RSHADER_STAGE_TYPE_COUNT]{};
};

struct rtechnique_pass_entry
{
    idx_t subpass;
    idx_t bp_pass;
    rpipeline_handle pline;
    rdraw_dyn_state dstate;
    rdraw_state_override_flags can_override{RDRAW_STATE_OVERRIDE_FLAG_ALL};
};

struct rtechnique_info
{
    small_str name;
    rblueprint_handle rbp;
    static_array<rtechnique_pass_entry, MAX_BP_PASS_COUNT> rpass_plines;
};

struct imgui_ctxt
{
    ImGuiContext *ctxt;
    VkDescriptorPool pool{VK_NULL_HANDLE};
    VkRenderPass rpass{VK_NULL_HANDLE};
    mem_arena fl;
};

struct frame_thread_cmd
{
    VkCommandPool pool{VK_NULL_HANDLE};
    VkCommandBuffer buf{VK_NULL_HANDLE};
};

struct frame_context
{
    // Updated at the start of each render frame once the image ind is acquired
    // The only reason to keep it per frame is for debug reasons we can see what the im was last frame
    u32 cur_im_ind;

    // Frame cmd pool
    // TODO: There should really be a command pool for each frame, and a command buffer allocated for each draw set
    array<frame_thread_cmd> thread_pools;

    // Synchronization
    VkFence in_flight;
    VkSemaphore image_avail;
};

struct stream_buffer_entry
{
    small_str name;
    vkr_buffer buffer;
};

struct geom_buffer_layout_entry
{
    vkr_vertex_layout vert_layout;
    VmaVirtualBlock vert_block;
    static_array<stream_buffer_entry, VKR_MAX_VERT_BINDINGS> vert_streams;
};

// Geometry stream groups all share the same indice buffer, so can all bound bound at the same time
struct geom_stream_group
{
    // The name is stored in the stream buffer entry for indices - the id is generated from that name
    rid id{};
    static_array<geom_buffer_layout_entry, MAX_GEOMETRY_LAYOUT_COUNT> layouts{};
    VmaVirtualBlock indices_block{VK_NULL_HANDLE};
    stream_buffer_entry indice_stream;
};

struct rgeom_desc
{
    const char *name{};
    rgeom_handle hndl;
    // Which geometry streams group
    u32 group{};
    // The specific layout to use within the geometry streams group
    u32 layout{};
    // Number of verts in this geometry. Each stream must have the same vert count
    u32 vert_count{};
    // Should be an array of void* mem pointers - the array size matching the number of vert streams specified in layout
    const void *const *vert_data{};
    // Indice data
    const void *ind_data{};
    // The number of indices in this geometry
    u32 ind_count{};
    // The indice range for each sub geometry
    const rsubgeom_range *subgeoms{};
    // The total number of sub geometries
    u32 subgeom_cnt{};
    // Topology
    rgeom_topology topology;
};

struct rview
{
    mat4 proj;
    mat4 cam;
    mat4 proj_cam;
};

struct rdraw_item
{
    rgeom_handle geom;
    idx_t subgeom;
    rmaterial_handle mat;
};

struct rdrawable
{
    rtransform_handle tform;
    // Which layers (in the layer_mask in viewport) is this drawable part of
    u32 layers;
    static_array<rdraw_item, MAX_SUBGEOM_COUNT> items;
};

struct rtransform
{
    transform_trs cur_step;
    transform_trs prev_step;
    mat4 cur;
    u32 update_step;
};

// This will cause targets to resize dynamically with the swapchain as well
const svec2 WINDOW_SIZE = {};
const svec2 DEFAULT_SHADOW_MAP_SIZE = {2048, 2048};

struct rtexture_state
{
    VkImageLayout layout{VK_IMAGE_LAYOUT_UNDEFINED};
    VkAccessFlags access{VK_ACCESS_NONE};
    VkPipelineStageFlags stage{VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT};
};

struct rbuffer_state
{
    VkAccessFlags access;
    VkPipelineStageFlags stage;
};

struct rbuffer_target_fif
{
    vkr_buffer buffer;
    rbuffer_state state;
    const vkr_buffer_cfg *cfg;
};

struct rbuffer_target
{
    // Set during build
    small_str name;
    vkr_buffer_cfg cfg{};
    // Filled in during compile
    rbuffer_target_fif frames[VKR_MAX_FIF];
};

struct rtexture_target_fif
{
    vkr_image image;
    VkImageView view;
    rtexture_state state;
    const vkr_image_cfg *cfg;
    const vkr_image_view_cfg *iv_cfg;
};

enum rtarget_texture_flag
{
    RTARGET_TEXTURE_FLAG_RESIZE_WITH_WINDOW = 1,
};

struct rtexture_target
{
    // Set during build
    small_str name;
    u32 flags;
    // We need to store this so we can resize the image
    vkr_image_cfg cfg{};
    vkr_image_view_cfg iv_cfg{};
    rtexture_target_fif frames[VKR_MAX_FIF];
};

struct rresource_target_registry
{
    slot_pool<rbuffer_target> buffers;
    // Sim owned - only touched by create/destroy/find on the sim thread
    hmap<rid, rbuffer_target_handle> buffer_id_map;
    slot_pool<rtexture_target> textures;
    // Sim owned - only touched by create/destroy/find on the sim thread
    hmap<rid, rtexture_target_handle> texture_id_map;
    // Set once at init and never changed - lets the render thread get at the swapchain without the id map
    rtexture_target_handle swapchain;
};

struct rbuffer_target_desc
{
    const char *name;
    rbuffer_target_handle hndl;
    vkr_buffer_cfg cfg{};
};

struct rmaterial_desc
{
    const char *name;
    rmaterial_handle hndl;
    rdraw_dyn_state dstate;
    rdraw_state_override_flags override_mask;
    // Textures or targets the material uses - we know the count its fixed
    const rmaterial_texture_info *textures;
    u32 texture_count;
    // Techniques the material uses
    const rtechnique_handle *techniques;
    u32 technique_count;
    // User data passed to capture ssbo user parameter
    const void *ssbo_sim_user;
};

struct rtexture_desc
{
    const char *name;
    rtexture_handle hndl;
    // Pixel data
    const void *data;
    // For validation basically
    sizet data_size;
    rtexture_meta meta;
};

enum rtarget_texture_type
{
    RTARGET_TEXTURE_TYPE_COLOR,
    RTARGET_TEXTURE_TYPE_DEPTH,
    RTARGET_TEXTURE_TYPE_CUBE_COLOR,
    RTARGET_TEXTURE_TYPE_CUBE_DEPTH
};

struct rtexture_target_desc
{
    const char *name;
    rtexture_target_handle hndl;
    rformat format;
    rtarget_texture_type type;
    svec2 dims;
    u32 flags;
};

#define TEXTURE_TARGET_COLOR_HDR(pname)                                                                                                    \
    {                                                                                                                                      \
        .name = pname,                                                                                                                     \
        .format = RFMT_RGBA16_SFLOAT,                                                                                                      \
        .type = RTARGET_TEXTURE_TYPE_COLOR,                                                                                                \
        .dims = WINDOW_SIZE,                                                                                                               \
        .flags = RTARGET_TEXTURE_FLAG_RESIZE_WITH_WINDOW,                                                                                  \
    }

#define TEXTURE_TARGET_COLOR(pname)                                                                                                        \
    {                                                                                                                                      \
        .name = pname,                                                                                                                     \
        .format = RFMT_RGBA8_SRGB,                                                                                                         \
        .type = RTARGET_TEXTURE_TYPE_COLOR,                                                                                                \
        .dims = WINDOW_SIZE,                                                                                                               \
        .flags = RTARGET_TEXTURE_FLAG_RESIZE_WITH_WINDOW,                                                                                  \
    }

#define TEXTURE_TARGET_DEPTH(pname)                                                                                                        \
    {                                                                                                                                      \
        .name = pname,                                                                                                                     \
        .format = RFMT_D32_SFLOAT,                                                                                                         \
        .type = RTARGET_TEXTURE_TYPE_DEPTH,                                                                                                \
        .dims = WINDOW_SIZE,                                                                                                               \
        .flags = RTARGET_TEXTURE_FLAG_RESIZE_WITH_WINDOW,                                                                                  \
    }

#define TEXTURE_TARGET_SHADOW_MAP(pname)                                                                                                   \
    {                                                                                                                                      \
        .name = pname,                                                                                                                     \
        .format = RFMT_D32_SFLOAT,                                                                                                         \
        .type = RTARGET_TEXTURE_TYPE_DEPTH,                                                                                                \
        .dims = DEFAULT_SHADOW_MAP_SIZE,                                                                                                   \
    }

struct per_view_render_data
{
    mat4 proj;
    mat4 view;
};

struct per_transform_render_data
{
    mat4 cur;
    mat4 prev;
};

struct per_material_render_data
{
    const rmaterial_texture_info *textures;
    u32 texture_count;
};

struct per_pass_render_data
{
    vec2 resolution;
};

struct per_frame_render_data
{
    f64 sim_elapsed;
    f32 sim_dt;
    u32 sim_frame_count;
    f64 render_elapsed;
    f32 render_dt;
    u32 render_frame_count;
};

template<typename T>
using ssbo_fill_block_func = void(void *to_fill, const T &rd, const void *ssbo_user_data);
using ssbo_capture_user_data_func = void(void *ssbo_user_data, const void *ssbo_sim_user);

struct desc_block_buffer
{
    vkr_buffer buffer;
    u32 fif_block_count;
    sizet block_size;
};

template<typename T>
struct ssbo_meta
{
    desc_block_buffer d;
    ssbo_fill_block_func<T> *fill_block_func;
    // Size of the user data block passed to fill_block_func
    sizet user_data_sz;
    ssbo_capture_user_data_func *capture_user_data_func;
};

struct global_descriptor_info
{
    VkDescriptorSetLayout dset_layouts[RDSET_LAYOUT_COUNT];
    // instance/material/frame/draw set have per fif, image has just one desc set - a total of max fif + 1
    VkDescriptorSet main_data[VKR_MAX_FIF];
    VkDescriptorSet images;
    VkPipelineLayout pline_layout;
    VkDescriptorPool pool;

    //////////////////////////////////////////////////////
    // For all buffers, each fif has its own subsection //
    //////////////////////////////////////////////////////
    // Filled every frame with per instance draw call data of the callers choosing
    desc_block_buffer draw_ssbo;
    // Filled every frame with per view data of user's choosing
    ssbo_meta<per_view_render_data> view_ssbo;
    // Filled every frame with per pass data of user's choosing
    ssbo_meta<per_pass_render_data> pass_ssbo;
    // Per frame data
    ssbo_meta<per_frame_render_data> frame_ubo;
    // All transform data
    ssbo_meta<per_transform_render_data> transform_ssbo;
    // All material data
    ssbo_meta<per_material_render_data> material_ssbo;
};

template<class T>
struct ssbo_set_pool
{
    // Slots
    slot_pool<T> items;
    // Each bit represents a single slot
    array<u64> dirty;
    // Each bit represents a single slot for each FIF
    array<u64> settle[VKR_MAX_FIF];
    // One user_data_sz sized block per slot (from this pool's ssbo meta), indexed by handle.si * user_data_sz
    u8 *ssbo_user_data;
};

template<class T>
struct active_set_pool
{
    // Slots
    slot_pool<T> items;
    // Each bit represents a single slot
    array<u64> active;
};

template<typename T>
T *place_slot(active_set_pool<T> *aspool, slot_handle<T> hndl, const T &item = {})
{
    T *result = place_slot(&aspool->items, hndl, item);
    if (result) bitset_set_bit(hndl.sid.si, aspool->active.data);
    return result;
}

template<typename T>
bool clear_slot(active_set_pool<T> *aspool, slot_handle<T> hndl)
{
    bool result = clear_slot(&aspool->items, hndl);
    if (result) bitset_clear_bit(hndl.sid.si, aspool->active.data);
    return result;
}

using rshader_pool = slot_pool<rshader_info>;
using rmaterial_pool = slot_pool<rmaterial_info>;
using rtechnique_pool = slot_pool<rtechnique_info>;
using rmaterial_ssbo_set_pool = ssbo_set_pool<rmaterial_info>;
using rgeometry_pool = slot_pool<rgeom_info>;
using rdrawable_active_set_pool = active_set_pool<rdrawable>;
using rtransform_pool = slot_pool<rtransform>;
using rtransform_ssbo_set_pool = ssbo_set_pool<rtransform>;

struct rproxy_upsert_rtexture_target_event
{
    rtexture_target_handle hndl;
    small_str name;
    rformat format;
    rtarget_texture_type type;
    svec2 dims;
    u32 flags;
};

struct rproxy_upsert_rbuffer_target_event
{
    rbuffer_target_handle hndl;
    small_str name;
    vkr_buffer_cfg cfg;
};

struct rproxy_upsert_rshader_event
{
    rshader_handle hndl;
    small_str name;
    // Modules are created on the sim thread - the render thread only copies these into the pool item
    rshader_stage_info stages[RSHADER_STAGE_TYPE_COUNT]{};
};

struct rproxy_upsert_rtechnique_event
{
    rtechnique_handle hndl;
    rblueprint_handle rbp;
    static_array<rtechnique_pass_desc, MAX_BP_PASS_COUNT> passes;
    small_str name;
};

struct rproxy_upsert_rtexture_event
{
    rtexture_handle hndl;
    vkr_buffer staging_buf;
    small_str name;
};

struct rproxy_upsert_rgeom_event
{
    rgeom_handle hndl;
    small_str name;
    u32 group;
    u32 layout;
    u32 vert_count;
    u32 ind_count;

    static_array<rsubgeom_range, MAX_SUBGEOM_COUNT> subgeom_vert_ind_counts;
    // Enough staging buffers for each vert stream plus index buffer
    static_array<vkr_buffer, VKR_MAX_VERT_BINDINGS + 1> staging_bufs;
    static_array<VkBufferCopy, VKR_MAX_VERT_BINDINGS + 1> regions;
};

struct rproxy_upsert_rmaterial_event
{
    small_str name;
    rmaterial_handle hndl;
    rdraw_dyn_state dstate;
    rdraw_state_override_flags override_mask;
    static_array<rtechnique_handle, MAX_MATERIAL_TECHNIQUE_COUNT> techs;
    static_array<rmaterial_texture_info, MAX_MATERIAL_TEXTURE_COUNT> textures;
    u8 ssbo_user_data[MAX_MATERIAL_SSBO_USER_DATA_SIZE];
};

enum rproxy_destroy_event_type
{
    RPROXY_DESTROY_EVENT_TEXTURE_TARGET,
    RPROXY_DESTROY_EVENT_BUFFER_TARGET,
    RPROXY_DESTROY_EVENT_SHADER,
    RPROXY_DESTROY_EVENT_TECHNIQUE,
    RPROXY_DESTROY_EVENT_TEXTURE,
    RPROXY_DESTROY_EVENT_GEOM,
    RPROXY_DESTROY_EVENT_MATERAL,
};

struct rproxy_destroy_event
{
    rproxy_destroy_event_type type;
    union
    {
        rtexture_target_handle ttar;
        rbuffer_target_handle btar;
        rshader_handle shdr;
        rtechnique_handle tech;
        rtexture_handle tex;
        rgeom_handle geom;
        rmaterial_handle mat;
    };
};

enum rproxy_eventq_type
{
    RPROXY_EVENTQ_FRAME_OPS,
    RPROXY_EVENTQ_UPSERT_RTEX_TARGET,
    RPROXY_EVENTQ_UPSERT_RBUF_TARGET,
    RPROXY_EVENTQ_UPSERT_RSHDR,
    RPROXY_EVENTQ_UPSERT_RTECH,
    RPROXY_EVENTQ_UPSERT_RTEX,
    RPROXY_EVENTQ_UPSERT_RGEOM,
    RPROXY_EVENTQ_UPSERT_RMAT,
    RPROXY_EVENTQ_DESTROY,
};

// One queue per event type - process_frame_proxy_events drains them in a fixed order, and that drain order is
// the order the types get processed in each frame
struct rproxy_event_queues
{
    spsc_queue<u8, MAX_CREATE_EVENTS_PER_FRAME> frame_ops;
    spsc_queue<rproxy_upsert_rtexture_target_event, MAX_TEX_TARGET_UPSERT_EVENTS_PER_FRAME> rtex_target_upsert_q;
    spsc_queue<rproxy_upsert_rbuffer_target_event, MAX_BUF_TARGET_UPSERT_EVENTS_PER_FRAME> rbuf_target_upsert_q;
    spsc_queue<rproxy_upsert_rshader_event, MAX_SHDR_UPSERT_EVENTS_PER_FRAME> rshdr_upsert_q;
    spsc_queue<rproxy_upsert_rtechnique_event, MAX_TECH_UPSERT_EVENTS_PER_FRAME> rtech_upsert_q;
    spsc_queue<rproxy_upsert_rtexture_event, MAX_TEX_UPSERT_EVENTS_PER_FRAME> rtex_upsert_q;
    spsc_queue<rproxy_upsert_rgeom_event, MAX_GEOM_UPSERT_EVENTS_PER_FRAME> rgeom_upsert_q;
    spsc_queue<rproxy_upsert_rmaterial_event, MAX_MAT_UPSERT_EVENTS_PER_FRAME> rmat_upsert_q;
    spsc_queue<rproxy_destroy_event, MAX_DESTROY_EVENTS_PER_FRAME> rdestroy_q;
};

// There is one pending upload list per type and they are recorded in this order, so the order here is the order the
// upload types get recorded in to the frame's command buffer
enum rupload_op_type
{
    RUPLOAD_OP_INVALID = -1,
    RUPLOAD_OP_TEXTURE,
    RUPLOAD_OP_GEOMETRY,
    RUPLOAD_OP_MATERIAL,
    RUPLOAD_OP_TRANSFORM,
    RUPLOAD_OP_TYPE_COUNT
};

struct rupload_texture_op
{
    rtexture_handle tslot;
    vkr_buffer staging_buf;
};

struct rupload_geometry_op
{
    rgeom_handle gslot;
    u32 group;
    u32 layout;
    static_array<vkr_buffer, VKR_MAX_VERT_BINDINGS + 1> staging_bufs;
    static_array<VkBufferCopy, VKR_MAX_VERT_BINDINGS + 1> regions;
};

struct rupload_material_op
{
    rmaterial_handle mslot;
};

struct rupload_op
{
    rupload_op_type type{RUPLOAD_OP_INVALID};
    union
    {
        rupload_texture_op texture;
        rupload_geometry_op geom;
    };
};

enum deferred_free_type
{
    DEFERRED_FREE_TYPE_INVALID,
    DEFERRED_FREE_TYPE_BUFFER,
    DEFERRED_FREE_TYPE_IMAGE,
    DEFERRED_FREE_TYPE_IMAGE_VIEW,
    DEFERRED_FREE_TYPE_PIPELINE,
    DEFERRED_FREE_TYPE_VIRTUAL_ALLOC,
};

// A geometry upload queues one free per staging buffer (one per vert stream plus the index buffer) and a texture
// upload queues one, so a frame's frees are a multiple of that frame's uploads rather than 1:1 with them. Lives
// here rather than render_defs.h because it needs VKR_MAX_VERT_BINDINGS out of the vk context.
inline constexpr u32 MAX_DEFERRED_FREES_PER_FRAME = MAX_UPLOADS_PER_FRAME * (VKR_MAX_VERT_BINDINGS + 1) + MAX_UPLOADS_PER_FRAME +
                                                    VKR_MAX_FIF * MAX_DESTROY_EVENTS_PER_FRAME * MAX_BP_PASS_COUNT;

// A GPU resource that can't be destroyed the moment we are done with it CPU side - the frame that last used it may
// still be executing. Push one of these on to the fif it was recorded in to, and it gets freed in begin_render_frame
// once that fif's fence has come back around (which is VKR_MAX_FIF frames later)
struct deferred_free
{
    deferred_free_type type{DEFERRED_FREE_TYPE_INVALID};
    union
    {
        vkr_buffer buf{};
        vkr_image img;
        VkImageView iv;
        VkPipeline pl;
        struct
        {
            VmaVirtualBlock block;
            VmaVirtualAllocation alloc;
        } valloc;
    };
};

struct rproxy_items
{
    // assets
    rshader_pool shaders;
    rtechnique_pool techniques;
    rmaterial_ssbo_set_pool materials;
    rgeometry_pool geometry;
    rtexture_registry textures;
    rresource_target_registry rtargets{};
    // comps
    rdrawable_active_set_pool drawables;
    rtransform_ssbo_set_pool transforms;
};

struct renderer
{
    // Owned vulkan context and mem arenas used only for vulkan stuff
    vkr_context vk{};
    // This is used for platform thread state (stuff from sim side) within the renderer - set directly from upstream
    mem_arena *pf_arena;
    // Renderer owned arenas
    mem_arena_group arenas;
    
    // Manifest get's its own special linear arena because it has to be sized according to our max instance draw count etc
    mem_arena manifest_flinear;

    // Renderer resources
    // TODO: Implement this for smarter pipeline creation
    rpipeline_cache pline_cache;
    rframebuffer_cache fb_cache;

    // Proxy assets which give sim rhndl
    rproxy_items pitems;

    // Frames in flight
    static_array<frame_context, VKR_MAX_FIF> fifs{};

    // Global descriptor set layouts (used for creating descriptor sets and pipelines)
    global_descriptor_info desc_info{};

    hmap<rid, idx_t> geom_group_id_map{};
    static_array<geom_stream_group, MAX_GEOMETRY_STREAM_GROUP_COUNT> geom_groups;

    // Transient pool for image transfers and such
    VkCommandPool transient_pool;

    // Global texture samplers
    VkSampler samplers[RSAMPLER_TYPE_COUNT];

// ImGUI context
#ifdef USE_IMGUI
    imgui_ctxt imgui{};
#endif

    // Render blueprints
    hmap<rid, rblueprint_handle> blueprint_id_map{};
    slot_pool<rblueprint> blueprints{};

    // Renderer thread idx passed in at config time - used in init and terminate to put those alloc/frees in vk's
    // correct thread storage before the thread has actually started and after it has joined
    u8 thread_idx{0};

    // Sim thread pushes, render thread pops (see process_frame_proxy_events)
    rproxy_event_queues proxy_events{};

    // Each rupload type gets its own array so we don't have to worry about size
    static_array<rupload_op, MAX_UPLOADS_PER_FRAME> pending_uploads[RUPLOAD_OP_TYPE_COUNT];
    static_array<deferred_free, MAX_DEFERRED_FREES_PER_FRAME> deferred_frees[VKR_MAX_FIF];

    // Stored on reset render frame - used in subsequent frame calls to get the current frame
    u32 finished_frames{0};

    // Track time between render frames
    stopwatch sw{};

    // Manifest maximum counts statically initialized at startup. These should be adjusted per game to what they require
    manifest_max_counts mmax;

    // Any flags
    renderer_flags flags;
    svec2 window_pixel_size;

    // We use this as a debounce. We set the deadline to now + WINDOW_RESIZE_DEBOUNCE_NS and won't do another resize
    // within that window
    s64 swapchain_resize_deadline;
};

struct sbuffer_cfg
{
    u32 block_count;
    sizet block_size;
};

struct push_constant_range
{
    u32 offset;
    u32 size;
    rshader_stage_flags stages;
};

template<typename T>
struct ssbo_cfg
{
    // Size of each SSBO block
    sizet block_sz;

    // Function called on render thread to fill the SSBO block of block_sz
    ssbo_fill_block_func<T> *fill_block_func;

    // User data passed to fill_block_func. The render thread can't touch sim memory, so the sim side pointer
    // (ssbo_sim_user) is never passed to fill_block_func directly. Instead the renderer owns a block of user_data_sz
    // bytes per item, and capture_user_data_func is called on the sim thread to copy whatever is needed from
    // ssbo_sim_user (second param) in to that block (first param). Leave both zero/null if no user data is needed.
    sizet user_data_sz;
    ssbo_capture_user_data_func *capture_user_data_func;
};

struct rpipeline_layout_cfg
{
    ssbo_cfg<per_view_render_data> view;
    ssbo_cfg<per_pass_render_data> pass;
    ssbo_cfg<per_frame_render_data> frame;
    ssbo_cfg<per_transform_render_data> transform;
    ssbo_cfg<per_material_render_data> material;
    u32 push_const_range_count;
    const push_constant_range *push_const_ranges;
};

struct rproxy_asset_max_counts
{
    u32 shaders;
    u32 techniques;
    u32 materials;
    u32 geometries;
    u32 drawables;
    u32 transforms;
};

struct renderer_cfg
{
    void *win_hndl;
    mem_arena *platform;
    mem_arena_group_sizes arena_sizes;
    // We must have total_vk_thread_cnt entrees specified
    const vkr_arenas_cfg *vk_thread_arena_sizes;
    // Total thread count of all threads that make vulkan calls
    u8 total_vk_thread_cnt;
    // Renderer thread idx 
    u8 thread_idx{0};
    // How many extra render threads does the renderer get
    u8 ex_rndr_threads{0};
    // Swapchain present mode preference - see vkr_cfg::vsync for the fallback order
    b8 vsync{true};

    rpipeline_layout_cfg desc;
    rproxy_asset_max_counts acounts;
    manifest_max_counts mcounts;
    u32 texture_pool_count;
    // We need to pass this in so that the platform and renderer start at the same time basis which is required for
    // interpolation to work correctly
    const stopwatch *pf_sw;
    const rtexture_pool_cfg *texture_pool_cfgs;
};

constexpr sizet calculate_render_job_needed_capacity(u32 draw_call_count, sizet draw_ssbo_block_size)
{
    // draw call data + sorted index + instanced index for each draw call plus alloc headers and alignment padding for these 3 array allocs
    return draw_call_count * (sizeof(mdraw_call) + sizeof(idx_t) + sizeof(idx_t)) + (sizeof(alloc_header) + SIMD_MIN_ALIGNMENT) * 3;
}

constexpr sizet calculate_manifest_approximate_needed_capacity(const manifest_max_counts &max_counts, sizet draw_ssbo_block_sz)
{
    sizet pass_sz = max_counts.passes * sizeof(mpass);
    sizet view_sz = max_counts.views * sizeof(mview);
    sizet job_sz = max_counts.render_jobs * calculate_render_job_needed_capacity(max_counts.draw_calls_per_job, draw_ssbo_block_sz);
    sizet buffer_targets = max_counts.buffer_targets * sizeof(rbuffer_target);
    sizet texture_targets = max_counts.texture_targets * sizeof(rtexture_target);
    return sizeof(rmanifest) + pass_sz + view_sz + job_sz + buffer_targets + texture_targets;
}

rformat get_swapchain_format(renderer *rnd);
idx_t push_geometry_stream_group(renderer *rndr, const geometry_stream_group_desc &desc);
idx_t find_geometry_stream_group(renderer *rndr, rid group_id);

// Geometry group desc builder
geometry_vert_layout_desc *push_geometry_layout(geometry_stream_group_desc *desc, u32 layout_max_vert_count);
vert_stream_desc *push_geometry_stream(geometry_vert_layout_desc *vert_layout, const char *dbg_name);
void push_geometry_attribute(vert_stream_desc *stream, const vert_attrib_desc &att_desc);

template<typename T>
void push_geometry_attribute(vert_stream_desc *stream, u32 shader_location)
{
    push_geometry_attribute(stream, {.shader_location = shader_location, .fmt = get_rformat_for_type<T>()});
}

template<typename T>
void push_geometry_attribute(vert_stream_desc *stream, u32 shader_location, bool normalize_in_shader)
{
    push_geometry_attribute(stream, {.shader_location = shader_location, .fmt = get_rformat_for_type<T>(normalize_in_shader)});
}

template<typename T>
void *capture_ssbo_user_data(void *dst_block, sizet dst_block_sz, const ssbo_meta<T> &meta, const void *ssbo_sim_user)
{
    if (meta.user_data_sz == 0) return nullptr;
    asrt(meta.user_data_sz <= dst_block_sz);
    asrt(meta.capture_user_data_func);
    meta.capture_user_data_func(dst_block, ssbo_sim_user);
    return dst_block;
}

// These should be called from the sim thread, they create an event that is consumed on the render thread
rtechnique_handle upsert_rtechnique(renderer *rndr, const rtechnique_desc &tdesc);
rtexture_handle upsert_rtexture(renderer *rndr, const rtexture_desc &ctinfo);
rgeom_handle upsert_rgeometry(renderer *rndr, const rgeom_desc &ci);
rshader_handle upsert_rshader(renderer *rndr, const rshader_desc &sdr_info);
rtexture_target_handle upsert_rtexture_target(renderer *rndr, const rtexture_target_desc &ci);
rbuffer_target_handle upsert_rbuffer_target(renderer *rndr, const rbuffer_target_desc &ci);
rmaterial_handle upsert_rmaterial(renderer *rndr, const rmaterial_desc &md);
// These just give out the handle - the slot is placed and data set in the snapshot
rdrawable_handle create_rdrawable(renderer *rndr);
rtransform_handle create_rtransform(renderer *rndr);

// Assets
bool destroy_rtechnique(renderer *rndr, const rtechnique_handle &hndl);
bool destroy_rtexture(renderer *rndr, const rtexture_handle &hndl);
bool destroy_rgeom(renderer *rndr, const rgeom_handle &hndl);
bool destroy_rshader(renderer *rndr, const rshader_handle &hndl);
bool destroy_rtexture_target(renderer *rndr, const rtexture_target_handle &hndl);
bool destroy_rbuffer_target(renderer *rndr, const rbuffer_target_handle &hndl);
bool destroy_rmaterial(renderer *rndr, const rmaterial_handle &hndl);
// Comps
bool destroy_rdrawable(renderer *rndr, const rdrawable_handle &hndl);
bool destroy_rtransform(renderer *rndr, const rtransform_handle &hndl);

template<typename T>
void *get_ssbo_user_data_block(ssbo_set_pool<T> *aset, idx_t slot, sizet user_data_sz)
{
    return aset->ssbo_user_data ? &aset->ssbo_user_data[slot * user_data_sz] : nullptr;
}

// These should be called from the sim thread only - the id maps are updated by the create/destroy calls above, so a
// target is findable as soon as it is created
rtexture_target_handle find_rtexture_target(renderer *rndr, rid id);
rbuffer_target_handle find_rbuffer_target(renderer *rndr, rid id);

// These should be called from the render thread only
rtexture_target *get_rtexture_target(renderer *rndr, rtexture_target_handle hndl);
rbuffer_target *get_rbuffer_target(renderer *rndr, rbuffer_target_handle hndl);
// Records any textures staged since the last frame in to cmd_buf, and queues their staging buffers for a deferred
// free on fif. cmd_buf must already be open, and this must be recorded before any pass that samples those textures.
void record_pending_uploads(renderer *rndr, VkCommandBuffer cmd_buf, idx_t fif);
// Waits on the FIF fence, acquires the swapchain image and preps the frame's pools/arenas. Returns the frame in
// flight index to build the manifest with, or INVALID_U8_IDX when the swapchain went out of date (skip the frame).
u8 begin_render_frame(renderer *rndr);
// Records the manifest, then submits and presents the frame.
bool end_render_frame(rmanifest *m);

// These are called before thread creation
#if USE_IMGUI
// content_scale should be get_window_content_scale - imgui works in window coords and the backend applies pixel density
void init_imgui(renderer *rndr, const rbp_pass &pass, void *window, f32 content_scale);
// Reset the imgui style and scale it and the fonts by content_scale. Call on the thread that owns the imgui context
// (platform), between frames, whenever the window display scale changes.
void set_imgui_scale(f32 content_scale);
void terminate_imgui(renderer *rndr);
#endif

bool init_renderer(renderer *rndr, const renderer_cfg &p);
void terminate_renderer(renderer *rndr);

} // namespace nslib
