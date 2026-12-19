#include "assets/asset_cache.h"
#include "json_archive.h"
#include "platform.h"
#include "renderer.h"
#include "input_mapping.h"
#include "sim_region.h"
#include "comps/camera.h"
#include "basic_types.h"
#include "engine_rendering.h"
#include "render_manifest.h"
#include "render_thread.h"
#include "render_shader_data.h"
#include "vkr_texture_pool.h" // IWYU pragma: export
#ifdef USE_IMGUI
    #include "third_party/imgui/imgui.h"
#endif

using namespace nslib;

intern constexpr const char *FWD_PBR_RBP = "fwd-pbr";
intern const rid FWD_PBR_RBP_ID = make_rid(FWD_PBR_RBP);

intern constexpr const char *MAIN_PASS_DEPTH_NAME = "main-pass-depth";
intern const rid MAIN_PASS_DEPTH_ID = make_rid(MAIN_PASS_DEPTH_NAME);

intern constexpr const char *MAIN_PASS_NAME = "main-pass";
intern const rid MAIN_PASS_ID = make_rid(MAIN_PASS_NAME);

intern constexpr const char *IMGUI_PASS_NAME = "imgui-pass";
intern const rid IMGUI_PASS_ID = make_rid(IMGUI_PASS_NAME);

intern const rid MAIN_GEOMETRY_DRAW_FUNC_ID = make_rid("draw-geometry");
#ifdef USE_IMGUI
intern const rid IMGUI_DRAW_FUNC_ID = make_rid("draw-imgui");
#endif

intern constexpr const char *DIFFUSE_TECH = "fwd-diffuse";

constexpr u8 RENDER_THREAD_IDX = 1;
constexpr render_thread_mode CURRENT_THREAD_MODE = nslib::RENDER_THREAD_MODE_INLINE;

constexpr f64 MAX_CATCHUP_FRAMES = 4;
constexpr s64 REFRESH_60HZ = 16666667;
constexpr s64 FIXED_STEP_NS = 16666667;
constexpr f64 FIXED_DT = NSEC_TO_SEC(FIXED_STEP_NS); // only for simulate()
constexpr s64 MAX_CATCHUP_NS = FIXED_STEP_NS * MAX_CATCHUP_FRAMES;

// Default texture pool configs
const rtexture_pool_cfg TPOOL_CFGS[] = {
    {
        .tmeta{
            .fmt = RFMT_RGBA8_SRGB,
            .dims{511, 511},
            .mip_levels = 1,
            .flags = RTEXTURE_FLAG_NONE,
        },
        .pool_name = "dport_pool",
        .slot_count = 1,
    },
    {
        .tmeta{
            .fmt = RFMT_RGBA8_SRGB,
            .dims{600, 600},
            .mip_levels = 1,
            .flags = RTEXTURE_FLAG_NONE,
        },
        .pool_name = "mport_pool",
        .slot_count = 1,
    },
};

constexpr u32 MAX_INSTANCES = 500;

const rpipeline_layout_cfg PL_LAYOUT_CFG{
    .view{
        .block_sz = sizeof(view_ssbo_data),
        .fill_block_func = fill_view_ssbo_block,
    },
    .pass{
        .block_sz = sizeof(pass_ssbo_data),
        .fill_block_func = fill_pass_ssbo_block,
    },
    .frame{
        .block_sz = sizeof(frame_ubo_data),
        .fill_block_func = fill_frame_ubo_block,
    },
    .transform{
        .block_sz = sizeof(transform_ssbo_data),
        .fill_block_func = fill_transform_ssbo_block,
    },
    .material{
        .block_sz = sizeof(material_ssbo_data),
        .fill_block_func = fill_material_ssbo_block,
        .user_data_sz = sizeof(material_ssbo_user_data),
        .capture_user_data_func = capture_material_ssbo_user_data,
    },
    .push_const_range_count = 0,
    .push_const_ranges = nullptr,
};

const manifest_max_counts MANIFEST_MAX_COUNTS{
    .passes = 10,
    .views = 10,
    .render_jobs = 10,
    .draw_calls_per_job = MAX_INSTANCES * 8,
    .texture_targets = 10,
    .buffer_targets = 10,
};

const rproxy_asset_max_counts RASSET_MAX_COUNTS{
    .shaders = 10,
    .techniques = 10,
    .materials = 10,
    .geometries = 10,
    .drawables = MAX_INSTANCES,
    .transforms = MAX_INSTANCES + 10,
};

const vkr_arenas_cfg VK_THREAD_PIPELINED_ARENA_SIZES[] = {
    // Platform (staging buffers, etc) for multithreaded mode only
    {.persistant_sz = 50 * MB_SIZE, .command_sz = 2 * MB_SIZE},
    // Main rendering for both inline and multithreaded modes
    {.persistant_sz = 200 * MB_SIZE, .command_sz = 2 * MB_SIZE},
};

const vkr_arenas_cfg VK_THREAD_INLINE_ARENA_SIZES[] = {
    // Main rendering for both inline and multithreaded modes
    {.persistant_sz = 200 * MB_SIZE, .command_sz = 2 * MB_SIZE},
};

constexpr const vkr_arenas_cfg *VK_THREAD_ARENA_SIZES =
    CURRENT_THREAD_MODE != RENDER_THREAD_MODE_INLINE ? VK_THREAD_PIPELINED_ARENA_SIZES : VK_THREAD_INLINE_ARENA_SIZES;

constexpr const u8 TOT_VK_THREAD_COUNT =
    CURRENT_THREAD_MODE != RENDER_THREAD_MODE_INLINE ? ARR_SIZE(VK_THREAD_PIPELINED_ARENA_SIZES) : ARR_SIZE(VK_THREAD_INLINE_ARENA_SIZES);

const renderer_cfg RNDR_CFG{
    .arena_sizes{
        .free_list = 200 * MB_SIZE,
        .stack = 10 * MB_SIZE,
        .scratch_flinear = 5 * MB_SIZE,
    },
    .vk_thread_arena_sizes = VK_THREAD_ARENA_SIZES,
    .total_vk_thread_cnt = TOT_VK_THREAD_COUNT,
    .desc{PL_LAYOUT_CFG},
    .acounts{RASSET_MAX_COUNTS},
    .mcounts{MANIFEST_MAX_COUNTS},
    .texture_pool_count = ARR_SIZE(TPOOL_CFGS),
    .texture_pool_cfgs = TPOOL_CFGS,
};

struct rdev_app_ctxt
{
    renderer rndr;
    render_thread rt;
    sim_region rgn;
    asset_cache cg;
    render_job_cb_hmap rjob_cbs;
    array<scene_viewport> viewports;

    s64 accum_ns;
    s64 step_anchor_ns;
    u32 step_count{1};

    material_handle default_mat;

    rid daniel_mat;
    rid maria_mat;

    input_keymap movement_km;
    input_keymap global_km;
    input_keymap_stack stack;

    u32 main_geom_stream_gp;

    u32 cam_id;
    vec2 mpos;
    svec2 movement;

    u32 cube_1;
    u32 plane_1;
};

intern void init_render_draw_funcs(render_job_cb_hmap *rjobs, mem_arena *arena)
{
    hmap_init(rjobs, arena);
    asrt(hmap_insert(rjobs, MAIN_GEOMETRY_DRAW_FUNC_ID, {.render_func = draw_geometry}));
#ifdef USE_IMGUI
    asrt(hmap_insert(rjobs, IMGUI_DRAW_FUNC_ID, {.render_func = draw_imgui}));
#endif
}

intern void terminate_render_draw_funcs(render_job_cb_hmap *rjobs)
{
    hmap_terminate(rjobs);
}

intern void setup_viewports(array<scene_viewport> *vps, mem_arena *arena, ent_id editor_cam)
{
    arr_init(vps, arena);

    // Create main viewport first
    auto vp = arr_push_back(vps, {});
    vp->bp = FWD_PBR_RBP_ID;
    vp->camera = editor_cam;
    vp->passes.size = 1;
    auto cur_p = &vp->passes[0];
    cur_p->bp_pass = MAIN_PASS_ID;
    cur_p->draw_cb = MAIN_GEOMETRY_DRAW_FUNC_ID;

    cur_p->targets.size = 2;
    cur_p->targets[0].type = VIEW_TARGET_TYPE_TEXTURE;
    cur_p->targets[0].target_id = SWAPCHAIN_ID;
    cur_p->targets[0].clear_val.color = {0.0f, 1.0f, 0.0f, 1.0f};
    cur_p->targets[1].type = VIEW_TARGET_TYPE_TEXTURE;
    cur_p->targets[1].target_id = MAIN_PASS_DEPTH_ID;
    cur_p->targets[1].clear_val.depth = DEFAULT_DEPTH_CLEAR;
    cur_p->targets[1].clear_val.stencil = DEFAULT_STENCIL_CLEAR;

#ifdef USE_IMGUI
    ++vp->passes.size;
    cur_p = &vp->passes[1];
    cur_p->bp_pass = IMGUI_PASS_ID;
    cur_p->draw_cb = IMGUI_DRAW_FUNC_ID;
    cur_p->targets.size = 1;
    cur_p->targets[0].type = VIEW_TARGET_TYPE_TEXTURE;
    cur_p->targets[0].target_id = SWAPCHAIN_ID;
    // No need to worry about clear_val here - imguid is READ | WRITE and no CLEAR
#endif
}

intern void teardown_viewports(array<scene_viewport> *vps)
{
    arr_terminate(vps);
}

intern void setup_camera_controller(platform_ctxt *ctxt, rdev_app_ctxt *app)
{
    // TODO need a more robust way besides a void* for sending some data with input events.. maybe
    // Create camera
    auto sz = get_window_pixel_size(ctxt->win_hndl);
    auto cam = add_entity(&app->rgn, "Editor_Cam");
    auto cam_tbl = get_camera_tbl(cam->cdb);
    auto tf_tbl = get_transform_tbl(cam->cdb);
    idx_t cam_comp = add_camera(cam_tbl, cam->id);
    idx_t cam_tcomp = add_transform(tf_tbl, cam->id);

    set_camera_fov(cam_tbl, cam_comp, 90.0f, nslib::CAMERA_FOV_TYPE_HORIZONTAL);
    set_camera_near_far(cam_tbl, cam_comp, {0.1f, 1000.0f});
    set_camera_aspect(cam_tbl, cam_comp, 1000.0f / 800.0f);
    // set_camera_proj_type(cam_tbl, cam_comp, CAMERA_PROJ_TYPE_ORTHO);

    auto cam_view = math::inverse(math::look_at(vec3{0.0f, 10.0f, -5.0f}, vec3{0.0f}, vec3{0.0f, 1.0f, 0.0f}));
    update_transform_orientation(tf_tbl, cam_tcomp, math::orientation(cam_view));
    update_transform_scale(tf_tbl, cam_tcomp, math::scaling_vec(cam_view));
    update_transform_pos(tf_tbl, cam_tcomp, math::translation_vec(cam_view));
    app->cam_id = cam->id;

    // Add our input trigger functions
    auto cam_turn_func = [](const input_trigger &t, void *data) {
        auto app = (rdev_app_ctxt *)data;
        auto cam_ent = get_entity(&app->rgn, app->cam_id);
        auto tf_tbl = get_transform_tbl(cam_ent->cdb);
        idx_t camt_idx = find_transform(*cam_ent);
        auto camt = get_transform(tf_tbl, camt_idx);

        auto delta = t.ev->mmotion.norm_delta;

        vec3 right = math::right_vec(camt->world.orientation);
        f32 factor = 4;
        vec4 horizontal = {right, -(f32)delta.y * factor};
        vec4 vertical = {{0, 0, 1}, (f32)delta.x * factor};
        update_transform_orientation(tf_tbl, camt_idx, math::orientation(vertical) * math::orientation(horizontal) * camt->world.orientation);
    };

    auto move_forward_action = [](const input_trigger &t, void *data) {
        auto app = (rdev_app_ctxt *)data;
        auto cam_tbl = get_camera_tbl(&app->rgn.cdb);
        auto cam = get_camera(cam_tbl, find_camera(*cam_tbl, app->cam_id));
        f32 amnt = (t.ev->key.action - 1) * -2 + 1;
        (cam->ptype != CAMERA_PROJ_TYPE_ORTHO) ? app->movement.y += amnt : app->movement.y -= amnt;
    };
    auto move_back_action = [](const input_trigger &t, void *data) {
        auto app = (rdev_app_ctxt *)data;
        auto cam_tbl = get_camera_tbl(&app->rgn.cdb);
        auto cam = get_camera(cam_tbl, find_camera(*cam_tbl, app->cam_id));
        f32 amnt = (t.ev->key.action - 1) * -2 + 1;
        (cam->ptype != CAMERA_PROJ_TYPE_ORTHO) ? app->movement.y -= amnt : app->movement.y += amnt;
    };
    auto move_right_action = [](const input_trigger &t, void *data) {
        auto app = (rdev_app_ctxt *)data;
        app->movement.x += (t.ev->key.action - 1) * (-2) + 1;
    };
    auto move_left_action = [](const input_trigger &t, void *data) {
        auto app = (rdev_app_ctxt *)data;
        app->movement.x -= (t.ev->key.action - 1) * (-2) + 1;
    };

    auto ortho_zoom_action = [](const input_trigger &t, void *data) {
        auto app = (rdev_app_ctxt *)data;
        auto cam_tbl = get_camera_tbl(&app->rgn.cdb);
        idx_t cam_idx = find_camera(*cam_tbl, app->cam_id);
        auto cam = get_camera(cam_tbl, cam_idx);
        if (cam->ptype != CAMERA_PROJ_TYPE_ORTHO) return;
        set_camera_fov(cam_tbl, cam_idx, cam->fov * (1.0f - t.ev->mwheel.delta.y * 0.1f));
    };

    set_input_trigger(&app->stack, "cam-turn", {cam_turn_func, app});
    set_input_trigger(&app->stack, "move-forward", {move_forward_action, app});
    set_input_trigger(&app->stack, "move-back", {move_back_action, app});
    set_input_trigger(&app->stack, "move-right", {move_right_action, app});
    set_input_trigger(&app->stack, "move-left", {move_left_action, app});
    set_input_trigger(&app->stack, "ortho-zoom", {ortho_zoom_action, app});

    set_keymap_entry(&app->global_km, KMCODE_MMOTION, 0, MBUTTON_MASK_MIDDLE, {make_rid("cam-turn")});
    set_keymap_entry(&app->global_km, KMCODE_MWHEEL, 0, 0, {make_rid("ortho-zoom")});
    set_keymap_entry(&app->movement_km, KMCODE_KEY_W, 0, 0, {make_rid("move-forward"), INPUT_ACTION_PRESS | INPUT_ACTION_RELEASE});
    set_keymap_entry(&app->movement_km, KMCODE_KEY_S, 0, 0, {make_rid("move-back"), INPUT_ACTION_PRESS | INPUT_ACTION_RELEASE});
    set_keymap_entry(&app->movement_km, KMCODE_KEY_D, 0, 0, {make_rid("move-right"), INPUT_ACTION_PRESS | INPUT_ACTION_RELEASE});
    set_keymap_entry(&app->movement_km, KMCODE_KEY_A, 0, 0, {make_rid("move-left"), INPUT_ACTION_PRESS | INPUT_ACTION_RELEASE});

    // Make our movement keymap not care about any modifiers at all - we always move no matter what
    app->movement_km.kmod_mask = KEYMOD_NONE;
    app->movement_km.mbutton_mask = MBUTTON_MASK_NONE;
}

intern void create_entity_grid(sim_region *region, const geometry &cube_geom, const geometry &rect_geom, rdev_app_ctxt *app)
{
    // Create a grid of entities with odd ones being cubes and even being rectangles
    int len = 5, width = 5, height = 5;
    auto ent_offset = add_entities(region, len * width * height);

    auto tf_tbl = get_transform_tbl(&region->cdb);
    auto sm_tbl = get_static_mesh_tbl(&region->cdb);
    for (sizet zind = 0; zind < height; ++zind) {
        for (sizet yind = 0; yind < len; ++yind) {
            for (sizet xind = 0; xind < width; ++xind) {
                sizet ent_ind = zind * (width * len) + yind * width + xind + ent_offset;
                auto ent = &region->ents[ent_ind];
                idx_t tfcomp = add_transform(tf_tbl, ent->id);
                auto sc = get_static_mesh(sm_tbl, add_static_mesh(sm_tbl, ent->id));
                if (xind % 2) {
                    sc->geom_id = cube_geom.id;
                    arr_emplace_back(&sc->mat_mapping, app->daniel_mat, 0);
                    ent->name = to_str("cube-%d", ent_ind);
                }
                else {
                    sc->geom_id = rect_geom.id;
                    arr_emplace_back(&sc->mat_mapping, app->maria_mat, 0);
                    ent->name = to_str("rect-%d", ent_ind);
                }
                update_transform_pos(tf_tbl, tfcomp, vec3{xind * 2.0f, yind * 2.0f, zind * 2.0f});
            }
        }
    }
}

intern rblueprint_ref build_and_compile_render_blueprint(renderer *rndr)
{
    // First, create the needed target resources
    auto rbp = create_render_blueprint(rndr, FWD_PBR_RBP);

    auto pass_id = add_rbp_pass(rbp.item,
                                {
                                    .name = MAIN_PASS_NAME,
                                    .type = PASS_TYPE_GRAPHICS,
                                    .use_subpass_bookends = true,
                                    .geom_streams_group = MAIN_GEOM_STREAM_GP_ID,
                                });

    auto imgui_pass_id = add_rbp_pass(rbp.item,
                                      {
                                          .name = IMGUI_PASS_NAME,
                                          .type = PASS_TYPE_GRAPHICS,
                                          .use_subpass_bookends = true,
                                      });

    // Main geometry pass
    idx_t col_slot_ind = add_rbp_resource_slot(
        rbp.item, pass_id, {.name = "color", .format = get_swapchain_format(rndr), .usage = RBP_RES_USAGE_COLOR_ATTACHMENT});
    idx_t depth_slot_ind =
        add_rbp_resource_slot(rbp.item, pass_id, {.name = "depth", .format = RFMT_D32_SFLOAT, .usage = RBP_RES_USAGE_DEPTH_ATTACHMENT});

    add_rbp_resource_requirement(rbp.item,
                                 pass_id,
                                 {
                                     .slot_ind = col_slot_ind,
                                     .access_mask = RESOURCE_REQUIREMENT_ACCESS_WRITE | RESOURCE_REQUIREMENT_ACCESS_CLEAR,
                                     .visibility = RSHADER_STAGE_FRAGMENT_BIT,
                                 });

    add_rbp_resource_requirement(rbp.item,
                                 pass_id,
                                 {
                                     .slot_ind = depth_slot_ind,
                                     .access_mask = RESOURCE_REQUIREMENT_ACCESS_WRITE | RESOURCE_REQUIREMENT_ACCESS_CLEAR,
                                     .visibility = RSHADER_STAGE_FRAGMENT_BIT,
                                 });

    // I'm gui will double as the place we render UI and the place where our layout conversion happens - no depth buffer
    // needed for imgui
    idx_t imgui_col_slot_ind = add_rbp_resource_slot(
        rbp.item, imgui_pass_id, {.name = "color", .format = get_swapchain_format(rndr), .usage = RBP_RES_USAGE_COLOR_ATTACHMENT});

    add_rbp_resource_requirement(rbp.item,
                                 imgui_pass_id,
                                 {
                                     .slot_ind = imgui_col_slot_ind,
                                     .access_mask = RESOURCE_REQUIREMENT_ACCESS_WRITE | RESOURCE_REQUIREMENT_ACCESS_READ,
                                     .visibility = RSHADER_STAGE_FRAGMENT_BIT,
                                     .option_mask = RESOURCE_REQUIREMENT_OPTION_PRESENT_KHR,
                                 });

    dlog("Blueprint: %s", ls(to_json(*rbp.item)));
    compile_render_blueprint(rndr, rbp.item);
    return rbp;
}

intern void create_geometry(geometry_pool *geom_pool, geometry **rect, geometry **cube)
{
    auto cube_geom = create_asset(geom_pool, "cube");
    auto rect_geom = create_asset(geom_pool, "rect");
    make_unit_rect(rect_geom.item);
    make_unit_cube(cube_geom.item);
    *rect = rect_geom.item;
    *cube = cube_geom.item;
}

intern void create_textures(texture_pool *tex_pool)
{
    auto daniel_face = create_asset(tex_pool, "daniel-face");
    auto maria_face = create_asset(tex_pool, "maria-face");
    cstr err = load_texture(maria_face.item, "import/maria.png");
    if (err) {
        wlog("Couldn't load texture %s: %s", ls(maria_face.item->name), err);
    }
    err = load_texture(daniel_face.item, "import/daniel.png");
    if (err) {
        wlog("Couldn't load texture %s: %s", ls(daniel_face.item->name), err);
    }
}

intern technique_item_ref create_diffuse_technique(shader_pool *spool, technique_pool *tpool)
{
    auto shdr = create_asset(spool, "fwd-diffuse");
    const char *path = "data/shaders/fwd-diffuse";
    const char *err = load_shader(shdr.item, path);
    if (err) {
        wlog("Failed to load shader at %s: %s", path, err);
    }

    auto tech = create_asset(tpool, DIFFUSE_TECH);
    tech.item->bpid = FWD_PBR_RBP_ID;

    // All default states are good here
    technique_pass p{};
    p.shader = shdr.item->id;
    p.bp_pass = MAIN_PASS_ID;
    p.bp_subpass = 0;
    p.gsg_layout = 0;
    arr_push_back(&tech.item->passes, p);
    return tech;
}

intern void create_materials(material_pool *mat_pool, technique *tech, texture_pool *tex_pool, rdev_app_ctxt *app)
{
    material_item_ref default_mat = create_asset(mat_pool, "default");
    default_mat.item->col = {1, 0, 0, 1};
    default_mat.item->flags |= make_flag<u64>(MATERIAL_USE_COLOR_BIT);
    // Disable all culling
    default_mat.item->overrides.rmask = 0;
    default_mat.item->override_mask |= RASTER_OVERRIDE_STATE_CULLING;
    arr_emplace_back(&default_mat.item->techniques, tech->id);
    app->default_mat = default_mat.hndl;

    material_item_ref daniel_mat = create_asset(mat_pool, "daniel");
    // Disable all culling
    daniel_mat.item->overrides.rmask = 0;
    daniel_mat.item->override_mask |= RASTER_OVERRIDE_STATE_CULLING;
    daniel_mat.item->textures[MAT_SAMPLER_SLOT_ALBEDO].id = find_asset(tex_pool, "daniel-face").item->id;
    arr_emplace_back(&daniel_mat.item->techniques, tech->id);
    app->daniel_mat = daniel_mat.item->id;

    material_item_ref maria_mat = create_asset(mat_pool, "maria");
    // Disable all culling
    maria_mat.item->overrides.rmask = 0;
    maria_mat.item->override_mask |= RASTER_OVERRIDE_STATE_CULLING;
    maria_mat.item->textures[MAT_SAMPLER_SLOT_ALBEDO].id = find_asset(tex_pool, "maria-face").item->id;
    arr_emplace_back(&maria_mat.item->techniques, tech->id);
    app->maria_mat = maria_mat.item->id;
}

// Runs on the render thread. Reads live sim state through app, which is only safe because
// LOCKSTEP has the sim blocked in submit_render_frame for the duration of this call.
intern void rdev_build_manifest(rmanifest *m, const sim_snapshot &ss, const platform_snapshot &pf_ss, void *)
{
    build_manifest(m, ss, pf_ss);
}

intern void rdev_apply_sim_snapshot(renderer *r, const sim_snapshot &ss, void *)
{
    apply_sim_snapshot(r, ss);
}

intern void rdev_apply_platform_snapshot(renderer *r, const platform_snapshot &ss, void *)
{
    apply_platform_snapshot(r, ss);
}

intern b8 init_rdev(platform_ctxt *ctxt, rdev_app_ctxt *app)
{
    // Create asset caches
    init_asset_cache_default_types(
        &app->cg,
        "asset-cache",
        {.free_list = current_thread_free_list(), .frame_linear = current_thread_scratch_flinear(), .stack = current_thread_stack()});

    // Get refs to each cache
    auto geom_pool = get_geometry_pool(&app->cg);
    auto tex_pool = get_texture_pool(&app->cg);
    auto shdr_pool = get_shader_pool(&app->cg);
    auto tech_pool = get_technique_pool(&app->cg);
    auto mat_pool = get_material_pool(&app->cg);

    // Create some default assets
    geometry *rect, *cube;
    create_geometry(geom_pool, &rect, &cube);
    create_textures(tex_pool);
    technique_item_ref diff_tech = create_diffuse_technique(shdr_pool, tech_pool);
    create_materials(mat_pool, diff_tech.item, tex_pool, app);

    // Create our sim region aka scene and its comp tables
    init_sim_region(&app->rgn, current_thread_free_list());
    add_static_mesh_tbl(&app->rgn.cdb);
    add_camera_tbl(&app->rgn.cdb, 64);
    add_transform_tbl(&app->rgn.cdb, 5000);

    // Create basic grid scene
    create_entity_grid(&app->rgn, *cube, *rect, app);

    // Create input map
    init_keymap_stack(&app->stack, &ctxt->arenas.free_list);
    init_keymap(&app->movement_km, "movement", &ctxt->arenas.free_list);
    init_keymap(&app->global_km, "global", &ctxt->arenas.free_list);
    push_keymap(&app->stack, &app->movement_km);
    push_keymap(&app->stack, &app->global_km);

    // Create and setup input for camera
    setup_camera_controller(ctxt, app);

    // Default draw functions
    init_render_draw_funcs(&app->rjob_cbs, &ctxt->arenas.free_list);

    // Default viewports
    setup_viewports(&app->viewports, &ctxt->arenas.free_list, app->cam_id);

    // Init renderer
    renderer_cfg p{RNDR_CFG};
    p.win_hndl = ctxt->win_hndl;
    p.platform = &ctxt->arenas.free_list;
    p.pf_sw = &ctxt->sw;
    p.thread_idx = CURRENT_THREAD_MODE == RENDER_THREAD_MODE_INLINE ? PLATFORM_THREAD_IDX : RENDER_THREAD_IDX;
    p.ex_rndr_threads = 0;
    if (!init_renderer(&app->rndr, p)) return false;

    // Create our render blueprint
    auto rbp = build_and_compile_render_blueprint(&app->rndr);

#ifdef USE_IMGUI
    // Initialize ImGui - it needs a render pass
    auto pass_id = find_rbp_pass(rbp.item, IMGUI_PASS_ID);
    init_imgui(&app->rndr, rbp.item->passes[pass_id], p.win_hndl, get_window_content_scale(p.win_hndl));
#endif

    // Create depth render target
    upsert_rtexture_target(&app->rndr, TEXTURE_TARGET_DEPTH(MAIN_PASS_DEPTH_NAME));

    // Create our geometry stream group - only one is needed for now
    app->main_geom_stream_gp = setup_geometry_stream_group(&app->rndr);

    // Last thing in init: past here the render thread is live and the blueprint set is frozen.
    render_thread_cfg rt_cfg{};
    rt_cfg.rndr = &app->rndr;
    rt_cfg.mode = CURRENT_THREAD_MODE;
    rt_cfg.sim_snapshot_arena_size = 2 * MB_SIZE;
    rt_cfg.platform_snapshot_arena_size = 20 * KB_SIZE;
    rt_cfg.fixed_timestep_ns = FIXED_STEP_NS;
    rt_cfg.build = rdev_build_manifest;
    rt_cfg.build_user = app;
    rt_cfg.apply_sim_ss = rdev_apply_sim_snapshot;
    rt_cfg.apply_sim_ss_user = app;
    rt_cfg.apply_pf_ss = rdev_apply_platform_snapshot;
    rt_cfg.apply_pf_ss_user = app;
    if (!init_render_thread(&app->rt, &ctxt->arenas.free_list, rt_cfg)) return false;

    return true;
}

intern void simulate(platform_ctxt *ctxt, rdev_app_ctxt *app, f64 dt)
{
    // Move the cam if needed
    auto cam_tbl = get_camera_tbl(&app->rgn.cdb);
    auto tf_tbl = get_transform_tbl(&app->rgn.cdb);
    auto cam = get_camera(cam_tbl, find_camera(*cam_tbl, app->cam_id));
    if (app->movement != svec2{}) {
        idx_t cam_tform_idx = find_transform(*tf_tbl, app->cam_id);
        auto cam_tform = get_transform(tf_tbl, cam_tform_idx);
        auto right = math::right_vec(cam_tform->local.orientation);
        vec3 forward_or_up = cam->ptype == CAMERA_PROJ_TYPE_ORTHO ? math::up_vec(cam_tform->local.orientation)
                                                                  : math::target_vec(cam_tform->local.orientation);
        update_transform_pos(
            tf_tbl, cam_tform_idx, cam_tform->local.pos + (right * app->movement.x + forward_or_up * app->movement.y) * (f32)dt * 10);
    }
    static double update_tm = 0.0;
    static double render_tm = 0.0;

    auto mat_cache = get_material_pool(&app->cg);
    auto geom_cache = get_geometry_pool(&app->cg);
    for (sizet i = 0; i < tf_tbl->entries.size; ++i) {
        auto curtf = &tf_tbl->entries[i];
        if (curtf->entity != app->cam_id) {
            vec4 axis_angle{(i % 3 == 0) * 1.0f, (i % 3 == 2) * 1.0f, (i % 3 == 1) * 1.0f, (f32)dt};
            update_transform_orientation(tf_tbl, (idx_t)i, curtf->local.orientation * math::orientation(axis_angle));
        }
    }
}

#ifdef USE_IMGUI
intern void build_imgui_displays()
{
    ImGui::ShowDebugLogWindow();
}
#endif

intern bool run_frame(platform_ctxt *ctxt, rdev_app_ctxt *app)
{
    auto tf_tbl = get_transform_tbl(&app->rgn.cdb);
    auto cam_tbl = get_camera_tbl(&app->rgn.cdb);
    auto sm_tbl = get_static_mesh_tbl(&app->rgn.cdb);

    auto mats = get_material_pool(&app->cg);
    begin_platform_frame(ctxt);

    // Get the minimum between actual dt since last frame, and a maximum frame catchup amount to prevent spinning of
    // death
    s64 frame_dt_ns = math::min(ctxt->sw.dt_ns, MAX_CATCHUP_NS);
    f64 elapsed = NSEC_TO_SEC(stopwatch_elapsed_dt(&ctxt->sw));

    app->accum_ns += frame_dt_ns;

    // Advance the step anchor by any skipped amount..
    app->step_anchor_ns += ctxt->sw.dt_ns - frame_dt_ns;

// Debug UI - do this before the sim loop so we don't have to worry about not calling calc_world. If we do it after the
// sim loop calling calc_world can make the update completely miss the renderer.
#ifdef USE_IMGUI
    build_imgui_displays();
#endif

    // Input events are cleared in here rather than after the loop on purpose - if no fixed step runs this frame the
    // events stay queued for the next one instead of getting dropped. After the first step the queue is empty, so the
    // map calls in any catchup steps are no-ops.
    bool sim_at_least_one_frame = false;
    while (app->accum_ns >= FIXED_STEP_NS) {
        map_input_frame(&app->stack, &ctxt->feventq);
        simulate(ctxt, app, FIXED_DT);

        update_world_transforms(tf_tbl);
        update_projection_mats(cam_tbl);
        update_static_meshes(sm_tbl);

        process_default_asset_updates(&app->cg);

        app->accum_ns -= FIXED_STEP_NS;
        app->step_anchor_ns += FIXED_STEP_NS;
        ++app->step_count;
        app->rgn.cdb.cur_step = app->step_count;
        sim_at_least_one_frame = true;
        clear_input_events(ctxt);
    }

    // If we have at least one step simulated, submit the latest simulated step. I say the latest because if we
    // simulated more than one sim step on this platform step, we would only send the latest
    if (sim_at_least_one_frame) {
        // Update our confirmed step
        update_confirmed_sim_step(&app->rt);

        prepare_for_snapshot({.rndr = &app->rndr,
                              .ac = &app->cg,
                              .cdb = &app->rgn.cdb,
                              .geom_stream_gp = app->main_geom_stream_gp,
                              .confirmed_step = app->rt.confirmed_step,
                              .scratch = &ctxt->arenas.stack});

        sim_snapshot *ss = get_sim_write_slot(&app->rt);
        build_sim_snapshot_params ssp{
            .step = app->step_count - 1,
            .step_anchor_ns = app->step_anchor_ns,
            .sr = &app->rgn,
            .cg = &app->cg,
            .rjob_cbs = &app->rjob_cbs,
            .vps{
                .items = app->viewports.data,
                .count = app->viewports.size,
            },
            .rndr = &app->rndr,
        };
        build_snapshot(ss, ssp);
        submit_sim_step(&app->rt);
    }

    // Submit platform frame every iteration no matter what
    platform_snapshot *pf_ss = get_platform_write_slot(&app->rt);
    build_platform_snapshot_params pf_ssp{
        .frame = ctxt->finished_frames, // finished frames is also the frame index because we increment in end_platform_frame
        .dt = ctxt->sw.dt,
        .elapsed = elapsed,
        .window_pixel_size = get_window_pixel_size(ctxt->win_hndl),
    };
    build_snapshot(pf_ss, pf_ssp);
    bool res = submit_platform_frame(&app->rt);

#ifdef USE_IMGUI
    // Rescale imgui if the window's display scale changed - we are between imgui frames here (Render was called in
    // the submit above and NewFrame is not until the next begin_platform_frame)
    for (u32 i = 0; i < ctxt->feventq.window_events.size; ++i) {
        if (ctxt->feventq.window_events[i].type == EVENT_TYPE_WINDOW_DISPLAY_SCALE_CHANGED) {
            set_imgui_scale(get_window_content_scale(ctxt->win_hndl));
        }
    }
#endif

    // Window events live for the whole outer frame - the render thread reads them through the submit above
    clear_window_events(ctxt);
    s64 refresh = ctxt->refresh_interval ? ctxt->refresh_interval : REFRESH_60HZ;
    s64 max_frame_ns = CURRENT_THREAD_MODE == RENDER_THREAD_MODE_INLINE ? 0 : math::min(FIXED_STEP_NS - app->accum_ns, refresh);
    end_platform_frame(ctxt, max_frame_ns);
    return res;
}

intern void terminate_rdev(platform_ctxt *ctxt, rdev_app_ctxt *app)
{
    // Join before tearing the renderer down - the render thread uses it until it exits.
    terminate_render_thread(&app->rt);
    terminate_renderer(&app->rndr);

    teardown_viewports(&app->viewports);
    terminate_render_draw_funcs(&app->rjob_cbs);

    terminate_keymap(&app->global_km);
    terminate_keymap(&app->movement_km);
    terminate_keymap_stack(&app->stack);

    remove_transform_tbl(&app->rgn.cdb);
    remove_camera_tbl(&app->rgn.cdb);
    remove_static_mesh_tbl(&app->rgn.cdb);
    terminate_sim_region(&app->rgn);

    terminate_asset_cache_default_types(&app->cg);
}

int main(int argc, char **argv)
{
    static rdev_app_ctxt app{};
    static platform_ctxt ctxt{};

    platform_init_info pf_config{argc, argv};
    pf_config.flags = PLATFORM_INIT_FLAG_AUDIO | PLATFORM_INIT_FLAG_WINDOW;
    pf_config.wind.size = {1000, 800};
    pf_config.wind.title = "RDev";
    pf_config.wind.win_flags = WINDOW_RESIZABLE | WINDOW_INPUT_FOCUS | WINDOW_VULKAN | WINDOW_HIGH_PIXEL_DENSITY;
    pf_config.default_log_level = LOG_DEBUG;
    pf_config.arena_sizes.free_list = 4 * 1024 * MB_SIZE;

    int result = init_platform(&pf_config, &ctxt);
    if (result != err_code::PLATFORM_NO_ERROR) {
        return result;
    }
    ctxt.running = init_rdev(&ctxt, &app);
    if (!ctxt.running) elog("User init failed with code %d", result);

    while (ctxt.running && run_frame(&ctxt, &app))
        ;

    terminate_rdev(&ctxt, &app);

    return terminate_platform(&ctxt);
}
