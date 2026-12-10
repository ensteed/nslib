#include "sim_region.h"
#include "engine_rendering.h"
#include "comps/camera.h"
#include "platform.h"
#include "sim_snapshot.h"

namespace nslib
{

intern rstencil_op_state get_stencil_op_state(stencil_mode mode)
{
    rstencil_op_state ret{};
    switch (mode) {
    case STENCIL_MODE_OFF:
        break;
    case STENCIL_MODE_WRITE:
        ret.on_fail = RSTENCIL_OP_REPLACE;
        ret.on_pass = RSTENCIL_OP_REPLACE;
        ret.on_depth_fail = RSTENCIL_OP_REPLACE;
        ret.comp = RCOMPARE_OP_ALWAYS;
        ret.comp_mask = 0xff;
        ret.write_mask = 0xff;
        ret.ref = 1;
        break;
    case STENCIL_MODE_CLIP_INSIDE:
        ret.on_fail = RSTENCIL_OP_KEEP;
        ret.on_pass = RSTENCIL_OP_KEEP;
        ret.on_depth_fail = RSTENCIL_OP_KEEP;
        ret.comp = RCOMPARE_OP_EQUAL;
        ret.comp_mask = 0xff;
        ret.write_mask = 0x00;
        ret.ref = 1;
        break;
    case STENCIL_MODE_CLIP_OUTSIDE:
        ret.on_fail = RSTENCIL_OP_KEEP;
        ret.on_pass = RSTENCIL_OP_KEEP;
        ret.on_depth_fail = RSTENCIL_OP_KEEP;
        ret.comp = RCOMPARE_OP_NOT_EQUAL;
        ret.comp_mask = 0xff;
        ret.write_mask = 0x00;
        ret.ref = 1;
        break;
    default:
        asrt_break("Failed to handle stencil mode case");
        break;
    }
    return ret;
}

intern rsampler_type get_rsampler(mat_sampler_type stype)
{
    switch (stype) {
    case (MAT_SAMPLER_TYPE_LINEAR_REPEAT):
        return RSAMPLER_TYPE_LINEAR_REPEAT;
    default:
        return RSAMPLER_TYPE_INVALID;
    }
}

intern rmaterial_texture_source_type get_rmat_texture_source(mat_texture_source src_type)
{
    switch (src_type) {
    case (MAT_TEXTURE_SOURCE_ASSET):
        return RMATERIAL_TEXTURE_SOURCE_TYPE_ASSET;
    case (MAT_TEXTURE_SOURCE_TARGET):
        return RMATERIAL_TEXTURE_SOURCE_TYPE_TARGET;
    default:
        return RMATERIAL_TEXTURE_SOURCE_TYPE_INVALID;
    }
}

intern void set_rmat_desc_tinfo_handle(rmaterial_texture_info *tinf, const rid &id, const texture_pool &txpool)
{
    if (tinf->src_type == RMATERIAL_TEXTURE_SOURCE_TYPE_ASSET) {
        auto asset = find_asset(txpool, id);
        tinf->asset_rhndl = asset.item ? asset.item->rhndl : rtexture_handle{};
    }
    else {
        tinf->target_rhndl = rtexture_target_handle{};
    }
}

intern rdraw_state_override_flags get_dynamic_state_override_flags(raster_override_state_flags raster_flags)
{
    rdraw_state_override_flags ret{};
    set_flag_from_bool(ret, RDRAW_STATE_OVERRIDE_FLAG_CULLING, test_flags(raster_flags, RASTER_OVERRIDE_STATE_CULLING));
    set_flag_from_bool(ret, RDRAW_STATE_OVERRIDE_FLAG_STENCIL_TEST, test_flags(raster_flags, RASTER_OVERRIDE_STATE_STENCIL_TEST));
    set_flag_from_bool(ret, RDRAW_STATE_OVERRIDE_FLAG_STENCIL_OP_FRONT, test_flags(raster_flags, RASTER_OVERRIDE_STATE_STENCIL_MODE));
    set_flag_from_bool(ret, RDRAW_STATE_OVERRIDE_FLAG_STENCIL_OP_BACK, test_flags(raster_flags, RASTER_OVERRIDE_STATE_STENCIL_MODE));
    set_flag_from_bool(ret, RDRAW_STATE_OVERRIDE_FLAG_BLEND_CONSTANTS, test_flags(raster_flags, RASTER_OVERRIDE_STATE_BLEND_CONSTANTS));
    set_flag_from_bool(ret, RDRAW_STATE_OVERRIDE_FLAG_DEPTH_BIAS, test_flags(raster_flags, RASTER_OVERRIDE_STATE_DEPTH_BIAS));
    return ret;
}

intern rdraw_dyn_state get_dynamic_state(const raster_state &st)
{
    rdraw_dyn_state ds{};
    set_flag_from_bool(ds.dflags, RTECHNIQUE_DYN_STATE_FLAG_CULL_FRONT, test_flags(st.rmask, RASTER_FLAG_CULL_FRONT));
    set_flag_from_bool(ds.dflags, RTECHNIQUE_DYN_STATE_FLAG_CULL_BACK, test_flags(st.rmask, RASTER_FLAG_CULL_BACK));
    set_flag_from_bool(ds.dflags, RTECHNIQUE_DYN_STATE_FLAG_STENCIL_TEST, test_flags(st.rmask, RASTER_FLAG_STENCIL_TEST));
    ds.stencil_front = get_stencil_op_state(st.sm);
    ds.stencil_back = get_stencil_op_state(st.sm);
    ds.blend_consts = st.blend_constants;
    ds.depth_b.const_factor = st.depth_bias.x;
    ds.depth_b.slope_factor = st.depth_bias.y;
    ds.depth_b.clamp = st.depth_bias.z;
    return ds;
}

intern rdraw_dyn_state get_dynamic_state(const material &mat)
{
    return get_dynamic_state(mat.overrides);
}

intern rdraw_dyn_state get_dynamic_state(const technique_pass &tpass)
{
    return get_dynamic_state(tpass.dflt_st);
}

intern rformat get_rformat_for_usage(texture_usage usage)
{
    switch (usage) {
    case (texture_usage::ALBEDO):
        return RFMT_RGBA8_SRGB;
    case (texture_usage::NORMAL):
        return RFMT_RG8_UNORM;
    case (texture_usage::GRAYSCALE):
        return RFMT_R8_UNORM;
    case (texture_usage::HDR):
        return RFMT_RGBA16_SFLOAT;
    default:
        asrt_break("Failed to handle texture usage case");
        return RFMT_INVALID;
    }
}

template<typename T>
intern bool get_and_log_upload_asset_result(T *asset, bool log_success = true)
{
    bool result = is_valid(asset->rhndl);
    if (result && log_success) {
        ilog("Uploaded %s %s to renderer", asset->type_str, ls(asset->name));
    }
    else if (!result) {
        wlog("Failed to upload %s %s to renderer", asset->type_str, ls(asset->name));
    }
    return result;
}

template<typename T>
intern bool get_and_log_upload_comp_result(T *comp)
{
    bool result = is_valid(comp->rhndl);
    if (result) {
        ilog("Uploaded %s for ent %d to renderer", comp->type_str, comp->entity);
    }
    else {
        wlog("Failed to upload %s for ent %d to renderer", comp->type_str, comp->entity);
    }
    return result;
}

// All we need to do currently is cast it!
intern rshader_stage_type get_renderer_shader_stage_type(shader_stage_type st)
{
    return (rshader_stage_type)st;
}

template<typename PoolT, typename UploadFunc>
intern u32 run_func_on_each_asset(PoolT *pool, UploadFunc func)
{
    u32 success_count{0};
    for (auto aiter = asset_pool_begin(pool); is_valid(aiter); aiter = asset_pool_next(pool, aiter)) {
        success_count += (u32)func(aiter.item);
    }
    return success_count;
}

template<typename CompTbl, typename UploadFunc>
intern u32 run_func_on_each_comp(CompTbl *pool, UploadFunc func)
{
    u32 success_count{0};
    for (sizet i = 0; i < pool->entries.size; ++i) {
        success_count += (u32)func(&pool->entries[i]);
    }
    return success_count;
}

void update_cameras(sim_region *sr)
{
    camera_tbl *cam_tbl = get_camera_tbl(&sr->cdb);
    transform_tbl *tf_tbl = get_transform_tbl(&sr->cdb);

    // for (u32 i = 0; i < cam_tbl->entries.size; ++i) {
    //     camera *cam = &cam_tbl->entries[i];
    //     auto tf = get_comp(cam->entity, tf_tbl);

    //     if (is_comp_dirty(*cam)) {
    //         if (cam->ptype == CAMERA_PROJ_TYPE_PERSPECTIVE) {
    //             cam->proj = cam->fov_type == CAMERA_FOV_TYPE_VERTICAL
    //                             ? math::perspective_vfov(cam->fov, cam->aspect, cam->near_far.x, cam->near_far.y)
    //                             : math::perspective_hfov(cam->fov, cam->aspect, cam->near_far.x, cam->near_far.y);
    //         }
    //         else {
    //             f32 half_h, half_w;
    //             if (cam->fov_type == CAMERA_FOV_TYPE_VERTICAL) {
    //                 half_h = cam->fov * 0.5f;
    //                 half_w = half_h * cam->aspect;
    //             }
    //             else {
    //                 half_w = cam->fov * 0.5f;
    //                 half_h = half_w / cam->aspect;
    //             }
    //             cam->proj = math::ortho(-half_w, half_w, half_h, -half_h, cam->near_far.x, cam->near_far.y);
    //         }
    //     }

    //     // We compute this on every frame - likely cheaper than looking up to see if each transform has a cam comp and
    //     // marking it dirty if it does
    //     cam->view = math::inverse(tf->cached);
    //     cam->proj_view = cam->proj * cam->view;
    // }
}

u32 setup_geometry_stream_group(renderer *rndr)
{
    geometry_stream_group_desc desc{};
    desc.name = MAIN_GEOM_STREAM_GP;
    desc.max_ind_count = MAX_TOTAL_GEOM_IND_COUNT;

    geometry_vert_layout_desc *static_geom_layout = push_geometry_layout(&desc, MAX_STATIC_GEOM_VERT_COUNT);
    vert_stream_desc *pos_col = push_geometry_stream(static_geom_layout, "static-pos-col");
    u32 shader_location = 0;
    push_geometry_attribute<vec3>(pos_col, shader_location++);
    push_geometry_attribute<u8vec4>(pos_col, shader_location++, true);

    vert_stream_desc *norm_tan_uv = push_geometry_stream(static_geom_layout, "static-tan-norm-uv");
    push_geometry_attribute<vec3>(norm_tan_uv, shader_location++);
    push_geometry_attribute<vec3>(norm_tan_uv, shader_location++);
    push_geometry_attribute<vec2>(norm_tan_uv, shader_location++);

    geometry_vert_layout_desc *skinned_geom_layout = push_geometry_layout(&desc, MAX_SKINNED_GEOM_VERT_COUNT);
    shader_location = 0;
    pos_col = push_geometry_stream(skinned_geom_layout, "skinned-pos-col");
    push_geometry_attribute<vec3>(pos_col, shader_location++);
    push_geometry_attribute<u8vec4>(pos_col, shader_location++, true);

    norm_tan_uv = push_geometry_stream(skinned_geom_layout, "skinned-tan-norm-uv");
    push_geometry_attribute<vec3>(norm_tan_uv, shader_location++);
    push_geometry_attribute<vec3>(norm_tan_uv, shader_location++);
    push_geometry_attribute<vec2>(norm_tan_uv, shader_location++);

    vert_stream_desc *bone_weight_ids = push_geometry_stream(skinned_geom_layout, "skinned-bone-weight-ids");
    push_geometry_attribute<vec3>(bone_weight_ids, shader_location++);
    push_geometry_attribute<vec3>(bone_weight_ids, shader_location++);
    push_geometry_attribute<vec2>(bone_weight_ids, shader_location++);

    return push_geometry_stream_group(rndr, desc);
}

bool push_upsert_geometry(renderer *rndr, geometry *geom, u32 stream_gp, mem_arena *scratch)
{
    ilog("Syncing geom id: %s  name: %s", ls(geom->name), str_cstr(geom->name));
    asrt(geom->verts.size > 0);
    rgeom_desc cinf{};

    // Vert/Ind counts
    cinf.vert_count = geom->verts.size;
    cinf.ind_count = geom->inds.size;

    // Subgeom ranges
    cinf.subgeom_cnt = geom->sm_info.size;

    // bone weight ids will be null if size is 0 - size will either be 0 or same size as verts (we assert that now)
    asrt(geom->skinned_verts_info.size == cinf.vert_count || geom->skinned_verts_info.size == 0);

    // Allocate temporary buffers for everything
    rsubgeom_range *tmp_sgeoms = mem_alloc<rsubgeom_range>(scratch, cinf.subgeom_cnt);
    rgeom_vert_pos_col *tmp_pos_cols = mem_alloc<rgeom_vert_pos_col>(scratch, cinf.vert_count);
    rgeom_vert_norm_tan_uv *tmp_norm_tan_uvs = mem_alloc<rgeom_vert_norm_tan_uv>(scratch, cinf.vert_count);
    rgeom_vert_bone_weights_ids *tmp_bone_weight_ids = mem_alloc<rgeom_vert_bone_weights_ids>(scratch, geom->skinned_verts_info.size);
    ind_t *tmp_inds = mem_alloc<ind_t>(scratch, cinf.ind_count);

    // Copy subgeoms
    for (u32 i = 0; i < cinf.subgeom_cnt; ++i) {
        tmp_sgeoms[i].count = geom->sm_info[i].count;
        tmp_sgeoms[i].offset = geom->sm_info[i].offset;
    }

    // Copy vert data
    for (u32 i = 0; i < cinf.vert_count; ++i) {
        tmp_pos_cols[i].pos = geom->verts[i].pos;
        tmp_pos_cols[i].col = geom->verts[i].col;
        tmp_norm_tan_uvs[i].norm = geom->verts[i].norm;
        tmp_norm_tan_uvs[i].tangent = geom->verts[i].tan;
        tmp_norm_tan_uvs[i].uv = geom->verts[i].uv;
        if (tmp_bone_weight_ids) {
            tmp_bone_weight_ids[i].bone_weights = geom->skinned_verts_info[i].bone_weights;
            tmp_bone_weight_ids[i].bone_ids = geom->skinned_verts_info[i].bone_ids;
        }
    }

    // Copy indices
    for (u32 i = 0; i < cinf.ind_count; ++i) {
        tmp_inds[i] = geom->inds[i];
    }

    void *vdata[] = {tmp_pos_cols, tmp_norm_tan_uvs, tmp_bone_weight_ids};
    cinf.name = str_cstr(geom->name);
    cinf.group = stream_gp;
    cinf.layout = tmp_bone_weight_ids ? RVERT_LAYOUT_SKINNED_GEOM : RVERT_LAYOUT_STATIC_GEOM;
    cinf.vert_data = vdata;
    cinf.ind_data = tmp_inds;
    cinf.subgeoms = tmp_sgeoms;
    cinf.topology = (rgeom_topology)geom->topology;

    geom->rhndl = upsert_rgeometry(rndr, cinf);
    bool result = get_and_log_upload_asset_result(geom);

    mem_free(tmp_inds, scratch);
    mem_free(tmp_bone_weight_ids, scratch);
    mem_free(tmp_norm_tan_uvs, scratch);
    mem_free(tmp_pos_cols, scratch);
    mem_free(tmp_sgeoms, scratch);
    return result;
}

// Great use for a stack arena - will work
u32 push_upsert_geometries(renderer *rndr, geometry_pool *geom_pool, u32 stream_gp, mem_arena *scratch)
{
    auto upload_func = [rndr, stream_gp, scratch](geometry *geom) -> bool { return push_upsert_geometry(rndr, geom, stream_gp, scratch); };
    return run_func_on_each_asset(geom_pool, upload_func);
}

u32 push_upsert_geometries(renderer *rndr, geometry *const geoms[], u32 count, u32 stream_gp, mem_arena *scratch)
{
    u32 cnt{0};
    for (u32 i = 0; i < count; ++i) {
        if (push_upsert_geometry(rndr, geoms[i], stream_gp, scratch)) ++cnt;
    }
    return cnt;
}

bool push_destroy_geometry(renderer *rndr, geometry *geom)
{
    auto success = destroy_rgeom(rndr, geom->rhndl);
    if (success) geom->rhndl = {};
    return success;
}

u32 push_destroy_geometries(renderer *rndr, asset_pool<geometry> *geom_pool)
{
    auto destroy_func = [rndr](geometry *geom) -> bool { return push_destroy_geometry(rndr, geom); };
    return run_func_on_each_asset(geom_pool, destroy_func);
}

u32 push_destroy_geometries(renderer *rndr, geometry *const geoms[], u32 count)
{
    u32 cnt{};
    for (u32 i = 0; i < count; ++i) {
        if (push_destroy_geometry(rndr, geoms[i])) ++cnt;
    }
    return cnt;
}

intern rtexture_flags get_rtexture_flags(asset_flags flags)
{
    return test_flags(flags, make_flag(TEXTURE_CUBEMAP_BIT)) ? RTEXTURE_FLAG_CUBEMAP : RTEXTURE_FLAG_NONE;
}

intern void set_technique_pass_desc(rtechnique_pass_desc *dst, const technique_pass &src, const shader_pool &sp)
{
    shader_item_const_ref shdr = find_asset(sp, src.shader);
    dst->shader = is_valid(shdr) ? shdr.item->rhndl : rshader_handle{};
    dst->bp_info.pid = src.bp_pass;
    dst->bp_info.spi = src.bp_subpass;
    dst->geom_buffer_layout = src.gsg_layout;

    // Sensible defaults for fields not driven by technique_pass
    dst->topology = (rgeom_topology)src.topology;
    dst->poly_mode = (rpolygon_mode)src.poly_mode;
    dst->tess_patch_control_points = 0;
    dst->logic_op = RLOGIC_OP_COPY;
    dst->depth_bounds = {0.0f, 1.0f};
    dst->tmask = 0;

    dst->dstate = get_dynamic_state(src);
    dst->dstate_can_override = get_dynamic_state_override_flags(src.can_override);

    // DEPTH_MODE_OFF disables both test and write entirely
    bool depth_active = (src.dm != DEPTH_MODE_OFF);
    set_flag_from_bool(dst->tmask, RTECHNIQUE_DESC_FLAG_DEPTH_TEST, depth_active && test_flags(src.dflt_st.rmask, RASTER_FLAG_DEPTH_TEST));
    set_flag_from_bool(dst->tmask, RTECHNIQUE_DESC_FLAG_DEPTH_WRITE, depth_active && test_flags(src.dflt_st.rmask, RASTER_FLAG_DEPTH_WRITE));

    // depth_mode → compare op
    switch (src.dm) {
    case DEPTH_MODE_NORMAL:
        dst->depth_compare_op = RCOMPARE_OP_LESS;
        break;
    case DEPTH_MODE_ALWAYS:
        dst->depth_compare_op = RCOMPARE_OP_ALWAYS;
        break;
    case DEPTH_MODE_BEHIND:
        dst->depth_compare_op = RCOMPARE_OP_GREATER;
        break;
    case DEPTH_MODE_MATCH:
        dst->depth_compare_op = RCOMPARE_OP_EQUAL;
        break;
    case DEPTH_MODE_OFF:
        dst->depth_compare_op = RCOMPARE_OP_ALWAYS;
        break; // irrelevant, test disabled
    }

    // We use the same blend mode for all attachments so we only send the one shared blending info
    dst->atts_blending.write_mask = RCOLOR_COMPONENT_R | RCOLOR_COMPONENT_G | RCOLOR_COMPONENT_B | RCOLOR_COMPONENT_A;
    switch (src.bm) {
    case BLEND_MODE_OPAQUE:
    case BLEND_MODE_MASKED: // alpha cutoff handled in shader, no HW blending
        dst->atts_blending.blend_enable = false;
        dst->atts_blending.color = {RBLEND_FACTOR_ONE, RBLEND_FACTOR_ZERO, RBLEND_OP_ADD};
        dst->atts_blending.alpha = {RBLEND_FACTOR_ONE, RBLEND_FACTOR_ZERO, RBLEND_OP_ADD};
        break;
    case BLEND_MODE_TRANSPARENT:
        dst->atts_blending.blend_enable = true;
        dst->atts_blending.color = {RBLEND_FACTOR_SRC_ALPHA, RBLEND_FACTOR_ONE_MINUS_SRC_ALPHA, RBLEND_OP_ADD};
        dst->atts_blending.alpha = {RBLEND_FACTOR_ONE, RBLEND_FACTOR_ONE_MINUS_SRC_ALPHA, RBLEND_OP_ADD};
        break;
    case BLEND_MODE_ADDITIVE:
        dst->atts_blending.blend_enable = true;
        dst->atts_blending.color = {RBLEND_FACTOR_SRC_ALPHA, RBLEND_FACTOR_ONE, RBLEND_OP_ADD};
        dst->atts_blending.alpha = {RBLEND_FACTOR_ONE, RBLEND_FACTOR_ONE, RBLEND_OP_ADD};
        break;
    case BLEND_MODE_CONSTANT:
        dst->atts_blending.blend_enable = true;
        dst->atts_blending.color = {RBLEND_FACTOR_CONSTANT_ALPHA, RBLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA, RBLEND_OP_ADD};
        dst->atts_blending.alpha = {RBLEND_FACTOR_CONSTANT_ALPHA, RBLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA, RBLEND_OP_ADD};
        break;
    }
}

bool push_upsert_texture(renderer *rndr, texture *tex, mem_arena *scratch)
{
    rtexture_desc ctinfo{};
    ctinfo.name = ls(tex->name);
    ctinfo.meta.dims = tex->dims;
    ctinfo.meta.flags = get_rtexture_flags(tex->flags);
    ctinfo.meta.fmt = get_rformat_for_usage(tex->usage);
    ctinfo.meta.mip_levels = tex->mip_levels;
    ctinfo.data = tex->pixels;
    ctinfo.data_size = get_texture_memsize(tex);
    tex->rhndl = upsert_rtexture(rndr, ctinfo);
    return get_and_log_upload_asset_result(tex);
}

u32 push_upsert_textures(renderer *rndr, texture_pool *tex_pool, mem_arena *scratch)
{
    auto upload_func = [rndr, scratch](texture *tex) -> bool { return push_upsert_texture(rndr, tex, scratch); };
    return run_func_on_each_asset(tex_pool, upload_func);
}

u32 push_upsert_textures(renderer *rndr, texture *const textures[], u32 count, mem_arena *scratch)
{
    u32 cnt{0};
    for (u32 i = 0; i < count; ++i) {
        if (push_upsert_texture(rndr, textures[i], scratch)) ++cnt;
    }
    return cnt;
}

bool push_destroy_texture(renderer *rndr, texture *tex)
{
    auto success = destroy_rtexture(rndr, tex->rhndl);
    if (success) tex->rhndl = {};
    return success;
}

u32 push_destroy_textures(renderer *rndr, texture_pool *tex_pool)
{
    auto destroy_func = [rndr](texture *tex) -> bool { return push_destroy_texture(rndr, tex); };
    return run_func_on_each_asset(tex_pool, destroy_func);
}

u32 push_destroy_textures(renderer *rndr, texture *const textures[], u32 count)
{
    u32 cnt{0};
    for (u32 i = 0; i < count; ++i) {
        if (push_destroy_texture(rndr, textures[i])) ++cnt;
    }
    return cnt;
}

bool push_upsert_technique(renderer *rndr, technique *tech, const shader_pool &sp, mem_arena *scratch)
{
    rtechnique_desc tdesc{};
    tdesc.name = ls(tech->name);
    tdesc.pass_count = tech->passes.size;
    tdesc.rbp = find_render_blueprint(*rndr, tech->bpid);

    rtechnique_pass_desc *tmp_passes = mem_alloc<rtechnique_pass_desc>(scratch, tdesc.pass_count);
    for (u32 i = 0; i < tech->passes.size; ++i) {
        set_technique_pass_desc(&tmp_passes[i], tech->passes[i], sp);
    }
    tdesc.passes = tmp_passes;

    tech->rhndl = upsert_rtechnique(rndr, tdesc);
    mem_free(tmp_passes, scratch);
    return get_and_log_upload_asset_result(tech);
}

u32 push_upsert_techniques(renderer *rndr, technique_pool *tech_pool, const shader_pool &sp, mem_arena *scratch)
{
    auto upload_func = [rndr, sp, scratch](technique *tech) -> bool { return push_upsert_technique(rndr, tech, sp, scratch); };
    return run_func_on_each_asset(tech_pool, upload_func);
}

u32 push_upsert_techniques(renderer *rndr, technique *const techs[], u32 count, const shader_pool &sp, mem_arena *scratch)
{
    u32 cnt{0};
    for (u32 i = 0; i < count; ++i) {
        if (push_upsert_technique(rndr, techs[i], sp, scratch)) ++cnt;
    }
    return cnt;
}

bool push_destroy_technique(renderer *rndr, technique *tech)
{
    auto success = destroy_rtechnique(rndr, tech->rhndl);
    if (success) tech->rhndl = {};
    return success;
}

u32 push_destroy_techniques(renderer *rndr, technique_pool *tech_pool)
{
    auto destroy_func = [rndr](technique *tech) -> bool { return push_destroy_technique(rndr, tech); };
    return run_func_on_each_asset(tech_pool, destroy_func);
}

u32 push_destroy_techniques(renderer *rndr, technique *const techs[], u32 count)
{
    u32 cnt{0};
    for (u32 i = 0; i < count; ++i) {
        if (push_destroy_technique(rndr, techs[i])) ++cnt;
    }
    return cnt;
}

void capture_material_ssbo_user_data(void *user_data, const void *vmat)
{
    auto mat = (const material *)vmat;
    auto ud = (material_ssbo_user_data *)user_data;
    ud->col = mat->col;
}

bool push_upsert_material(renderer *rndr, material *mat, const texture_pool &txpool, const technique_pool &tpool, mem_arena *scratch)
{
    rmaterial_desc mdesc{};
    mdesc.name = ls(mat->name);
    mdesc.dstate = get_dynamic_state(*mat);
    mdesc.hndl = mat->rhndl;
    mdesc.override_mask = get_dynamic_state_override_flags(mat->override_mask);

    // Textures1
    static_assert(MAT_SAMPLER_SLOT_COUNT <= MAX_MATERIAL_TEXTURE_COUNT);
    auto textures = mem_alloc<rmaterial_texture_info>(scratch, MAT_SAMPLER_SLOT_COUNT);
    mdesc.texture_count = 0;
    for (u32 i = 0; i < MAT_SAMPLER_SLOT_COUNT; ++i) {
        auto src = &mat->textures[i];
        if (!is_valid(src->id)) continue;
        auto dst = &textures[mdesc.texture_count];

        dst->slot = i;
        dst->sampler_type = get_rsampler(src->sampler);
        dst->src_type = get_rmat_texture_source(src->src_type);
        set_rmat_desc_tinfo_handle(dst, src->id, txpool);
        ++mdesc.texture_count;
    }
    mdesc.textures = textures;

    // Techniques
    mdesc.technique_count = mat->techniques.size;
    auto techniques = mem_alloc<rtechnique_handle>(scratch, mdesc.technique_count);
    for (u32 i = 0; i < mdesc.technique_count; ++i) {
        auto rt = find_technique(tpool, mat->techniques[i]);
        if (!is_valid(rt)) wlog("Missing technique %s for material %s", ls(mat->techniques[i]), ls(mat->name));
        techniques[i] = rt.item ? rt.item->rhndl : rtechnique_handle{};
    }
    mdesc.techniques = techniques;
    mdesc.ssbo_sim_user = mat;
    mat->rhndl = upsert_rmaterial(rndr, mdesc);
    mem_free(techniques, scratch);
    mem_free(textures, scratch);
    return get_and_log_upload_asset_result(mat, !is_valid(mdesc.hndl));
}

u32 push_upsert_materials(renderer *rndr, material_pool *mat_pool, const texture_pool &txpool, const technique_pool &tpool, mem_arena *scratch)
{
    auto upload_func = [rndr, txpool, tpool, scratch](material *mat) -> bool { return push_upsert_material(rndr, mat, txpool, tpool, scratch); };
    return run_func_on_each_asset(mat_pool, upload_func);
}

u32 push_upsert_materials(renderer *rndr, material *const mats[], u32 count, const texture_pool &txpool, const technique_pool &tpool, mem_arena *scratch)
{
    u32 cnt{0};
    for (u32 i = 0; i < count; ++i) {
        if (push_upsert_material(rndr, mats[i], txpool, tpool, scratch)) ++cnt;
    }
    return cnt;
}

bool push_destroy_material(renderer *rndr, material *mat)
{
    auto success = destroy_rmaterial(rndr, mat->rhndl);
    if (success) mat->rhndl = {};
    return success;
}

u32 push_destroy_materials(renderer *rndr, material_pool *mat_pool)
{
    auto destroy_func = [rndr](material *mat) -> bool { return push_destroy_material(rndr, mat); };
    return run_func_on_each_asset(mat_pool, destroy_func);
}

u32 push_destroy_materials(renderer *rndr, material *const mats[], u32 count)
{
    u32 cnt{0};
    for (u32 i = 0; i < count; ++i) {
        if (push_destroy_material(rndr, mats[i])) ++cnt;
    }
    return cnt;
}

bool push_upsert_shader(renderer *rndr, shader *shdr, mem_arena *scratch)
{
    rshader_desc rd{};
    rd.name = ls(shdr->name);

    array<rshader_stage_desc> stages(scratch, shdr->stages.size);
    arr_resize(&stages, shdr->stages.size);
    for (sizet i = 0; i < stages.size; ++i) {
        auto cur_s = &stages[i];
        auto src_s = &shdr->stages[i];
        cur_s->src_byte_size = src_s->src.size;
        cur_s->src = src_s->src.data;
        cur_s->entry_point = src_s->entry_point;
        cur_s->stype = get_renderer_shader_stage_type(src_s->stype);
    }
    rd.stage_cnt = stages.size;
    rd.stages = stages.data;

    shdr->rhndl = upsert_rshader(rndr, rd);
    arr_terminate(&stages);
    return get_and_log_upload_asset_result(shdr);
}

u32 push_upsert_shaders(renderer *rndr, shader_pool *shdr_pool, mem_arena *scratch)
{
    auto upload_func = [rndr, scratch](shader *shdr) -> bool { return push_upsert_shader(rndr, shdr, scratch); };
    return run_func_on_each_asset(shdr_pool, upload_func);
}

u32 push_upsert_shaders(renderer *rndr, shader *const shdrs[], u32 count, mem_arena *scratch)
{
    u32 cnt{0};
    for (u32 i = 0; i < count; ++i) {
        if (push_upsert_shader(rndr, shdrs[i], scratch)) ++cnt;
    }
    return cnt;
}

bool push_destroy_shader(renderer *rndr, shader *shdr)
{
    auto success = destroy_rshader(rndr, shdr->rhndl);
    if (success) shdr->rhndl = {};
    return success;
}

u32 push_destroy_shaders(renderer *rndr, shader_pool *shdr_pool)
{
    auto destroy_func = [rndr](shader *shdr) -> bool { return push_destroy_shader(rndr, shdr); };
    return run_func_on_each_asset(shdr_pool, destroy_func);
}

u32 push_destroy_shaders(renderer *rndr, shader *const shdrs[], u32 count)
{
    u32 cnt{0};
    for (u32 i = 0; i < count; ++i) {
        if (push_destroy_shader(rndr, shdrs[i])) ++cnt;
    }
    return cnt;
}

bool push_upsert_drawable(renderer *rndr, static_mesh *sm)
{
    sm->rhndl = create_rdrawable(rndr);
    return get_and_log_upload_comp_result(sm);
}

u32 push_upsert_drawables(renderer *rndr, static_mesh_tbl *sm_tbl)
{
    auto upload_func = [rndr](static_mesh *sm) -> bool { return push_upsert_drawable(rndr, sm); };
    return run_func_on_each_comp(sm_tbl, upload_func);
}

u32 push_upsert_drawables(renderer *rndr, static_mesh *const sms[], u32 count)
{
    u32 cnt{0};
    for (u32 i = 0; i < count; ++i) {
        if (push_upsert_drawable(rndr, sms[i])) ++cnt;
    }
    return cnt;
}

bool push_destroy_drawable(renderer *rndr, static_mesh *sm)
{
    auto success = destroy_rdrawable(rndr, sm->rhndl);
    if (success) sm->rhndl = {};
    return success;
}

u32 push_destroy_drawables(renderer *rndr, static_mesh_tbl *sm_tbl)
{
    auto destroy_func = [rndr](static_mesh *sm) -> bool { return push_destroy_drawable(rndr, sm); };
    return run_func_on_each_comp(sm_tbl, destroy_func);
}

u32 push_destroy_drawables(renderer *rndr, static_mesh *const sms[], u32 count)
{
    u32 cnt{0};
    for (u32 i = 0; i < count; ++i) {
        if (push_destroy_drawable(rndr, sms[i])) ++cnt;
    }
    return cnt;
}

template<typename AssetType, typename Lambda>
void prepare_assets_helper(renderer *rndr, asset_pool<AssetType> *assets, const Lambda &push_func)
{
    for (u32 di = 0; di < assets->render_dirty.size; ++di) {
        u64 word = assets->render_dirty[di];
        while (word) {
            u32 bit = ctz(word);
            u64 flag = make_flag(bit);
            idx_t slot_i = (di << BITSET_SHIFT<u64>)+bit;
            AssetType *asset = &assets->assets.slots[slot_i].item;
            push_func(asset);
            unset_flags(word, flag);
        }
        assets->render_dirty[di] = word;
    }
}

void prepare_geometries(renderer *rndr, geometry_pool *geoms, u32 stream_gp, mem_arena *scratch)
{
    auto push_func = [rndr, stream_gp, scratch](geometry *geom) { push_upsert_geometry(rndr, geom, stream_gp, scratch); };
    prepare_assets_helper(rndr, geoms, push_func);
}

void prepare_textures(renderer *rndr, texture_pool *tex_pool, mem_arena *scratch)
{
    auto push_func = [rndr, scratch](texture *tex) { push_upsert_texture(rndr, tex, scratch); };
    prepare_assets_helper(rndr, tex_pool, push_func);
}

void prepare_techniques(renderer *rndr, technique_pool *techs, const shader_pool &sp, mem_arena *scratch)
{
    auto push_func = [rndr, sp = &sp, scratch](technique *tech) { push_upsert_technique(rndr, tech, *sp, scratch); };
    prepare_assets_helper(rndr, techs, push_func);
}

void prepare_materials(renderer *rndr, material_pool *mats, const texture_pool &txpool, const technique_pool &tpool, mem_arena *scratch)
{
    auto push_func = [rndr, txpool = &txpool, tpool = &tpool, scratch](material *mat) {
        push_upsert_material(rndr, mat, *txpool, *tpool, scratch);
    };
    prepare_assets_helper(rndr, mats, push_func);
}

void prepare_shaders(renderer *rndr, shader_pool *shdrs, mem_arena *scratch)
{
    auto push_func = [rndr, scratch](shader *shdr) { push_upsert_shader(rndr, shdr, scratch); };
    prepare_assets_helper(rndr, shdrs, push_func);
}

void prepare_transforms(renderer *rndr, transform_tbl *tbl, u32 confirmed_step)
{
    for (u32 ri = 0; ri < tbl->sys.pending_removes.size; ++ri) {
        auto cur_r = &tbl->sys.pending_removes[ri];
        if (confirmed_step >= cur_r->step) {
            destroy_rtransform(rndr, cur_r->rhndl);
            arr_swap_remove(&tbl->sys.pending_removes, ri);
            --ri;
        }
    }

    for (idx_t rd_i = 0; rd_i < tbl->sys.render_dirty.size; ++rd_i) {
        u64 word = tbl->sys.render_dirty[rd_i];
        while (word) {
            u32 lowest_set_bit = ctz(word);
            idx_t tf_ind = (rd_i << BITSET_SHIFT<u64>)+lowest_set_bit;
            asrt(tf_ind < tbl->entries.size);
            auto tf = get_comp(tbl, tf_ind);
            u64 flag = make_flag(lowest_set_bit);

            // If the rndl is invalid, create it
            if (!is_valid(tf->rhndl)) {
                tf->rhndl = create_rtransform(rndr);
            }

            // If the update was confirmed, we can remove. The transform is included in every step on or after
            // step_updated until this removes it, so it's guarenteed to be seen by renderer
            if (confirmed_step >= tf->step_updated) {
                unset_flags(tbl->sys.render_dirty[rd_i], flag);
            }
            unset_flags(word, flag);
        }
    }
}

void build_snapshot(sim_snapshot *ss, const build_sim_snapshot_params &ssp)
{
    auto camt = get_camera_tbl(ssp.sr->cdb);
    auto tf_tbl = get_transform_tbl(ssp.sr->cdb);

    ss->step = ssp.step;
    ss->step_anchor_ns = ssp.step_anchor_ns;

    // Viewports
    // We allocate a block to fit the max amount of viewports we have in the build params, but only increase the size
    // when we actually write all of the data. This is because of the skips on invalid cam or cam tf references. This
    // can waste a bit of mem, but that's fine. We really shouldn't have invalid entries here in the regular case.
    // Use calloc as a safety mechanism, especially to clear the static arrays.
    ss->viewport_ss_count = 0;
    ss->viewports = mem_calloc<viewport_ss_entry>(ssp.vps.count, &ss->arena);
    for (u32 src_view_i = 0; src_view_i < ssp.vps.count; ++src_view_i) {
        auto cur_src_v = &ssp.vps.items[src_view_i];
        auto cur_dst_v = &ss->viewports[ss->viewport_ss_count];
        auto camtf_idx = find_transform(*tf_tbl, cur_src_v->camera);
        auto camc_idx = find_camera(*camt, cur_src_v->camera);

        if (!is_valid(camtf_idx)) {
            wlog("Skipping camera with entity id %u as it has no transform", cur_src_v->camera);
            continue;
        }
        if (!is_valid(camc_idx)) {
            wlog("Skipping camera with entity id %u as it has no camera component", cur_src_v->camera);
            continue;
        }

        // Setup user parameter that gets sent to the fill view ssbo block callback. It runs on the render thread, so we
        // gotta allocate a chunk on the snapshot for it, copy in what the user data needs from the scene viewport
        // ssbo_sim_user using the capture callback we gave to the renderer at init, then the renderer can have it.
        auto vssbo = &ssp.rndr->desc_info.view_ssbo;
        cur_dst_v->ssbo_user_data = nullptr;
        if (vssbo->capture_user_data_func && vssbo->user_data_sz > 0) {
            cur_dst_v->ssbo_user_data = mem_alloc(vssbo->user_data_sz, &ss->arena);
            vssbo->capture_user_data_func(cur_dst_v->ssbo_user_data, cur_src_v);
        }

        cur_dst_v->vdata.layer_mask = cur_src_v->layer_mask;
        cur_dst_v->vdata.scissor_size_mode = rect_size_mode::NORMALIZED;
        cur_dst_v->vdata.norm_scissor = cur_src_v->scissor;
        cur_dst_v->vdata.vp_size_mode = rect_size_mode::NORMALIZED;
        cur_dst_v->vdata.vp = cur_src_v->vp;
        cur_dst_v->vdata.vp_depth_min_max = cur_src_v->depth_mm;

        // Render blueprint
        cur_dst_v->rbp = find_render_blueprint(*ssp.rndr, cur_src_v->bp);

        auto camtf = get_transform(*tf_tbl, camtf_idx);
        cur_dst_v->tf = camtf->rhndl;

        auto camc = get_camera(*camt, camc_idx);
        cur_dst_v->proj = camc->cached.proj;

        // Viewport passes
        cur_dst_v->passes.size = cur_src_v->passes.size;
        for (u32 src_pass_i = 0; src_pass_i < cur_src_v->passes.size; ++src_pass_i) {
            auto src_vp_pass = &cur_src_v->passes[src_pass_i];
            auto dst_vp_pass = &cur_dst_v->passes[src_pass_i];

            // Default to draw_geometry if no callback is provided for viewport, at least for now
            auto entry = hmap_find(ssp.rjob_cbs, src_vp_pass->draw_cb);
            dst_vp_pass->draw_func = entry ? entry->val.render_func : draw_geometry;
            dst_vp_pass->draw_func_userp = nullptr;
            if (entry && entry->val.set_render_user_data) {
                asrt(entry->val.get_render_user_data_size);
                dst_vp_pass->draw_func_userp = mem_alloc(entry->val.get_render_user_data_size(entry->val.sim_user_data), &ss->arena);
                entry->val.set_render_user_data(dst_vp_pass->draw_func_userp, entry->val.sim_user_data);
            }

            dst_vp_pass->rbpp = src_vp_pass->bp_pass;
            dst_vp_pass->rndr_area = src_vp_pass->render_area;

            // Same as we did for the viewport. Gotta allocate the user data and copy needed data into using callbacks
            auto pssbo = &ssp.rndr->desc_info.pass_ssbo;
            dst_vp_pass->ssbo_user_data = nullptr;
            if (pssbo->user_data_sz > 0) {
                asrt(pssbo->capture_user_data_func);
                dst_vp_pass->ssbo_user_data = mem_alloc(pssbo->user_data_sz, &ss->arena);
                pssbo->capture_user_data_func(dst_vp_pass->ssbo_user_data, src_vp_pass);
            }

            dst_vp_pass->targets.size = src_vp_pass->targets.size;
            for (u32 target_i = 0; target_i < src_vp_pass->targets.size; ++target_i) {
                auto src_target = &src_vp_pass->targets[target_i];
                auto dst_target = &dst_vp_pass->targets[target_i];
                dst_target->type = src_target->type == VIEW_TARGET_TYPE_BUFFER ? mslot_target_type::BUFFER : mslot_target_type::TEXTURE;
                if (src_target->type == VIEW_TARGET_TYPE_BUFFER) {
                    auto b_hndl = hmap_find(&ssp.rndr->pitems.rtargets.buffer_id_map, src_target->target_id);
                    dst_target->b = b_hndl ? b_hndl->val : rbuffer_target_handle{};
                }
                else {
                    auto t_hndl = hmap_find(&ssp.rndr->pitems.rtargets.texture_id_map, src_target->target_id);
                    dst_target->t.hndl = t_hndl ? t_hndl->val : rtexture_target_handle{};
                    dst_target->t.clear_val.type = mpass_clear_value::COLOR_TYPE_FLOAT;
                    dst_target->t.clear_val.depth = src_target->clear_val.depth;
                    dst_target->t.clear_val.stencil = src_target->clear_val.stencil;
                    dst_target->t.clear_val.fc = src_target->clear_val.color;
                }
            }
        }
        ++ss->viewport_ss_count;
    }

    // Transform updates
    ss->tf_update_count = bitset_count(tf_tbl->entries.size, tf_tbl->sys.render_dirty.data);
    ss->tf_updates = mem_alloc<transform_ss_update>(&ss->arena, ss->tf_update_count);
    idx_t tf_update_i{0};
    for (idx_t rdirty_entry_i{0}; rdirty_entry_i < tf_tbl->sys.render_dirty.size; ++rdirty_entry_i) {
        u64 word = tf_tbl->sys.render_dirty[rdirty_entry_i];
        while (word) {
            u32 bit = ctz(word);
            idx_t tf_ind = (rdirty_entry_i << BITSET_SHIFT<u64>)+bit;
            auto src = get_comp(*tf_tbl, tf_ind);
            auto dst = &ss->tf_updates[tf_update_i];

            dst->prev_step = src->prev_world;
            dst->cur_step = src->world;
            dst->hndl = src->rhndl;
            dst->step = src->step_updated;

            auto tssbo = &ssp.rndr->desc_info.transform_ssbo;
            dst->ssbo_user_data = nullptr;
            if (tssbo->user_data_sz > 0) {
                asrt(tssbo->capture_user_data_func);
                dst->ssbo_user_data = mem_alloc(tssbo->user_data_sz, &ss->arena);
                tssbo->capture_user_data_func(dst->ssbo_user_data, src);
            }

            unset_flags(word, make_flag(bit));
            ++tf_update_i;
        }
    }
    asrt(tf_update_i == ss->tf_update_count);

    // Transform removals
    ss->tf_remove_count = tf_tbl->sys.pending_removes.size;
    ss->tf_removes = mem_alloc<transform_ss_removal>(&ss->arena, ss->tf_remove_count);
    for (u32 i = 0; i < ss->tf_remove_count; ++i) {
        auto src = &tf_tbl->sys.pending_removes[i];
        auto dst = &ss->tf_removes[i];
        dst->rhndl = src->rhndl;
        dst->step = src->step;
    }

    // Drawable updates
    auto sm_tbl = get_static_mesh_tbl(ssp.sr->cdb);
    auto matp = get_material_pool(*ssp.cg);
    auto geoms = get_geometry_pool(*ssp.cg);

    ss->draw_update_count = sm_tbl->entries.size;
    ss->draw_updates = mem_alloc<drawable_ss_update>(&ss->arena, ss->draw_update_count);
    for (u32 i = 0; i < ss->draw_update_count; ++i) {
        auto src_sm = &sm_tbl->entries[i];
        auto src_tf_idx = find_transform(*tf_tbl, src_sm->entity);
        auto src_tf = get_transform(*tf_tbl, src_tf_idx);
        auto geom = find_geometry(*geoms, src_sm->geom_id);

        if (!is_valid(geom)) {
            wlog("Static model at idx %u's geometry %s was not found", i, ls(src_sm->geom_id));
        }

        auto dst = &ss->draw_updates[i];
        dst->d.layers = src_sm->layers;
        dst->d.tform = src_tf->rhndl;
        dst->hndl = src_sm->rhndl;

        // If this assert fires we need to increase our capacity or investigate this static model and see what's up
        asrt(src_sm->mat_mapping.size <= dst->d.items.capacity);

        // Go through each material to submesh slot pair and get the material render handle and the correct submesh
        // index from the material slot for each pair.
        dst->d.items.size = 0;
        for (u32 smi = 0; smi < src_sm->mat_mapping.size && is_valid(geom); ++smi) {
            auto src_item = &src_sm->mat_mapping[smi];
            auto cur_mat = find_material(*matp, src_item->mat_id);
            if (!is_valid(cur_mat)) {
                wlog("Skipping drawable material %s assigned to submesh slot %u as no material was found",
                     ls(src_item->mat_id),
                     src_item->sm_mat_slot);
                continue;
            }

            auto dst_item = &dst->d.items[dst->d.items.size];
            dst_item->geom = geom.item->rhndl;
            dst_item->mat = cur_mat.item->rhndl;
            dst_item->subgeom = find_subgeom_by_mat_slot(geom.item, src_item->sm_mat_slot);
            if (dst_item->subgeom == INVALID_IDX) {
                wlog("Skipping drawable material %s assigned to submesh slot %u - material found but not submesh slot",
                     ls(src_item->mat_id),
                     src_item->sm_mat_slot);
                continue;
            }

            ++dst->d.items.size;
        }
    }
}

void build_snapshot(platform_snapshot *ss, const build_platform_snapshot_params &ssp)
{
    ss->frame = ssp.frame;
    ss->dt = ssp.dt;
    ss->elapsed = ssp.elapsed;
    ss->window_pixel_size = ssp.window_pixel_size;
}

} // namespace nslib
