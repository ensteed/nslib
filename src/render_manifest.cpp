#include "platform.h"
#include "vkr_utils.h"
#include "render_manifest_draw_params.h"
#ifdef USE_IMGUI
    #include "third_party/imgui/imgui.h"
    #include "third_party/imgui/imgui_impl_vulkan.h"
#endif

namespace nslib
{

enum pline_dstate_update_flag
{
    PLINE_DSTATE_UPDATE_NONE = 0,
    PLINE_DSTATE_UPDATE_CULL_MODE = make_flag<u32>(0),
    PLINE_DSTATE_UPDATE_FRONT_FACE = make_flag<u32>(1),
    PLINE_DSTATE_UPDATE_STENCIL_TEST_ENABLE = make_flag<u32>(2),
    PLINE_DSTATE_UPDATE_STENCIL_OP_FRONT = make_flag<u32>(3),
    PLINE_DSTATE_UPDATE_STENCIL_OP_BACK = make_flag<u32>(4),
    PLINE_DSTATE_UPDATE_STENCIL_COMPARE_MASK_FRONT = make_flag<u32>(5),
    PLINE_DSTATE_UPDATE_STENCIL_COMPARE_MASK_BACK = make_flag<u32>(6),
    PLINE_DSTATE_UPDATE_STENCIL_WRITE_MASK_FRONT = make_flag<u32>(7),
    PLINE_DSTATE_UPDATE_STENCIL_WRITE_MASK_BACK = make_flag<u32>(8),
    PLINE_DSTATE_UPDATE_STENCIL_REFERENCE_FRONT = make_flag<u32>(9),
    PLINE_DSTATE_UPDATE_STENCIL_REFERENCE_BACK = make_flag<u32>(10),
    PLINE_DSTATE_UPDATE_DEPTH_BIAS = make_flag<u32>(11),
    PLINE_DSTATE_UPDATE_BLEND_CONSTANTS = make_flag<u32>(12),
    PLINE_DSTATE_UPDATE_ALL = PLINE_DSTATE_UPDATE_CULL_MODE | PLINE_DSTATE_UPDATE_FRONT_FACE | PLINE_DSTATE_UPDATE_STENCIL_TEST_ENABLE |
                              PLINE_DSTATE_UPDATE_STENCIL_OP_FRONT | PLINE_DSTATE_UPDATE_STENCIL_OP_BACK |
                              PLINE_DSTATE_UPDATE_STENCIL_COMPARE_MASK_FRONT | PLINE_DSTATE_UPDATE_STENCIL_COMPARE_MASK_BACK |
                              PLINE_DSTATE_UPDATE_STENCIL_WRITE_MASK_FRONT | PLINE_DSTATE_UPDATE_STENCIL_WRITE_MASK_BACK |
                              PLINE_DSTATE_UPDATE_STENCIL_REFERENCE_FRONT | PLINE_DSTATE_UPDATE_STENCIL_REFERENCE_BACK |
                              PLINE_DSTATE_UPDATE_DEPTH_BIAS | PLINE_DSTATE_UPDATE_BLEND_CONSTANTS,
};

enum mdraw_sort_key_shift : u32
{
    MDRAW_SORT_KEY_SHIFT_SUBGEOM = 0,
    MDRAW_SORT_KEY_SHIFT_GEOM = 8,
    MDRAW_SORT_KEY_SHIFT_MAT = 32,
    MDRAW_SORT_KEY_SHIFT_PL = 48,
};

enum mdraw_sort_key_mask : u64
{
    MDRAW_SORT_KEY_MASK_SUBGEOM = 0xffull,
    MDRAW_SORT_KEY_MASK_GEOM = 0xffffffull,
    MDRAW_SORT_KEY_MASK_MAT = 0xffffull,
    MDRAW_SORT_KEY_MASK_PL = 0xffffull,
};

intern u64 pack_mdraw_sort_key(const mdraw_call &dc)
{
    asrt(((u64)dc.subgeom & ~MDRAW_SORT_KEY_MASK_SUBGEOM) == 0);
    asrt(((u64)dc.geom & ~MDRAW_SORT_KEY_MASK_GEOM) == 0);
    asrt(((u64)dc.mat & ~MDRAW_SORT_KEY_MASK_MAT) == 0);
    asrt(((u64)dc.pl & ~MDRAW_SORT_KEY_MASK_PL) == 0);

    return ((u64)dc.pl << MDRAW_SORT_KEY_SHIFT_PL) | ((u64)dc.mat << MDRAW_SORT_KEY_SHIFT_MAT) |
           ((u64)dc.geom << MDRAW_SORT_KEY_SHIFT_GEOM) | ((u64)dc.subgeom << MDRAW_SORT_KEY_SHIFT_SUBGEOM);
}

intern void setup_pline_dynamic_state(VkCommandBuffer cb, const vkr_eds1_fptrs &fns, const mdraw_call &dc, track_rdraw_dyn_state *state)
{
    // Early out if material and pipeline didn't change
    if (dc.pl == state->last_pline && dc.mat == state->last_material) return;
    bool state_valid = is_valid(state->last_pline);
    u32 state_update_mask = state_valid ? PLINE_DSTATE_UPDATE_NONE : PLINE_DSTATE_UPDATE_ALL;

    VkCullModeFlags cur_cm = get_vk_cullmode(dc.dstate.dflags);
    VkFrontFace cur_ff = get_vk_front_face(dc.dstate.ffw);
    VkBool32 cur_stest_enable = test_flags(dc.dstate.dflags, RTECHNIQUE_DYN_STATE_FLAG_STENCIL_TEST);

    VkStencilOpState cur_st_opstate_front{};
    fill_vk_stencil_op_state(&cur_st_opstate_front, dc.dstate.stencil_front);

    VkStencilOpState cur_st_opstate_back{};
    fill_vk_stencil_op_state(&cur_st_opstate_back, dc.dstate.stencil_back);

    if (state_valid) {
        VkCullModeFlags prev_cm = get_vk_cullmode(state->dstate.dflags);
        VkFrontFace prev_ff = get_vk_front_face(state->dstate.ffw);
        VkBool32 prev_stest_enable = test_flags(state->dstate.dflags, RTECHNIQUE_DYN_STATE_FLAG_STENCIL_TEST);

        VkStencilOpState prev_st_opstate_front{};
        fill_vk_stencil_op_state(&prev_st_opstate_front, state->dstate.stencil_front);

        VkStencilOpState prev_st_opstate_back{};
        fill_vk_stencil_op_state(&prev_st_opstate_back, state->dstate.stencil_back);

        state_update_mask |= (prev_cm != cur_cm) ? PLINE_DSTATE_UPDATE_CULL_MODE : PLINE_DSTATE_UPDATE_NONE;

        state_update_mask |= (prev_ff != cur_ff) ? PLINE_DSTATE_UPDATE_FRONT_FACE : PLINE_DSTATE_UPDATE_NONE;

        state_update_mask |= (prev_stest_enable != cur_stest_enable) ? PLINE_DSTATE_UPDATE_STENCIL_TEST_ENABLE : PLINE_DSTATE_UPDATE_NONE;

        state_update_mask |=
            (prev_st_opstate_front.failOp != cur_st_opstate_front.failOp || prev_st_opstate_front.passOp != cur_st_opstate_front.passOp ||
             prev_st_opstate_front.depthFailOp != cur_st_opstate_front.depthFailOp ||
             prev_st_opstate_front.compareOp != cur_st_opstate_front.compareOp)
                ? PLINE_DSTATE_UPDATE_STENCIL_OP_FRONT
                : PLINE_DSTATE_UPDATE_NONE;

        state_update_mask |=
            (prev_st_opstate_back.failOp != cur_st_opstate_back.failOp || prev_st_opstate_back.passOp != cur_st_opstate_back.passOp ||
             prev_st_opstate_back.depthFailOp != cur_st_opstate_back.depthFailOp ||
             prev_st_opstate_back.compareOp != cur_st_opstate_back.compareOp)
                ? PLINE_DSTATE_UPDATE_STENCIL_OP_BACK
                : PLINE_DSTATE_UPDATE_NONE;

        state_update_mask |= (prev_st_opstate_front.compareMask != cur_st_opstate_front.compareMask)
                                 ? PLINE_DSTATE_UPDATE_STENCIL_COMPARE_MASK_FRONT
                                 : PLINE_DSTATE_UPDATE_NONE;

        state_update_mask |= (prev_st_opstate_back.compareMask != cur_st_opstate_back.compareMask)
                                 ? PLINE_DSTATE_UPDATE_STENCIL_COMPARE_MASK_BACK
                                 : PLINE_DSTATE_UPDATE_NONE;

        state_update_mask |= (prev_st_opstate_front.writeMask != cur_st_opstate_front.writeMask)
                                 ? PLINE_DSTATE_UPDATE_STENCIL_WRITE_MASK_FRONT
                                 : PLINE_DSTATE_UPDATE_NONE;

        state_update_mask |= (prev_st_opstate_back.writeMask != cur_st_opstate_back.writeMask) ? PLINE_DSTATE_UPDATE_STENCIL_WRITE_MASK_BACK
                                                                                               : PLINE_DSTATE_UPDATE_NONE;

        state_update_mask |= (prev_st_opstate_front.reference != cur_st_opstate_front.reference) ? PLINE_DSTATE_UPDATE_STENCIL_REFERENCE_FRONT
                                                                                                 : PLINE_DSTATE_UPDATE_NONE;

        state_update_mask |= (prev_st_opstate_back.reference != cur_st_opstate_back.reference) ? PLINE_DSTATE_UPDATE_STENCIL_REFERENCE_BACK
                                                                                               : PLINE_DSTATE_UPDATE_NONE;

        state_update_mask |= (state->dstate.depth_b != dc.dstate.depth_b) ? PLINE_DSTATE_UPDATE_DEPTH_BIAS : PLINE_DSTATE_UPDATE_NONE;

        state_update_mask |=
            (state->dstate.blend_consts != dc.dstate.blend_consts) ? PLINE_DSTATE_UPDATE_BLEND_CONSTANTS : PLINE_DSTATE_UPDATE_NONE;
    }

    if (test_flags(state_update_mask, PLINE_DSTATE_UPDATE_CULL_MODE)) {
        fns.vkCmdSetCullMode(cb, cur_cm);
    }

    if (test_flags(state_update_mask, PLINE_DSTATE_UPDATE_FRONT_FACE)) {
        fns.vkCmdSetFrontFace(cb, cur_ff);
    }

    if (test_flags(state_update_mask, PLINE_DSTATE_UPDATE_STENCIL_TEST_ENABLE)) {
        fns.vkCmdSetStencilTestEnable(cb, cur_stest_enable);
    }

    if (test_flags(state_update_mask, PLINE_DSTATE_UPDATE_STENCIL_OP_FRONT)) {
        fns.vkCmdSetStencilOp(cb,
                              VK_STENCIL_FACE_FRONT_BIT,
                              cur_st_opstate_front.failOp,
                              cur_st_opstate_front.passOp,
                              cur_st_opstate_front.depthFailOp,
                              cur_st_opstate_front.compareOp);
    }

    if (test_flags(state_update_mask, PLINE_DSTATE_UPDATE_STENCIL_OP_BACK)) {
        fns.vkCmdSetStencilOp(cb,
                              VK_STENCIL_FACE_BACK_BIT,
                              cur_st_opstate_back.failOp,
                              cur_st_opstate_back.passOp,
                              cur_st_opstate_back.depthFailOp,
                              cur_st_opstate_back.compareOp);
    }

    if (test_flags(state_update_mask, PLINE_DSTATE_UPDATE_STENCIL_COMPARE_MASK_FRONT)) {
        vkCmdSetStencilCompareMask(cb, VK_STENCIL_FACE_FRONT_BIT, dc.dstate.stencil_front.comp_mask);
    }

    if (test_flags(state_update_mask, PLINE_DSTATE_UPDATE_STENCIL_COMPARE_MASK_BACK)) {
        vkCmdSetStencilCompareMask(cb, VK_STENCIL_FACE_BACK_BIT, dc.dstate.stencil_back.comp_mask);
    }

    if (test_flags(state_update_mask, PLINE_DSTATE_UPDATE_STENCIL_WRITE_MASK_FRONT)) {
        vkCmdSetStencilWriteMask(cb, VK_STENCIL_FACE_FRONT_BIT, dc.dstate.stencil_front.write_mask);
    }

    if (test_flags(state_update_mask, PLINE_DSTATE_UPDATE_STENCIL_WRITE_MASK_BACK)) {
        vkCmdSetStencilWriteMask(cb, VK_STENCIL_FACE_BACK_BIT, dc.dstate.stencil_back.write_mask);
    }

    if (test_flags(state_update_mask, PLINE_DSTATE_UPDATE_STENCIL_REFERENCE_FRONT)) {
        vkCmdSetStencilReference(cb, VK_STENCIL_FACE_FRONT_BIT, dc.dstate.stencil_front.ref);
    }

    if (test_flags(state_update_mask, PLINE_DSTATE_UPDATE_STENCIL_REFERENCE_BACK)) {
        vkCmdSetStencilReference(cb, VK_STENCIL_FACE_BACK_BIT, dc.dstate.stencil_back.ref);
    }

    if (test_flags(state_update_mask, PLINE_DSTATE_UPDATE_DEPTH_BIAS)) {
        vkCmdSetDepthBias(cb, dc.dstate.depth_b.const_factor, dc.dstate.depth_b.slope_factor, dc.dstate.depth_b.clamp);
    }

    if (test_flags(state_update_mask, PLINE_DSTATE_UPDATE_BLEND_CONSTANTS)) {
        vkCmdSetBlendConstants(cb, dc.dstate.blend_consts.data);
    }
    state->dstate = dc.dstate;
    state->last_pline = dc.pl;
    state->last_material = dc.mat;
}

void draw_geometry(const render_job_cb_params &p, const void *)
{
    asrt(p.mp);
    asrt(p.mv);
    asrt(p.fb);
    asrt(p.geometry);
    asrt(p.materials);
    asrt(p.plines);
    asrt(p.geom_gp);
    asrt(p.desc_info);
    asrt(p.dyn_state);
    asrt(p.dcs);
    asrt(p.instanced_dcs);
    asrt(p.fns);

    VkCommandBuffer cb = (VkCommandBuffer)p.cmd_buf;
    // VIEWPORT
    VkViewport viewport = (p.mv->vmeta.vp_size_mode == rect_size_mode::NORMALIZED)
                              ? get_vk_viewport(p.mv->vmeta.vp, p.mv->vmeta.vp_depth_min_max, p.fb->meta.dims)
                              : get_vk_viewport(p.mv->vmeta.vp, p.mv->vmeta.vp_depth_min_max);
    vkCmdSetViewport(cb, 0, 1, &viewport);

    // SCISSOR
    VkRect2D scissor = (p.mv->vmeta.scissor_size_mode == rect_size_mode::NORMALIZED)
                           ? get_vk_rect_from_normalized(p.mv->vmeta.norm_scissor, p.fb->meta.dims)
                           : get_vk_rect(p.mv->vmeta.scissor);
    vkCmdSetScissor(cb, 0, 1, &scissor);

    // Bind pass vert/indice buffers
    VkBuffer vbufs[VKR_MAX_VERT_BINDINGS * MAX_GEOMETRY_LAYOUT_COUNT]{};
    VkDeviceSize offsets[VKR_MAX_VERT_BINDINGS * MAX_GEOMETRY_LAYOUT_COUNT]{};
    u32 bi_count{0};
    for (u32 i = 0; i < p.geom_gp->layouts.size; ++i) {
        for (u32 j = 0; j < p.geom_gp->layouts[i].vert_streams.size; ++j, ++bi_count) {
            vbufs[bi_count] = p.geom_gp->layouts[i].vert_streams[j].buffer.hndl;
            offsets[bi_count] = 0;
        }
    }
    vkCmdBindVertexBuffers(cb, 0, bi_count, vbufs, offsets);
    vkCmdBindIndexBuffer(cb, p.geom_gp->indice_stream.buffer.hndl, 0, get_vk_index_type(sizeof(ind_t)));

    // Bind global descriptor sets
    VkDescriptorSet desc_sets[RDSET_LAYOUT_COUNT]{};
    desc_sets[RDSET_LAYOUT_MAIN_DATA] = p.desc_info->main_data[p.fif];
    desc_sets[RDSET_LAYOUT_IMAGES] = p.desc_info->images;
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, p.desc_info->pline_layout, 0, RDSET_LAYOUT_COUNT, desc_sets, 0, nullptr);

    u32 inst_draw_id = p.job_instance_offset;
    for (u32 dci = 0; dci < p.instanced_dcs->size; ++dci) {
        const mdraw_call *dc = &(*p.dcs)[(*p.instanced_dcs)[dci]];
        const rgeom_info *geom = &p.geometry->slots[dc->geom].item;
        const rmaterial_info *mat = &p.materials->slots[dc->mat].item;
        const rpipeline_entry *pl = &p.plines->items.slots[dc->pl].item;
        if (p.dyn_state->last_pline != dc->pl) {
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, (VkPipeline)pl->gpu_d);
        }
        setup_pline_dynamic_state(cb, *p.fns, *dc, p.dyn_state);

        const rsubgeom_range *cur_r = &geom->subgeom_vert_ind_counts[dc->subgeom];
        u32 voffset = geom->vert_offset;
        u32 ioffset = geom->ind_offset + cur_r->offset;
        vkCmdDrawIndexed(cb, cur_r->count, dc->inst_count, ioffset, voffset, inst_draw_id);

        inst_draw_id += dc->inst_count;
    }
}

#if defined USE_IMGUI
void draw_imgui(const render_job_cb_params &p, const void *)
{
    if (!p.pf_ss || !p.pf_ss->imgui_data) return;
    auto img_data = (ImDrawData *)p.pf_ss->imgui_data;
    ImGui_ImplVulkan_RenderDrawData(img_data, (VkCommandBuffer)p.cmd_buf);
}
#endif

// We can let this "leak" as it doesn't leak due to using frame linear allocator
rmanifest *create_manifest(const create_rmanifest_params &p)
{
    rmanifest *m = mem_calloc<rmanifest>(1, &p.rndr->manifest_flinear);
    m->rndr = p.rndr;
    m->fif = p.fif;
    m->sim_step = p.sim_step;
    m->sim_fixed_dt_ns = p.sim_fixed_dt_ns;
    m->sim_real_dt_ns = p.sim_real_dt_ns;
    m->sim_step_anchor_ns = p.sim_step_anchor_ns;
    m->ssbo_user_data = p.ssbo_user_data;
    arr_init(&m->jobs, &p.rndr->manifest_flinear, m->rndr->mmax.render_jobs);
    arr_init(&m->passes, &p.rndr->manifest_flinear, m->rndr->mmax.passes);
    arr_init(&m->views, &p.rndr->manifest_flinear, m->rndr->mmax.views);

    // Initialize our manifest textures and buffers with the global ones (well, globabl to the renderer)
    arr_init(&m->textures, &p.rndr->manifest_flinear);
    arr_resize(&m->textures, p.rndr->pitems.rtargets.textures.slots.size);
    for (u32 i = 0; i < m->textures.size; ++i) {
        m->textures[i] = p.rndr->pitems.rtargets.textures.slots[i].item.frames[m->fif];
    }

    // Buffers
    arr_init(&m->buffers, &p.rndr->manifest_flinear);
    arr_resize(&m->buffers, p.rndr->pitems.rtargets.buffers.slots.size);
    for (u32 i = 0; i < m->buffers.size; ++i) {
        m->buffers[i] = p.rndr->pitems.rtargets.buffers.slots[i].item.frames[m->fif];
    }

    return m;
}

intern u64 hash_framebuffer_config(const vkr_framebuffer_cfg &cfg)
{
    u64 h = 0;
    hash_combine(&h, hash_type(&cfg.meta, sizeof(cfg.meta)));
    hash_combine(&h, hash_type(cfg.atts, cfg.att_count * sizeof(VkImageView)));
    return h;
}

intern const vkr_framebuffer *get_or_create_framebuffer(renderer *rndr,
                                                        VkClearValue *cv,
                                                        sizet *cv_size,
                                                        VkRenderPass vk_rpass,
                                                        const mpass &mp,
                                                        const rbp_pass &rbp_pass,
                                                        const rmanifest &m,
                                                        u32 fif)
{
    //////////////////
    // Build config //
    //////////////////
    VkImageView atts[VKR_MAX_FRAMEBUFFER_ATTACHMENT_COUNT]{};
    vkr_framebuffer_cfg cfg{};
    cfg.meta.layers = 1;
    cfg.meta.rpass = vk_rpass;
    cfg.meta.dims = mp.dims;

    // The slot attachments might not be in the same order - ie slot 0 -> att 3, slot 1 -> att 1, slot 2 -> no att, slot
    // 3 ->att 0, slot 4 -> att 2, so we set the cfg att count to the highest att ind we find + 1. But we keep track of
    // the att_cnt also so we can assert that att_cnt == cfg.att_count at the end - so this is purely for debug info basically
    u32 att_cnt{0};

    for (u32 si = 0; si < mp.slot_assignments.size; ++si) {
        auto cur_sl = &mp.slot_assignments[si];
        // If is attachment, we add to framebuffer
        u32 att_ind = rbp_pass.slots[si].att_ind;
        if (is_valid(att_ind)) {
            asrt(att_ind < VKR_MAX_FRAMEBUFFER_ATTACHMENT_COUNT);
            const rtexture_target_fif *cur_t = &m.textures[cur_sl->t.hndl.sid.si];
            if (att_ind >= cfg.att_count) {
                cfg.att_count = att_ind + 1;
            }
            atts[att_ind] = cur_t->view;

            // Set clear value
            rformat tex_format = get_rformat(cur_t->image.format);
            cv[*cv_size] = get_vk_clear_value(cur_sl->t.clear_val, tex_format);
            ++(*cv_size);
            ++att_cnt;
        }
    }
    asrt(cfg.att_count == att_cnt);
    cfg.atts = atts;

    ///////////////////
    // Create or get //
    ///////////////////
    key_t key = hash_framebuffer_config(cfg);
    auto fiter = hmap_find(&rndr->fb_cache.key_lut, key);
    if (fiter) {
        auto slitem = get_slot_item(&rndr->fb_cache.items, fiter->val);
        asrt(slitem);
        return &slitem->gpu_d;
    }
    ilog("Creating new framebuffer for unique hash %lu", key);
    auto new_slot = acquire_slot(&rndr->fb_cache.items);
    asrt(is_valid(new_slot) && "Out of framebuffer slots");
    int result = vkr_init_framebuffer(&new_slot.item->gpu_d, cfg, &rndr->vk);
    asrt(result == err_code::VKR_NO_ERROR);
    hmap_insert(&rndr->fb_cache.key_lut, key, new_slot.hndl);
    return &new_slot.item->gpu_d;
}

struct rbp_slot_usage_info
{
    const rbp_resource_requirement *first{};
    const rbp_resource_requirement *last{};
};

intern void gather_pass_slot_usage_info(rbp_slot_usage_info *infos, const rbp_pass &rbpp)
{
    // Record first/last requirement per slot so we can place a single pre-pass barrier and finalize state post-pass.
    for (u32 subi = 0; subi < rbpp.subpasses.size; ++subi) {
        const rbp_subpass *sub = &rbpp.subpasses[subi];
        for (u32 resi = 0; resi < sub->resources.size; ++resi) {
            const rbp_resource_requirement *req = &sub->resources[resi];
            asrt(req->slot_ind < rbpp.slots.size);
            rbp_slot_usage_info *info = &infos[req->slot_ind];
            if (!info->first) info->first = req;
            info->last = req;
        }
    }
}

intern rtexture_state get_required_texture_state(const rbp_pass &rbpp, const rbp_resource_requirement &req, const rtexture_state &cur_st)
{
    rtexture_state req_st{};
    bool is_att = is_usage_attachment(rbpp.slots[req.slot_ind].usage);
    req_st.layout = is_att ? get_baked_initial_vk_layout(rbpp, req) : get_vk_layout_from_requirement(rbpp, req, false);
    bool undef = (req_st.layout == VK_IMAGE_LAYOUT_UNDEFINED);
    if (undef) req_st.layout = cur_st.layout;
    req_st.access = (is_att && undef) ? VK_ACCESS_NONE : get_vk_access_from_requirement(rbpp, req);
    req_st.stage = (is_att && undef) ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT : get_vk_stage_from_requirement(rbpp, req);
    return req_st;
}

intern rtexture_state get_updated_texture_state(const rbp_pass &rbpp, const rbp_resource_requirement &req)
{
    rtexture_state updated{};
    bool is_attachment = is_usage_attachment(rbpp.slots[req.slot_ind].usage);
    updated.layout = get_vk_layout_from_requirement(rbpp, req, is_attachment);
    updated.access = get_vk_access_from_requirement(rbpp, req);
    updated.stage = get_vk_stage_from_requirement(rbpp, req);
    return updated;
}

intern rbuffer_state get_updated_buffer_state(const rbp_pass &rbpp, const rbp_resource_requirement &req)
{
    rbuffer_state updated{};
    updated.access = get_vk_access_from_requirement(rbpp, req);
    updated.stage = get_vk_stage_from_requirement(rbpp, req);
    return updated;
}

intern void emit_manifest_pass_barriers(rmanifest *m, const rbp_pass &rbpp, idx_t rjid, VkCommandBuffer buf, u32 fif)
{
    const mrender_job &rj = m->jobs[rjid];
    const mpass &mp = m->passes[rj.mp];

    rbp_slot_usage_info slot_usage[MAX_BP_PASS_SLOT_COUNT]{};
    gather_pass_slot_usage_info(slot_usage, rbpp);

    static_array<VkImageMemoryBarrier, MAX_BP_PASS_SLOT_COUNT> image_barriers{};
    static_array<VkBufferMemoryBarrier, MAX_BP_PASS_SLOT_COUNT> buffer_barriers{};
    VkPipelineStageFlags src_stage_mask = 0;
    VkPipelineStageFlags dst_stage_mask = 0;

    for (u32 slot_ind = 0; slot_ind < rbpp.slots.size; ++slot_ind) {
        const rbp_resource_requirement *first = slot_usage[slot_ind].first;
        if (!first) {
            continue;
        }

        const mpass_slot_assignment &assignment = mp.slot_assignments[slot_ind];
        if (assignment.type == mslot_target_type::TEXTURE) {
            asrt(is_valid(assignment.t.hndl));
            asrt(assignment.t.hndl.sid.si < m->textures.size);
            auto cur_t = &m->textures[assignment.t.hndl.sid.si];
            rtexture_state *cur_st = &cur_t->state;
            rtexture_state req_st = get_required_texture_state(rbpp, *first, *cur_st);

            bool use_bookends = rbpp.use_subpass_bookends && is_usage_attachment(rbpp.slots[slot_ind].usage);
            bool layout_mismatch = cur_st->layout != req_st.layout && req_st.layout != VK_IMAGE_LAYOUT_UNDEFINED;
            bool access_stage_mismatch = cur_st->access != req_st.access || cur_st->stage != req_st.stage;
            // Bookend dependencies cover external memory visibility for attachments. We still need a barrier
            // for layout transitions when the current layout doesn't match the render pass initial layout.
            if (layout_mismatch || (!use_bookends && access_stage_mismatch)) {
#ifdef LOG_IMAGE_MEM_BARRIER
                ilog("%s: cur{l:%d a:%d s:%d}  req{l:%d a:%d s:%d}",
                     cur_t->name,
                     cur_st->layout,
                     cur_st->access,
                     cur_st->stage,
                     req_st.layout,
                     req_st.access,
                     req_st.stage);
#endif

                // Single barrier per resource into the first required state for this pass.
                VkImageMemoryBarrier barrier{};
                barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
                barrier.oldLayout = cur_st->layout;
                barrier.newLayout = req_st.layout;
                barrier.srcAccessMask = cur_st->access;
                barrier.dstAccessMask = req_st.access;
                barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                barrier.image = cur_t->image.hndl;
                barrier.subresourceRange = cur_t->iv_cfg->srange;
                arr_push_back(&image_barriers, barrier);

                src_stage_mask |= normalize_vk_stage_mask(cur_st->stage);
                dst_stage_mask |= normalize_vk_stage_mask(req_st.stage);
            }
            // Keep the manifest in sync so later passes see the in-pass state even if no barrier was needed.
            *cur_st = req_st;
        }
        else if (assignment.type == mslot_target_type::BUFFER) {
            asrt(is_valid(assignment.b));
            asrt(assignment.b.sid.si < m->buffers.size);
            auto cur_b = &m->buffers[assignment.b.sid.si];
            rbuffer_state *cur_st = &cur_b->state;
            rbuffer_state req_st = get_updated_buffer_state(rbpp, *first);

            if (cur_st->access != req_st.access || cur_st->stage != req_st.stage) {
#ifdef LOG_BUFFER_MEM_BARRIER
                ilog("%s: cur{a:%d s:%d}  req{a:%d s:%d}", cur_b->name, cur_st->access, cur_st->stage, req_st.access, req_st.stage);
#endif

                // Single barrier per resource into the first required state for this pass.
                VkBufferMemoryBarrier barrier{};
                barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
                barrier.srcAccessMask = cur_st->access;
                barrier.dstAccessMask = req_st.access;
                barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                barrier.buffer = cur_b->buffer.hndl;
                barrier.offset = 0;
                barrier.size = VK_WHOLE_SIZE;
                arr_push_back(&buffer_barriers, barrier);

                src_stage_mask |= normalize_vk_stage_mask(cur_st->stage);
                dst_stage_mask |= normalize_vk_stage_mask(req_st.stage);
            }
            // Keep the manifest in sync so later passes see the in-pass state even if no barrier was needed.
            *cur_st = req_st;
        }
    }

    if (image_barriers.size > 0 || buffer_barriers.size > 0) {
        // Collapse all barriers into a single pipeline barrier for this pass.
        if (src_stage_mask == 0) {
            src_stage_mask = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        }
        if (dst_stage_mask == 0) {
            dst_stage_mask = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
        }
#if defined(LOG_PIPELINE_BARRIER)
        ilog("Emit pre pass barrier (pi %u from type %s) for rj %u with %u im and %u buf barriers (src:%d dst:%d)",
             rj.pid,
             rbpp.name,
             rjid,
             image_barriers.size,
             buffer_barriers.size,
             src_stage_mask,
             dst_stage_mask);
#endif
        vkCmdPipelineBarrier(buf,
                             src_stage_mask,
                             dst_stage_mask,
                             0,
                             0,
                             nullptr,
                             (u32)buffer_barriers.size,
                             buffer_barriers.data,
                             (u32)image_barriers.size,
                             image_barriers.data);
    }
}

intern void update_manifest_pass_states(rmanifest *m, const rbp_pass &rbp_pass, const mpass &mp, u32 fif)
{
    rbp_slot_usage_info slot_usage[MAX_BP_PASS_SLOT_COUNT]{};
    gather_pass_slot_usage_info(slot_usage, rbp_pass);

    for (u32 slot_ind = 0; slot_ind < rbp_pass.slots.size; ++slot_ind) {
        const rbp_resource_requirement *last = slot_usage[slot_ind].last;
        const mpass_slot_assignment &assignment = mp.slot_assignments[slot_ind];
        if (assignment.type == mslot_target_type::TEXTURE) {
            // Final state after the pass completes (attachments use final layout).
            asrt(is_valid(assignment.t.hndl));
            asrt(assignment.t.hndl.sid.si < m->textures.size);
            m->textures[assignment.t.hndl.sid.si].state = get_updated_texture_state(rbp_pass, *last);
        }
        else if (assignment.type == mslot_target_type::BUFFER) {
            // Final buffer access/stage after the pass completes.
            asrt(is_valid(assignment.b));
            asrt(assignment.b.sid.si < m->buffers.size);
            m->buffers[assignment.b.sid.si].state = get_updated_buffer_state(rbp_pass, *last);
        }
    }
}

intern void update_global_target_state(rmanifest *m, u32 fif)
{
    for (u32 i = 0; i < m->textures.size; ++i) {
        m->rndr->pitems.rtargets.textures.slots[i].item.frames[fif].state = m->textures[i].state;
    }
    for (u32 i = 0; i < m->buffers.size; ++i) {
        m->rndr->pitems.rtargets.buffers.slots[i].item.frames[fif].state = m->buffers[i].state;
    }
}

intern void sort_and_collapse_draw_list(mrender_job *rjob)
{
    sizet n = rjob->dcs.size;
    if (n == 0) return;

    // Initialize the index array - a single draw call is trivially sorted so we skip the radix passes entirely and go
    // straight to the collapse below
    u32 *src = rjob->sorted_dcs.data;
    for (u32 i = 0; i < n; ++i)
        src[i] = i;

    if (n > 1) {
        u32 *tmp = rjob->instanced_dcs.data;
        for (u32 byte = 0; byte < 8; ++byte) {
            u32 shift = byte * 8;

            u32 counts[256]{};
            for (sizet i = 0; i < n; ++i)
                ++counts[(u8)(rjob->dcs.data[src[i]].sort_key >> shift)];

            u32 total = 0;
            for (u32 b = 0; b < 256; ++b) {
                u32 c = counts[b];
                counts[b] = total;
                total += c;
            }

            for (sizet i = 0; i < n; ++i)
                tmp[counts[(u8)(rjob->dcs.data[src[i]].sort_key >> shift)]++] = src[i];

            u32 *swap = src;
            src = tmp;
            tmp = swap;
        }

        // src is the final sorted index array (8 swaps = even, so src == original alloc). If the pass count ever
        // becomes variable this stops being a no-op - an odd number of swaps leaves src on the instanced_dcs buffer,
        // which the collapse below is about to overwrite while it reads sorted_dcs
        rjob->sorted_dcs.data = src;
    }
    rjob->sorted_dcs.size = n;

    rjob->instanced_dcs.size = 1;
    rjob->instanced_dcs[0] = rjob->sorted_dcs[0];

    for (u32 i = 1; i < n; ++i) {
        if (rjob->dcs[rjob->sorted_dcs[i]].sort_key != rjob->dcs[rjob->sorted_dcs[i - 1]].sort_key) {
            rjob->instanced_dcs[rjob->instanced_dcs.size] = rjob->sorted_dcs[i];
            ++rjob->instanced_dcs.size;
        }
        else {
            ++rjob->dcs[*arr_back(&rjob->instanced_dcs)].inst_count;
        }
    }
}

intern void update_draw_ssbo(rmanifest *m, mrender_job *cur_rj, u32 job_instance_offset)
{
    sizet blocksz = m->rndr->desc_info.draw_ssbo.block_size;
    for (u32 i = 0; i < cur_rj->sorted_dcs.size; ++i) {
        const mdraw_call &dc = cur_rj->dcs[cur_rj->sorted_dcs[i]];
        sizet buf_offset = blocksz * (m->fif * m->rndr->desc_info.draw_ssbo.fif_block_count + job_instance_offset + i);
        void *dst = (void *)((sizet)m->rndr->desc_info.draw_ssbo.buffer.mem_info.pMappedData + buf_offset);
        mdraw_ssbo_data dd{
            .transform_idx = dc.transform_idx,
            .material = dc.mat,
            .view = cur_rj->mv,
            .pass = cur_rj->mp,
        };
        memcpy(dst, &dd, blocksz);
    }
}

intern void adjust_dims_for_pass(uvec2 *dims, const rmanifest *m, const rbp_pass &rbpp, const mpass_slot_assignment &sa, u32 slot_ind)
{
    // If is attachment we find the least dimension
    u32 att_ind = rbpp.slots[slot_ind].att_ind;
    if (is_valid(att_ind)) {
        const rtexture_target_fif *cur_t = &m->textures[sa.t.hndl.sid.si];

        // Can't use the value from cfg - swapchain images don't have correct data in the cfg field as they were
        // never actually created..
        uvec2 tex_dims = cur_t->image.dims.xy;

        // The frame buffer can only be as big as the smallest texture - so that's what we set it to
        if (dims->x == 0 || tex_dims.x < dims->x) {
            dims->x = tex_dims.x;
        }
        if (dims->y == 0 || tex_dims.y < dims->y) {
            dims->y = tex_dims.y;
        }
    }
}

intern void *get_ssbo_item_block(idx_t item_i, u8 fif, const desc_block_buffer &dbb)
{
    sizet blocksz = dbb.block_size;
    sizet buf_offset = blocksz * (fif * dbb.fif_block_count + item_i);
    return ((u8 *)dbb.buffer.mem_info.pMappedData + buf_offset);
}

intern uvec2 get_mpass_dims(const rmanifest *m, const rbp_pass &rbpp, const mpass_slot_assignment *sa, sizet sa_count)
{
    uvec2 ret{};
    for (u32 si = 0; si < sa_count; ++si) {
        auto cur_sl = &sa[si];
        bool t_cond = cur_sl->type == mslot_target_type::TEXTURE && is_valid(cur_sl->t.hndl);
        bool b_cond = cur_sl->type == mslot_target_type::BUFFER && is_valid(cur_sl->b);
        asrt(t_cond || b_cond);
        adjust_dims_for_pass(&ret, m, rbpp, *cur_sl, si);
    }
    return ret;
}

intern void update_material_bitset(array<u64> *bitset,
                                   rmaterial_ssbo_set_pool *rmats,
                                   u8 cur_fif,
                                   const ssbo_meta<per_material_render_data> *mssbo,
                                   array<u64> *settle_bitset)
{
    for (u32 mat_bitset_entry_i = 0; mat_bitset_entry_i < bitset->size; ++mat_bitset_entry_i) {
        u64 word = (*bitset)[mat_bitset_entry_i];
        while (word) {
            u32 bit = ctz(word);
            idx_t mat_i = (mat_bitset_entry_i << BITSET_SHIFT<u64>)+bit; // mult i by 64
            auto cur_m = &rmats->items.slots[mat_i].item;
            u64 flag = make_flag<u64>(bit);

            auto ssbo_block = get_ssbo_item_block(mat_i, cur_fif, mssbo->d);
            auto ssbo_user_block = get_ssbo_user_data_block(rmats, mat_i, mssbo->user_data_sz);
            per_material_render_data pmd{.textures = cur_m->textures.data, .texture_count = (u32)cur_m->textures.size};
            mssbo->fill_block_func(ssbo_block, pmd, ssbo_user_block);
            for (u8 fif = 0; fif < VKR_MAX_FIF && settle_bitset; ++fif) {
                // We can skip our cur_fif. For transforms we have to include cur_fif because we need to settle prev
                // to cur. Materials don't have prev/cur that need to settle.
                if (fif == cur_fif) continue;
                set_flags(settle_bitset[fif][mat_bitset_entry_i], flag);
            }
            unset_flags(word, flag);
        }
        (*bitset)[mat_bitset_entry_i] = word;
    }
}

intern void update_transform_bitset(array<u64> *bitset,
                                    rtransform_ssbo_set_pool *tfs,
                                    u8 cur_fif,
                                    u32 sim_step,
                                    f32 alpha,
                                    const ssbo_meta<per_transform_render_data> *tssbo,
                                    array<u64> *settle_bitset)
{
    for (u32 tf_bitset_entry_i = 0; tf_bitset_entry_i < bitset->size; ++tf_bitset_entry_i) {
        u64 word = (*bitset)[tf_bitset_entry_i];
        while (word) {
            u32 bit = ctz(word);
            idx_t tf_i = (tf_bitset_entry_i << BITSET_SHIFT<u64>)+bit; // mult i by 64
            auto cur_tf = &tfs->items.slots[tf_i].item;
            u64 flag = make_flag<u64>(bit);
            auto ssbo_block = get_ssbo_item_block(tf_i, cur_fif, tssbo->d);
            auto ssbo_user_block = get_ssbo_user_data_block(tfs, tf_i, tssbo->user_data_sz);

            // If settle bitset is set, it means bitset is dirty bitset. We are looping over dirty and must set settle
            // after looping over it.
            per_transform_render_data ptd{
                .prev = cur_tf->cur,
            };

            // This bit only runs for the dirty bitset loop (ie settle_bitset is set). Basically, if a rtransform has
            // the same update as the current sim step we are looking at, then we should interpolate it and keep it as
            // dirty. Once the update doesn't equal the sim step anymore, we can unset it as dirty and add it to the
            // settle bitsets (all fifs). Since our settle loop precedes the dirty loop, the next frame will correctly
            // set prev to cur.
            if (settle_bitset && cur_tf->update_step == sim_step) {
                auto interp = interpolate_trs(cur_tf->prev_step, cur_tf->cur_step, alpha);
                cur_tf->cur = model_from_trs(interp);
            }
            else if (settle_bitset) {
                cur_tf->cur = model_from_trs(cur_tf->cur_step);
                unset_flags((*bitset)[tf_bitset_entry_i], flag);
                for (u8 fif = 0; fif < VKR_MAX_FIF; ++fif) {
                    set_flags(settle_bitset[fif][tf_bitset_entry_i], flag);
                }
            }

            // Now our SSBO cur is set to rtransform cur whether settle loop or dirty loop
            ptd.cur = cur_tf->cur;
            tssbo->fill_block_func(ssbo_block, ptd, ssbo_user_block);
            unset_flags(word, flag);
        }

        // If we are on the settle loop, we clear the settle bit no matter what. Dirty loop doesn't clear no matter what
        // - it only clears once a sim step is ahead of our update.
        if (!settle_bitset) (*bitset)[tf_bitset_entry_i] = word;
    }
}

intern void update_ssbo_blocks(rmanifest *m)
{
    // Update frame SSBO data
    s64 sim_elapsed_ns = m->sim_step * m->sim_fixed_dt_ns;
    per_frame_render_data fd{.sim_elapsed = NSEC_TO_SEC(sim_elapsed_ns),
                             .sim_dt = (f32)NSEC_TO_SEC(m->sim_fixed_dt_ns),
                             .sim_frame_count = m->sim_step + 1,
                             .render_elapsed = m->rndr->sw.elapsed,
                             .render_dt = m->rndr->sw.dt,
                             .render_frame_count = m->rndr->finished_frames + 1};
    auto frame_ubo = &m->rndr->desc_info.frame_ubo;
    auto ssbo_block = get_ssbo_item_block(0, m->fif, frame_ubo->d);
    asrt(frame_ubo->fill_block_func);
    frame_ubo->fill_block_func(ssbo_block, fd, m->ssbo_user_data);
    f32 alpha = math::clamp((f64)(m->rndr->sw.elapsed_ns - m->sim_step_anchor_ns) / (f64)m->sim_real_dt_ns, 0.0, 1.0);

    // Transform blocks - settle first then dirty
    auto tssbo = &m->rndr->desc_info.transform_ssbo;
    auto tfs = &m->rndr->pitems.transforms;
    asrt(tssbo->fill_block_func);
    update_transform_bitset(&tfs->settle[m->fif], tfs, m->fif, m->sim_step, alpha, tssbo, nullptr);
    update_transform_bitset(&tfs->dirty, tfs, m->fif, m->sim_step, alpha, tssbo, tfs->settle);

    // Material blocks - settle first then dirty
    auto mssbo = &m->rndr->desc_info.material_ssbo;
    auto rmats = &m->rndr->pitems.materials;
    asrt(mssbo->fill_block_func);
    update_material_bitset(&rmats->settle[m->fif], rmats, m->fif, mssbo, nullptr);
    update_material_bitset(&rmats->dirty, rmats, m->fif, mssbo, rmats->settle);

    // Update view ssbo data
    auto view_ssbo = &m->rndr->desc_info.view_ssbo;
    asrt(view_ssbo->fill_block_func);
    for (idx_t view_i = 0; view_i < m->views.size; ++view_i) {
        auto cur_v = &m->views[view_i];
        auto ssbo_block = get_ssbo_item_block(view_i, m->fif, view_ssbo->d);
        auto tf_item = get_slot_item(tfs->items, cur_v->view_tf);
        mat4 view = tf_item ? math::inverse(tf_item->cur) : cur_v->view;
        view_ssbo->fill_block_func(ssbo_block, {.proj = cur_v->proj, .view = view}, cur_v->ssbo_user_data);
    }

    // Update pass ssbo data
    auto pass_ssbo = &m->rndr->desc_info.pass_ssbo;
    asrt(pass_ssbo->fill_block_func);
    for (idx_t pass_i = 0; pass_i < m->passes.size; ++pass_i) {
        auto cur_p = &m->passes[pass_i];
        auto ssbo_block = get_ssbo_item_block(pass_i, m->fif, pass_ssbo->d);
        pass_ssbo->fill_block_func(ssbo_block, {.resolution = cur_p->dims}, cur_p->ssbo_user_data);
    }
}

bool execute_manifest(rmanifest *m)
{
    idx_t fif = m->fif;
    auto buf = m->rndr->fifs[fif].thread_pools[0].buf;

    update_ssbo_blocks(m);

    int err = vkr_begin_cmd_buf(buf, {});
    if (err != err_code::VKR_NO_ERROR) {
        return false;
    }

    // Upload any textures that need to be uploaded
    record_pending_uploads(m->rndr, buf, fif);

    track_rdraw_dyn_state dyn_state{};

    // We place all draw call data for all jobs in a single SSBO, so this is the base offset for the current job's draw call data
    u32 job_instance_offset = 0;
    for (u32 rji = 0; rji < m->jobs.size; ++rji) {
        auto cur_rj = &m->jobs[rji];
        auto mp = &m->passes[cur_rj->mp];
        auto mv = &m->views[cur_rj->mv];
        auto rbp = get_render_blueprint(m->rndr, mp->rbp);
        auto rbp_pass = &rbp->passes[mp->rbpp];
        auto vk_rpass = (VkRenderPass)rbp_pass->vk_handle;

        // Must have all slots assigned
        asrt(rbp_pass->slots.size == mp->slot_assignments.size);

        // Sort it baby boo
        sort_and_collapse_draw_list(cur_rj);

        update_draw_ssbo(m, cur_rj, job_instance_offset);

        // Create all needed barriers for the current pass resources (according to what we have for the current state)
        emit_manifest_pass_barriers(m, *rbp_pass, cur_rj->mp, buf, fif);

        // Setup framebuffer and clear vals by looping over slots
        static_array<VkClearValue, MAX_BP_PASS_SLOT_COUNT> att_clear_vals{};
        const vkr_framebuffer *fb =
            get_or_create_framebuffer(m->rndr, att_clear_vals.data, &att_clear_vals.size, vk_rpass, *mp, *rbp_pass, *m, fif);

        // RENDER AREA
        VkRect2D ra = (mp->ra_size_mode == rect_size_mode::NORMALIZED) ? get_vk_rect_from_normalized(mp->norm_render_area, fb->meta.dims)
                                                                       : get_vk_rect(mp->render_area);
        vkr_cmd_begin_rpass(buf, vk_rpass, fb, ra, att_clear_vals.data, att_clear_vals.size);

        if (cur_rj->cb) {
            auto gsg = find_geometry_stream_group(m->rndr, rbp_pass->geom_streams_group);
            render_job_cb_params p{};
            p.cmd_buf = (u64)buf;
            p.mp = mp;
            p.mv = mv;
            p.fb = fb;
            p.geometry = &m->rndr->pitems.geometry;
            p.materials = &m->rndr->pitems.materials.items;
            p.plines = &m->rndr->pline_cache;
            p.geom_gp = is_valid(gsg) ? &m->rndr->geom_groups[gsg] : nullptr;
            p.desc_info = &m->rndr->desc_info;
            p.fif = fif;
            p.dyn_state = &dyn_state;
            p.dcs = &cur_rj->dcs;
            p.instanced_dcs = &cur_rj->instanced_dcs;
            p.fns = &m->rndr->vk.inst.device.eds1_fns;
            p.job_instance_offset = job_instance_offset;
            p.pf_ss = m->pf_ss;
            cur_rj->cb(p, cur_rj->cb_user);
        }
        else {
            wlog("No draw function assigned for render-job %u (pass-id:%u view-id:%u rbp-pass:%s vkpass:%lu blueprint:%s)",
                 rji,
                 cur_rj->mp,
                 cur_rj->mv,
                 rbp_pass->name,
                 rbp_pass->vk_handle,
                 rbp->name);
        }
        vkr_cmd_end_rpass(buf);

        // Update our working copy manifest states - we will copy these over to our renderer states once done executing
        // the manifest
        update_manifest_pass_states(m, *rbp_pass, *mp, fif);

        // Need to do this at the end so we pass the correct offset to the callback
        job_instance_offset += cur_rj->dcs.size;
    }
    vkr_end_cmd_buf(buf);

    // Copy the working copy manifest states over to the global renderer target states
    update_global_target_state(m, fif);
    return true;
}

#define SET_DSTATE_VAL(val, flag)                                                                                                          \
    ret.val = (test_flags(tech.can_override, flag) && test_flags(mat.override_mask, flag)) ? mat.dstate.val : tech.dstate.val

#define SET_DSTATE_RASTER_FLAGS(override_flag, raster_flags)                                                                               \
    ret.dflags |= (test_flags(tech.can_override, override_flag) && test_flags(mat.override_mask, override_flag))                           \
                      ? (mat.dstate.dflags & (raster_flags))                                                                               \
                      : (tech.dstate.dflags & (raster_flags))

intern rdraw_dyn_state get_dynamic_state(const rmaterial_info &mat, const rtechnique_pass_entry &tech)
{
    rdraw_dyn_state ret{};
    SET_DSTATE_RASTER_FLAGS(RDRAW_STATE_OVERRIDE_FLAG_CULLING, RTECHNIQUE_DYN_STATE_FLAG_CULL_FRONT | RTECHNIQUE_DYN_STATE_FLAG_CULL_BACK);
    SET_DSTATE_RASTER_FLAGS(RDRAW_STATE_OVERRIDE_FLAG_STENCIL_TEST, RTECHNIQUE_DYN_STATE_FLAG_STENCIL_TEST);
    SET_DSTATE_VAL(stencil_front, RDRAW_STATE_OVERRIDE_FLAG_STENCIL_OP_FRONT);
    SET_DSTATE_VAL(stencil_back, RDRAW_STATE_OVERRIDE_FLAG_STENCIL_OP_BACK);
    SET_DSTATE_VAL(blend_consts, RDRAW_STATE_OVERRIDE_FLAG_BLEND_CONSTANTS);
    SET_DSTATE_VAL(depth_b, RDRAW_STATE_OVERRIDE_FLAG_DEPTH_BIAS);
    return ret;
}

void update_material_data(rmanifest *, rmaterial_handle, const void *)
{
    // auto minfo = get_slot_item(m->rndr->materials.items, mh);
    // sizet blocksz = m->rndr->desc_info.material_ssbo.chunk_size;
    // void *dst = vkr_get_chunk_ptr(&m->rndr->desc_info.material_ssbo, mh.sid.si, m->fif);
    // memcpy(dst, data, blocksz);
}

idx_t push_pass(rmanifest *m, const mpass_params &p)
{
    idx_t pind = (idx_t)m->passes.size;
    arr_resize(&m->passes, pind + 1);
    auto rbp = get_render_blueprint(m->rndr, p.rbp);
    auto rbpp_element = hmap_find(&rbp->pass_idmap, p.rbpp);
    asrt(rbpp_element);
    auto rbpp = &rbp->passes[rbpp_element->val];
    auto added_p = &m->passes[pind];
    added_p->rbp = p.rbp;
    added_p->rbpp = rbpp_element->val;

    if (p.assignments) {
        asrt(p.assignment_count == rbpp->slots.size);
        arr_resize(&added_p->slot_assignments, p.assignment_count);
        for (sizet i = 0; i < added_p->slot_assignments.size; ++i) {
            added_p->slot_assignments[i] = p.assignments[i];
        }
    }

    // Calculate pass dims - framebuffer will use this directly
    added_p->dims = get_mpass_dims(m, *rbpp, added_p->slot_assignments.data, added_p->slot_assignments.size);
    added_p->ssbo_user_data = p.ssbo_user_data;
    return pind;
}

u32 push_slot_assignment(rmanifest *m, idx_t mpass_i, const mpass_slot_assignment &sa)
{
    auto mpass = &m->passes[mpass_i];
    auto rbp = get_render_blueprint(m->rndr, mpass->rbp);
    auto rbpp = &rbp->passes[mpass->rbpp];

    // We cannot add more assignments than slots!
    asrt(mpass->slot_assignments.size < rbpp->slots.size);
    u32 sa_ind = mpass->slot_assignments.size++;
    mpass->slot_assignments[sa_ind] = sa;
    adjust_dims_for_pass(&mpass->dims, m, *rbpp, sa, sa_ind);
    return sa_ind;
}

idx_t push_view(rmanifest *m, const mview_params &p)
{
    idx_t mview = (idx_t)m->views.size;
    arr_emplace_back(&m->views, *p.vmeta, *p.proj, p.view_tf, *p.view, p.ssbo_user_data);
    return mview;
}

idx_t push_render_job(rmanifest *m, const mrender_job_params &p)
{
    idx_t ind = (idx_t)m->jobs.size;
    auto rj = arr_emplace_back(&m->jobs, p.pass, p.view, mem_arena{}, array<mdraw_call>{}, array<idx_t>{}, array<idx_t>{}, p.cb, p.cb_user);
    if (p.max_draw_calls > 0) {
        sizet memsz = calculate_render_job_needed_capacity(p.max_draw_calls, m->rndr->desc_info.draw_ssbo.block_size);
        // We don't need logging every frame for these - massive slow down
        rj->arena.flags |= make_flag<u32>(MEM_ARENA_DISABLE_INIT_LOG_BIT) | make_flag<u32>(MEM_ARENA_DISABLE_TERMINATE_LOG_BIT);
        init_linear_arena(&rj->arena, memsz, &m->rndr->manifest_flinear, "rjob_arena");
        arr_init(&rj->dcs, &rj->arena, p.max_draw_calls);
        arr_init(&rj->sorted_dcs, &rj->arena, p.max_draw_calls);
        arr_init(&rj->instanced_dcs, &rj->arena, p.max_draw_calls);
    }
    return ind;
}

u32 push_draw(rmanifest *m, const mdraw_params &dp)
{
    u32 push_cnt{0};
    rtechnique_info *tptr = get_slot_item(&m->rndr->pitems.techniques, dp.tech);
    rmaterial_info *mptr = get_slot_item(&m->rndr->pitems.materials.items, dp.mat);
    rgeom_info *gptr = get_slot_item(&m->rndr->pitems.geometry, dp.geom);

    // Any of these can come back dead - the create hands the handle to the caller before the render thread has
    // placed the item, so a failed create or a failed place shows up here rather than at create time
    if (!tptr || !mptr || !gptr) {
        wlog("Skipping draw - dead %s%s%shandle (tech %u:%u mat %u:%u geom %u:%u)",
             !tptr ? "technique " : "",
             !mptr ? "material " : "",
             !gptr ? "geometry " : "",
             dp.tech.sid.si,
             dp.tech.sid.gen_id,
             dp.mat.sid.si,
             dp.mat.sid.gen_id,
             dp.geom.sid.si,
             dp.geom.sid.gen_id);
        return push_cnt;
    }

    for (u32 rji = 0; rji < m->jobs.size; ++rji) {
        mrender_job *cur_rj = &m->jobs[rji];
        auto *cur_v = &m->views[cur_rj->mv];
        mpass *cur_mp = &m->passes[cur_rj->mp];

        // Now cull the drawable from the job based on view/pipeline if needed
        if (!test_flags(cur_v->vmeta.layer_mask, dp.layers)) continue;
        if (cur_mp->rbp != tptr->rbp) continue;

        for (u32 i = 0; i < tptr->rpass_plines.size; ++i) {
            auto cur_pl = &tptr->rpass_plines[i];
            if (cur_mp->rbpp != cur_pl->bp_pass) continue;
            auto dstate = get_dynamic_state(*mptr, *cur_pl);

            // Okay so the drawable should be included in this job, add it
            u32 dc_ind = (u32)cur_rj->dcs.size;
            arr_resize(&cur_rj->dcs, dc_ind + 1);
            mdraw_call *cur_d = &cur_rj->dcs[dc_ind];
            cur_d->subgeom = dp.subgeom;
            cur_d->transform_idx = dp.transform_idx;
            cur_d->geom = dp.geom.sid.si;
            cur_d->mat = dp.mat.sid.si;
            cur_d->pl = cur_pl->pline.sid.si;
            cur_d->sort_key = pack_mdraw_sort_key(*cur_d);
            cur_d->dstate = dstate;
            cur_d->inst_count = 1;
            ++push_cnt;
        }
    }

    return push_cnt;
}

} // namespace nslib
