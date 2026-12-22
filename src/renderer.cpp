#include "platform.h"
#include "vkr_context.h"
#include "vkr_texture_pool.h"
#include "renderer.h"
#include "vkr_utils.h"
#include "render_manifest.h"

#ifdef USE_IMGUI
    #include "third_party/imgui/imgui.h"
    #include "third_party/imgui/imgui_impl_sdl3.h"
    #include "third_party/imgui/imgui_impl_vulkan.h"
    #include "SDL3/SDL_events.h"
#endif

// This will emit a log for image barriers which kills perfomance but useful to see sometimes
// #define LOG_IMAGE_MEM_BARRIER
// #define LOG_BUFFER_MEM_BARRIER
// #define LOG_PIPELINE_BARRIER

namespace nslib
{

#if defined(NDEBUG)
intern const u32 VALIDATION_LAYER_COUNT = 0;
intern const char **VALIDATION_LAYERS = nullptr;
#else
intern const u32 VALIDATION_LAYER_COUNT = 1;
intern const char *VALIDATION_LAYERS[VALIDATION_LAYER_COUNT] = {"VK_LAYER_KHRONOS_validation"};
#endif

#if __APPLE__
intern const VkInstanceCreateFlags INST_CREATE_FLAGS = VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
intern const char *ADDITIONAL_INST_EXTENSIONS[] = {
    VK_EXT_DEBUG_UTILS_EXTENSION_NAME,
    VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME,
};
intern const char *DEVICE_EXTENSIONS[] = {
    VK_KHR_SWAPCHAIN_EXTENSION_NAME,
    VK_EXT_EXTENDED_DYNAMIC_STATE_EXTENSION_NAME,
    "VK_KHR_portability_subset",
};
#else
intern constexpr VkInstanceCreateFlags INST_CREATE_FLAGS = {};
intern constexpr const char *ADDITIONAL_INST_EXTENSIONS[] = {
    VK_EXT_DEBUG_UTILS_EXTENSION_NAME,
};
intern constexpr const char *DEVICE_EXTENSIONS[] = {
    VK_KHR_SWAPCHAIN_EXTENSION_NAME,
    VK_EXT_EXTENDED_DYNAMIC_STATE_EXTENSION_NAME,
};
#endif

intern VkPipelineLayout G_FRAME_PL_LAYOUT{};
intern mutex IMGUI_MEM_MUTEX{};

intern void imgui_mem_free(void *ptr, void *usr)
{
    lock_mutex(&IMGUI_MEM_MUTEX);
    mem_free(ptr, (mem_arena *)usr);
    unlock_mutex(&IMGUI_MEM_MUTEX);
}

intern void *imgui_mem_alloc(sizet sz, void *usr)
{
    lock_mutex(&IMGUI_MEM_MUTEX);
    auto ret = mem_alloc(sz, (mem_arena *)usr, SIMD_MIN_ALIGNMENT);
    unlock_mutex(&IMGUI_MEM_MUTEX);
    return ret;
}

intern idx_t get_fif_ind(renderer *rndr)
{
    return rndr->finished_frames % VKR_MAX_FIF;
}

intern idx_t get_prev_fif(idx_t fif)
{
    return (fif + VKR_MAX_FIF - 1) % VKR_MAX_FIF;
}

intern void check_vk_result(VkResult result)
{
    asrt(result == VK_SUCCESS);
}

intern void terminate_geometry(rgeom_info *gref)
{
    ilog("Terminating geometry %s", gref->name);
    vmaVirtualFree(gref->vert_block, gref->vert_mem);
    vmaVirtualFree(gref->ind_block, gref->ind_mem);
    *gref = {};
}

intern bool fill_geometry_layout_entry(geom_buffer_layout_entry *layout,
                                       sizet cur_buffer_offset,
                                       const geometry_vert_layout_desc &desc,
                                       vkr_context *vk)
{
    vkr_buffer_cfg alloc_cfg{};
    alloc_cfg.alloc_flags = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    alloc_cfg.sharing_mode = VK_SHARING_MODE_EXCLUSIVE;
    alloc_cfg.vma_alloc = &vk->inst.device.vma_alloc;
    alloc_cfg.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;

    layout->vert_layout.bindings.size = desc.streams.size;
    layout->vert_streams.size = desc.streams.size;

    // Virtual block for this layout entry - vert stream 0 is the guide for all other streams, ie it dictates the
    // vertex range each buffer uses for a given geom. This isn't optional: vkCmdDrawIndexed has a single vertexOffset
    // applied to every bound binding, so a geom has to land at the same vertex index in all of its streams. Per stream
    // blocks would mean per stream byte offsets and a rebind per geom - we bind the whole group once per pass instead.
    VmaVirtualBlockCreateInfo ci{};

    // Create the vert buffers
    bool failed{false};
    for (u32 stri = 0; stri < desc.streams.size && !failed; ++stri) {
        auto cur_binding = &layout->vert_layout.bindings[stri];
        auto cur_stream_desc = &desc.streams[stri];
        auto cur_buffer = &layout->vert_streams[stri];

        cur_binding->binding = cur_buffer_offset + stri;
        cur_binding->inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

        sizet layout_attrib_offset = layout->vert_layout.attribs.size;
        layout->vert_layout.attribs.size += cur_stream_desc->attribs.size;

        for (u32 atti = 0; atti < cur_stream_desc->attribs.size; ++atti) {
            auto cur_attrib_desc = &cur_stream_desc->attribs[atti];
            auto cur_attrib_layout = &layout->vert_layout.attribs[atti + layout_attrib_offset];

            cur_attrib_layout->binding = cur_binding->binding;
            cur_attrib_layout->format = get_vk_format(cur_attrib_desc->fmt);
            cur_attrib_layout->location = cur_attrib_desc->shader_location;
            cur_attrib_layout->offset = cur_binding->stride;

            auto fmt = get_rformat_info(cur_attrib_desc->fmt);
            cur_binding->stride += fmt.bytes_per_block;
        }

        strncpy(cur_buffer->name, cur_stream_desc->dbg_name, SMALL_STR_LEN - 1);

        alloc_cfg.buffer_size = desc.max_vert_count * cur_binding->stride;
        alloc_cfg.user_data = cur_buffer->name;

        if (stri == 0) {
            ci.size = alloc_cfg.buffer_size;
        }

        int result = vkr_init_buffer(&cur_buffer->buffer, alloc_cfg);
        failed = result != err_code::VKR_NO_ERROR;
        // layout->vert_layout.bindings[stri].stride =
    }

    // Create the virtual block using stream 0 as the guide (ci.size set in the loop above)
    if (!failed) {
        ci.pAllocationCallbacks = &vk->arenas.alloc_cbs;
        int result = vmaCreateVirtualBlock(&ci, &layout->vert_block);
        failed = result != VK_SUCCESS;
        if (failed) {
            wlog("Failed to create virtual block - error code: %d", result);
        }
    }
    return !failed;
}

intern void terminate_geometry_stream_group(geom_stream_group *gp, vkr_context *vk)
{
    ilog("Terminating geometry stream group %s (%s)", gp->indice_stream.name, ls(gp->id));
    for (u32 i = 0; i < gp->layouts.size; ++i) {
        vmaDestroyVirtualBlock(gp->layouts[i].vert_block);
        for (u32 bufi = 0; bufi < gp->layouts[i].vert_streams.size; ++bufi) {
            ilog("Terminating vert stream %s", gp->layouts[i].vert_streams[bufi].name);
            vkr_terminate_buffer(&gp->layouts[i].vert_streams[bufi].buffer, vk);
        }
    }
    vmaDestroyVirtualBlock(gp->indices_block);
    vkr_terminate_buffer(&gp->indice_stream.buffer, vk);
    *gp = {};
}

intern void terminate_framebuffers_with_image(renderer *rndr, VkImageView iv)
{
    ilog("Destroying framebuffers for image view 0x%llx", (ull)iv);
    for (auto sliter = slot_pool_begin(&rndr->fb_cache.items); is_valid(sliter); sliter = slot_pool_next(&rndr->fb_cache.items, sliter)) {
        // If it had one, we delete it and continue, otherwise we leave it alone and continue
        if (arr_find(&sliter.item->gpu_d.atts, iv)) {
            ilog("-> destroying framebuffer 0x%llx", (ull)sliter.item->gpu_d.hndl);
            vkr_terminate_framebuffer(&sliter.item->gpu_d, &rndr->vk);
            hmap_remove(&rndr->fb_cache.key_lut, sliter.item->key);
            release_slot(&rndr->fb_cache.items, sliter.hndl);
        }
    }
}

intern void terminate_swapchain_framebuffers(renderer *rndr)
{
    auto vk_sw = &rndr->vk.inst.device.swapchain;
    for (u32 swap_i = 0; swap_i < vk_sw->image_views.size; ++swap_i) {
        terminate_framebuffers_with_image(rndr, vk_sw->image_views[swap_i]);
    }
}

intern bool init_frame_contexts(renderer *rndr, sizet thread_cnt)
{
    auto dev = &rndr->vk.inst.device;
    rndr->fifs.size = rndr->fifs.capacity;

    // Create frame synchronization objects - start all fences as signalled already
    for (u32 framei = 0; framei < rndr->fifs.size; ++framei) {
        auto cur_fif = &rndr->fifs[framei];

        int result = vkr_init_fence(&cur_fif->in_flight, VK_FENCE_CREATE_SIGNALED_BIT, &rndr->vk);
        if (result != VK_SUCCESS) {
            return false;
        }

        result = vkr_init_semaphore(&cur_fif->image_avail, {}, &rndr->vk);
        if (result != VK_SUCCESS) {
            return false;
        }

        // Create frame command pool
        arr_init(&cur_fif->thread_pools, &rndr->arenas.free_list, thread_cnt);
        arr_resize(&cur_fif->thread_pools, thread_cnt);
        for (u32 i = 0; i < cur_fif->thread_pools.size; ++i) {
            result = vkr_init_cmd_pool(&cur_fif->thread_pools[i].pool,
                                       dev->qfams[VKR_QUEUE_FAM_TYPE_GFX].fam_ind,
                                       VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
                                       &rndr->vk);
            if (result != err_code::VKR_NO_ERROR) {
                return false;
            }

            vkr_alloc_cmd_bufs_cfg buf_cfgs{};
            buf_cfgs.count = 1;
            buf_cfgs.pool = cur_fif->thread_pools[i].pool;
            result = vkr_alloc_cmd_bufs(&cur_fif->thread_pools[i].buf, buf_cfgs, &rndr->vk);
            if (result != err_code::VKR_NO_ERROR) {
                return false;
            }
            ilog("Created command pool 0x%llx with buffer 0x%llx", (ull)cur_fif->thread_pools[i].pool, (ull)cur_fif->thread_pools[i].buf);
        }
    }
    ilog("Successfully initialized %lu render frames in flight", rndr->fifs.size);
    return true;
}

intern void terminate_frame_contexts(renderer *rndr)
{
    ilog("Terminating frame contexts");
    auto dev = &rndr->vk.inst.device;
    for (u32 framei = 0; framei < rndr->fifs.size; ++framei) {
        auto cur_fif = &rndr->fifs[framei];
        vkr_terminate_fence(cur_fif->in_flight, &rndr->vk);
        vkr_terminate_semaphore(cur_fif->image_avail, &rndr->vk);
        for (u32 i = 0; i < cur_fif->thread_pools.size; ++i) {
            ilog("Destroying command pool 0x%llx with buffer 0x%llx", (ull)cur_fif->thread_pools[i].pool, (ull)cur_fif->thread_pools[i].buf);
            vkr_terminate_cmd_pool(cur_fif->thread_pools[i].pool, &rndr->vk);
        }
        arr_terminate(&cur_fif->thread_pools);
    }
    arr_clear(&rndr->fifs);
}

intern void init_resource_target_registry(rresource_target_registry *reg, mem_arena *pf_arena, mem_arena_group *rndr_arenas)
{
    ilog("Initializing render memory");
    init_slot_pool(&reg->textures, MAX_TEXTURE_TARGET_COUNT, &rndr_arenas->free_list, pf_arena);
    init_slot_pool(&reg->buffers, MAX_BUFFER_TARGET_COUNT, &rndr_arenas->free_list, pf_arena);

    // Load factor is .75 so two times size should make so table is never rehashed and still performant
    // These are owned by the sim/platform thread
    hmap_init(&reg->texture_id_map, pf_arena, MAX_TEXTURE_TARGET_COUNT * 2);
    hmap_init(&reg->buffer_id_map, pf_arena, MAX_BUFFER_TARGET_COUNT * 2);

    // We reserve the first render texture target as the swapchain image - and update the current fif texture to
    // reference the swapchain image at the start of every frame once we acquire it.
    auto swapchain = acquire_slot(&reg->textures);
    strcpy(swapchain.item->name, SWAPCHAIN_NAME);
    auto swap_id = SWAPCHAIN_ID;
    reg->swapchain = swapchain.hndl;
    hmap_insert(&reg->texture_id_map, swap_id, swapchain.hndl);
}

// We assume device has already been waited here
intern void terminate_resource_target_registry(rresource_target_registry *reg, vkr_context *vk)
{
    ilog("Terminating render targets");
    for (u32 fif = 0; fif < VKR_MAX_FIF; ++fif) {
        for (auto iter = slot_pool_begin(&reg->textures); is_valid(iter); iter = slot_pool_next(&reg->textures, iter)) {
            if (iter.hndl != reg->swapchain) {
                ilog("Terminating %s for FIF %d", iter.item->name, fif);
                vkr_terminate_image_view(iter.item->frames[fif].view, vk);
                vkr_terminate_image(&iter.item->frames[fif].image, vk);
                iter.item->frames[fif] = {};
            }
            else {
                ilog("Skipping %s for FIF %d", iter.item->name, fif);
            }
        }
        for (auto iter = slot_pool_begin(&reg->buffers); is_valid(iter); iter = slot_pool_next(&reg->buffers, iter)) {
            ilog("Terminating %s for FIF %d", iter.item->name, fif);
            vkr_terminate_buffer(&iter.item->frames[fif].buffer, vk);
            iter.item->frames[fif] = {};
        }
    }
    terminate_slot_pool(&reg->textures);
    hmap_terminate(&reg->texture_id_map);
    terminate_slot_pool(&reg->buffers);
    hmap_terminate(&reg->buffer_id_map);
}

intern void terminate_global_descriptor_info(renderer *rndr)
{
    // Terminate our default descriptor layout sets
    ilog("Terminating global desc info");
    vkr_terminate_desc_pool(rndr->desc_info.pool, &rndr->vk);
    vkr_terminate_buffer(&rndr->desc_info.material_ssbo.d.buffer, &rndr->vk);
    vkr_terminate_buffer(&rndr->desc_info.transform_ssbo.d.buffer, &rndr->vk);
    vkr_terminate_buffer(&rndr->desc_info.frame_ubo.d.buffer, &rndr->vk);
    vkr_terminate_buffer(&rndr->desc_info.pass_ssbo.d.buffer, &rndr->vk);
    vkr_terminate_buffer(&rndr->desc_info.view_ssbo.d.buffer, &rndr->vk);
    vkr_terminate_buffer(&rndr->desc_info.draw_ssbo.buffer, &rndr->vk);
    vkr_terminate_desc_set_layouts(rndr->desc_info.dset_layouts, RDSET_LAYOUT_COUNT, &rndr->vk);
    vkr_terminate_pipeline_layout(rndr->desc_info.pline_layout, &rndr->vk);
    rndr->desc_info = {};
}

intern b8 create_descriptor_set_layouts(renderer *rndr, u32 tex_pool_count)
{
    vkr_descriptor_set_layout_desc dsets[RDSET_LAYOUT_COUNT]{};

    // TODO: Eventually we should make these device local buffers with staging buffers for updates
    VkDescriptorSetLayoutBinding g_set_main_data_bindings[RDSET_MAIN_DATA_BINDING_COUNT]{};
    u32 si = RDSET_LAYOUT_MAIN_DATA;

    // We could use the constant bindings here if we wanted, but this makes it more clear that each binding entry in the
    // array can come in any order.. as long as the binding member is set to the right thing
    u32 bi = 0;

    // Draw buffer built each frame
    g_set_main_data_bindings[bi].binding = RDSET_MAIN_DATA_BINDING_DRAW_SSBO;
    g_set_main_data_bindings[bi].descriptorCount = 1;
    g_set_main_data_bindings[bi].stageFlags = VK_SHADER_STAGE_ALL_GRAPHICS;
    g_set_main_data_bindings[bi].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    ++bi;

    // Per view data buffer build each frame
    g_set_main_data_bindings[bi].binding = RDSET_MAIN_DATA_BINDING_VIEW_SSBO;
    g_set_main_data_bindings[bi].descriptorCount = 1;
    g_set_main_data_bindings[bi].stageFlags = VK_SHADER_STAGE_ALL_GRAPHICS;
    g_set_main_data_bindings[bi].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    ++bi;

    // Per pass data buffer built each frame
    g_set_main_data_bindings[bi].binding = RDSET_MAIN_DATA_BINDING_PASS_SSBO;
    g_set_main_data_bindings[bi].descriptorCount = 1;
    g_set_main_data_bindings[bi].stageFlags = VK_SHADER_STAGE_ALL_GRAPHICS;
    g_set_main_data_bindings[bi].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    ++bi;

    // Frame data filled each frame
    g_set_main_data_bindings[bi].binding = RDSET_MAIN_DATA_BINDING_FRAME_UBO;
    g_set_main_data_bindings[bi].descriptorCount = 1;
    g_set_main_data_bindings[bi].stageFlags = VK_SHADER_STAGE_ALL_GRAPHICS;
    g_set_main_data_bindings[bi].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    ++bi;

    // Instance ssbo
    g_set_main_data_bindings[bi].binding = RDSET_MAIN_DATA_BINDING_TRANSFORM_SSBO;
    g_set_main_data_bindings[bi].descriptorCount = 1;
    g_set_main_data_bindings[bi].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    g_set_main_data_bindings[bi].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    ++bi;

    // Material ssbo
    g_set_main_data_bindings[bi].binding = RDSET_MAIN_DATA_BINDING_MATERIAL_SSBO;
    g_set_main_data_bindings[bi].descriptorCount = 1;
    g_set_main_data_bindings[bi].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    g_set_main_data_bindings[bi].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    ++bi;

    // Immutable samplers
    g_set_main_data_bindings[bi].binding = RDSET_MAIN_DATA_BINDING_IMMUTABLE_SAMPLERS;
    g_set_main_data_bindings[bi].descriptorCount = RSAMPLER_TYPE_COUNT;
    g_set_main_data_bindings[bi].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    g_set_main_data_bindings[bi].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
    g_set_main_data_bindings[bi].pImmutableSamplers = rndr->samplers;
    ++bi;

    dsets[si].bindings = g_set_main_data_bindings;
    dsets[si].binding_count = RDSET_MAIN_DATA_BINDING_COUNT;

    VkDescriptorSetLayoutBinding g_set_images_bindings[RDSET_IMAGE_BINDING_COUNT]{};
    // All images
    si = RDSET_LAYOUT_IMAGES;
    bi = 0;
    g_set_images_bindings[bi].binding = RDSET_IMAGE_BINDING_IMAGE_ARRAYS;
    g_set_images_bindings[bi].descriptorCount = tex_pool_count;
    g_set_images_bindings[bi].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    g_set_images_bindings[bi].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    ++bi;

    dsets[si].bindings = g_set_images_bindings;
    dsets[si].binding_count = RDSET_IMAGE_BINDING_COUNT;

    // Create the global set layouts
    vkr_descriptor_set_layout_cfg cfg{};
    cfg.dset_layouts = dsets;
    cfg.dset_layout_count = ARR_SIZE(dsets);
    s32 result = vkr_init_desc_set_layouts(rndr->desc_info.dset_layouts, cfg, &rndr->vk);
    if (result != err_code::VKR_NO_ERROR) {
        return false;
    }
    return true;
}

template<typename T>
intern sizet set_ssbo_meta_from_config(ssbo_meta<T> *meta, u32 count, const ssbo_cfg<T> &cfg)
{
    sizet buf_fif_sz = cfg.block_sz * count;
    meta->d.block_size = cfg.block_sz;
    meta->d.fif_block_count = count;
    meta->fill_block_func = cfg.fill_block_func;
    meta->user_data_sz = cfg.user_data_sz;
    meta->capture_user_data_func = cfg.capture_user_data_func;
    return buf_fif_sz;
};

template<typename T>
intern void init_ssbo_set_pool(ssbo_set_pool<T> *as, sizet capacity, sizet user_data_sz, mem_arena *pf_arena, mem_arena *rndr_arena)
{
    init_slot_pool(&as->items, capacity, rndr_arena, pf_arena);
    arr_init(&as->dirty, rndr_arena, bitset_entry_count(capacity));
    arr_resize(&as->dirty, as->dirty.capacity);
    for (u32 i = 0; i < VKR_MAX_FIF; ++i) {
        arr_init(&as->settle[i], rndr_arena, bitset_entry_count(capacity));
        arr_resize(&as->settle[i], as->settle[i].capacity);
    }
    as->ssbo_user_data = mem_alloc<u8>(rndr_arena, capacity * user_data_sz);
}

template<typename T>
intern void terminate_ssbo_set_pool(ssbo_set_pool<T> *as)
{
    auto ar = as->dirty.arena;
    terminate_slot_pool(&as->items);
    arr_terminate(&as->dirty);
    for (u32 i = 0; i < VKR_MAX_FIF; ++i) {
        arr_terminate(&as->settle[i]);
    }
    mem_free(as->ssbo_user_data, ar);
}

template<typename T>
intern void init_active_set_pool(active_set_pool<T> *as, sizet capacity, mem_arena *pf_arena, mem_arena *rndr_arena)
{
    init_slot_pool(&as->items, capacity, rndr_arena, pf_arena);
    arr_init(&as->active, rndr_arena, bitset_entry_count(capacity));
    arr_resize(&as->active, as->active.capacity);
}

template<typename T>
intern void terminate_active_set_pool(active_set_pool<T> *as)
{
    terminate_slot_pool(&as->items);
    arr_terminate(&as->active);
}

intern b8 init_global_descriptor_info(renderer *rndr, const rpipeline_layout_cfg &dip, const rproxy_asset_max_counts &ac)
{
    ilog("Initializing global descriptor info");

    // Not exactly needed for SSBO but its best to align to 16 bytes anyways
    sizet draw_ssbo_block_sz = sizeof(mdraw_ssbo_data);
    asrt(draw_ssbo_block_sz % 16 == 0);
    asrt(dip.view.block_sz % 16 == 0);
    asrt(dip.pass.block_sz % 16 == 0);
    asrt(dip.transform.block_sz % 16 == 0);
    asrt(dip.material.block_sz % 16 == 0);
    asrt(dip.material.user_data_sz <= MAX_MATERIAL_SSBO_USER_DATA_SIZE);
    // Absolute requirement for uniform buffers
    asrt(dip.frame.block_sz % 16 == 0);
    // Limit our ranges - we can always increase this number if we needed but right now it's unnecessary
    asrt(dip.push_const_range_count <= VKR_MAX_PUSH_CONSTANT_RANGES);

    // Create desc layouts
    create_descriptor_set_layouts(rndr, rndr->pitems.textures.pools.size);

    ////////////////////////////
    // Global pipeline layout //
    ////////////////////////////
    vkr_pipeline_layout_cfg pl_cfg{};
    VkPushConstantRange push_const_ranges[VKR_MAX_PUSH_CONSTANT_RANGES]{};
    pl_cfg.set_layouts = rndr->desc_info.dset_layouts;
    pl_cfg.set_layout_count = RDSET_LAYOUT_COUNT;
    pl_cfg.push_const_range_count = dip.push_const_range_count;
    for (u32 i = 0; i < dip.push_const_range_count; ++i) {
        push_const_ranges[i].stageFlags = get_vk_shader_stage_flags(dip.push_const_ranges[i].stages);
        push_const_ranges[i].offset = dip.push_const_ranges[i].offset;
        push_const_ranges[i].size = dip.push_const_ranges[i].size;
    }
    pl_cfg.push_const_ranges = push_const_ranges;
    s32 result = vkr_init_pipeline_layout(&rndr->desc_info.pline_layout, pl_cfg, &rndr->vk);
    if (result != err_code::VKR_NO_ERROR) {
        terminate_global_descriptor_info(rndr);
        return false;
    }

    // Setup up shared buffer config
    vkr_buffer_cfg b_cfg{};
    b_cfg.mem_usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    b_cfg.sharing_mode = VK_SHARING_MODE_EXCLUSIVE;
    b_cfg.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    b_cfg.alloc_flags = VMA_ALLOCATION_CREATE_MAPPED_BIT | VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT;
    b_cfg.vma_alloc = &rndr->vk.inst.device.vma_alloc;

    //////////////////////
    // Create Draw SSBO //
    //////////////////////
    // Max draw calls among all render jobs
    u32 total_max_dcs = rndr->mmax.render_jobs * rndr->mmax.draw_calls_per_job;
    sizet draw_buf_fif_sz = draw_ssbo_block_sz * total_max_dcs;
    rndr->desc_info.draw_ssbo.block_size = draw_ssbo_block_sz;
    rndr->desc_info.draw_ssbo.fif_block_count = total_max_dcs;
    b_cfg.buffer_size = draw_buf_fif_sz * VKR_MAX_FIF;
    b_cfg.vma_alloc_name = "draw_ssbo";
    result = vkr_init_buffer(&rndr->desc_info.draw_ssbo.buffer, b_cfg);
    if (result != err_code::VKR_NO_ERROR) {
        terminate_global_descriptor_info(rndr);
        return result;
    }

    //////////////////////
    // Create View SSBO //
    //////////////////////
    sizet view_buf_fif_sz = set_ssbo_meta_from_config(&rndr->desc_info.view_ssbo, rndr->mmax.views, dip.view);
    b_cfg.buffer_size = view_buf_fif_sz * VKR_MAX_FIF;
    b_cfg.vma_alloc_name = "view_ssbo";
    result = vkr_init_buffer(&rndr->desc_info.view_ssbo.d.buffer, b_cfg);
    if (result != err_code::VKR_NO_ERROR) {
        terminate_global_descriptor_info(rndr);
        return result;
    }

    //////////////////////
    // Create Pass SSBO //
    //////////////////////
    sizet pass_buf_fif_sz = set_ssbo_meta_from_config(&rndr->desc_info.pass_ssbo, rndr->mmax.passes, dip.pass);
    b_cfg.buffer_size = pass_buf_fif_sz * VKR_MAX_FIF;
    b_cfg.vma_alloc_name = "pass_ssbo";
    result = vkr_init_buffer(&rndr->desc_info.pass_ssbo.d.buffer, b_cfg);
    if (result != err_code::VKR_NO_ERROR) {
        terminate_global_descriptor_info(rndr);
        return result;
    }

    //////////////////////////
    // Create Transform SSBO //
    //////////////////////////
    // We allocate a buffer big enough to have a slot for each frame in flight so we can avoid needing to sync stuff..
    // or create a slot in the buffer for every update and retire the old
    sizet transform_buf_fif_sz = set_ssbo_meta_from_config(&rndr->desc_info.transform_ssbo, ac.transforms, dip.transform);
    b_cfg.buffer_size = transform_buf_fif_sz * VKR_MAX_FIF;
    b_cfg.vma_alloc_name = "transform_ssbo";
    result = vkr_init_buffer(&rndr->desc_info.transform_ssbo.d.buffer, b_cfg);
    if (result != err_code::VKR_NO_ERROR) {
        terminate_global_descriptor_info(rndr);
        return false;
    }

    //////////////////////
    // Create Frame UBO //
    //////////////////////
    // Need to align to UBO min offset alignment because we will have a single buffer for all FIFs with later
    // ones offset by FIF_SIZE * fif_i
    sizet ubo_min_offset = rndr->vk.inst.pdev_info.props.limits.minUniformBufferOffsetAlignment;
    sizet frame_buf_fif_sz = align_up(set_ssbo_meta_from_config(&rndr->desc_info.frame_ubo, 1, dip.frame), ubo_min_offset);
    b_cfg.buffer_size = frame_buf_fif_sz * VKR_MAX_FIF;
    b_cfg.vma_alloc_name = "frame_ubo";
    b_cfg.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    result = vkr_init_buffer(&rndr->desc_info.frame_ubo.d.buffer, b_cfg);
    if (result != err_code::VKR_NO_ERROR) {
        terminate_global_descriptor_info(rndr);
        return result;
    }

    //////////////////////////
    // Create material SSBO //
    //////////////////////////
    sizet mat_buf_fif_sz = set_ssbo_meta_from_config(&rndr->desc_info.material_ssbo, ac.materials, dip.material);
    b_cfg.buffer_size = mat_buf_fif_sz * VKR_MAX_FIF;
    b_cfg.vma_alloc_name = "material_ssbo";
    b_cfg.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    result = vkr_init_buffer(&rndr->desc_info.material_ssbo.d.buffer, b_cfg);
    if (result != err_code::VKR_NO_ERROR) {
        terminate_global_descriptor_info(rndr);
        return false;
    }

    ////////////////////////////
    // Create descriptor pool //
    ////////////////////////////
    // Get a count of the number of descriptors we are making avaialable for each desc type
    vkr_desc_cfg desc_cfg{};
    desc_cfg.max_sets = VKR_MAX_FIF + 1;
    // Instance and material ssbos
    desc_cfg.max_desc_per_type[VK_DESCRIPTOR_TYPE_STORAGE_BUFFER] = 5 * VKR_MAX_FIF;
    desc_cfg.max_desc_per_type[VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER] = 1 * VKR_MAX_FIF;
    desc_cfg.max_desc_per_type[VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE] = rndr->pitems.textures.pools.size;
    desc_cfg.max_desc_per_type[VK_DESCRIPTOR_TYPE_SAMPLER] = RSAMPLER_TYPE_COUNT * VKR_MAX_FIF;
    result = vkr_init_desc_pool(&rndr->desc_info.pool, desc_cfg, &rndr->vk);
    if (result != VK_SUCCESS) {
        terminate_global_descriptor_info(rndr);
        return false;
    }

    //////////////////////////////
    // Allocate descriptor sets //
    //////////////////////////////
    VkDescriptorSetLayout layouts[VKR_MAX_FIF + 1]{};
    for (u32 fif = 0; fif < VKR_MAX_FIF; ++fif) {
        layouts[fif] = rndr->desc_info.dset_layouts[0];
    }
    layouts[VKR_MAX_FIF] = rndr->desc_info.dset_layouts[1];
    vkr_alloc_desc_sets_cfg alloc_dset_cfg{};
    alloc_dset_cfg.pool = rndr->desc_info.pool;
    alloc_dset_cfg.set_count = desc_cfg.max_sets;
    alloc_dset_cfg.set_layouts = layouts;
    vkr_alloc_desc_sets(rndr->desc_info.main_data, alloc_dset_cfg, &rndr->vk);

    // We don't write out the immutable samplers - they are included in the layout
    VkDescriptorType main_data_write_types[] = {
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, // Draw SSBO
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, // View SSBO
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, // Pass SSBO
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, // Frame UBO
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, // Instance SSBO
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, // Material SSBO
    };

    constexpr u32 MAIN_DATA_WRITE_FIF_STRIDE = ARR_SIZE(main_data_write_types);
    constexpr u32 MAIN_DATA_WRITE_COUNT = MAIN_DATA_WRITE_FIF_STRIDE * VKR_MAX_FIF;
    constexpr u32 DESC_WRITE_COUNT = MAIN_DATA_WRITE_COUNT + (u32)RDSET_IMAGE_BINDING_COUNT;
    VkWriteDescriptorSet desc_writes[DESC_WRITE_COUNT]{};

    // First we pile together all of the buffer infos
    VkDescriptorBufferInfo buffer_infos[MAIN_DATA_WRITE_COUNT]{};
    for (u32 fif_i = 0; fif_i < VKR_MAX_FIF; ++fif_i) {
        u32 bi_offset = fif_i * MAIN_DATA_WRITE_FIF_STRIDE;
        u32 bi{0};

        // Draw SSBO
        bi = bi_offset + RDSET_MAIN_DATA_BINDING_DRAW_SSBO;
        buffer_infos[bi].buffer = rndr->desc_info.draw_ssbo.buffer.hndl;
        buffer_infos[bi].offset = fif_i * draw_buf_fif_sz;
        buffer_infos[bi].range = draw_buf_fif_sz;

        // View SSBO
        bi = bi_offset + RDSET_MAIN_DATA_BINDING_VIEW_SSBO;
        buffer_infos[bi].buffer = rndr->desc_info.view_ssbo.d.buffer.hndl;
        buffer_infos[bi].offset = fif_i * view_buf_fif_sz;
        buffer_infos[bi].range = view_buf_fif_sz;

        // Pass SSBO
        bi = bi_offset + RDSET_MAIN_DATA_BINDING_PASS_SSBO;
        buffer_infos[bi].buffer = rndr->desc_info.pass_ssbo.d.buffer.hndl;
        buffer_infos[bi].offset = fif_i * pass_buf_fif_sz;
        buffer_infos[bi].range = pass_buf_fif_sz;

        // Frame UBO
        bi = bi_offset + RDSET_MAIN_DATA_BINDING_FRAME_UBO;
        buffer_infos[bi].buffer = rndr->desc_info.frame_ubo.d.buffer.hndl;
        buffer_infos[bi].offset = fif_i * frame_buf_fif_sz;
        buffer_infos[bi].range = frame_buf_fif_sz;

        // Instance SSBO
        bi = bi_offset + RDSET_MAIN_DATA_BINDING_TRANSFORM_SSBO;
        buffer_infos[bi].buffer = rndr->desc_info.transform_ssbo.d.buffer.hndl;
        buffer_infos[bi].offset = fif_i * transform_buf_fif_sz;
        buffer_infos[bi].range = transform_buf_fif_sz;

        // Material SSBO
        bi = bi_offset + RDSET_MAIN_DATA_BINDING_MATERIAL_SSBO;
        buffer_infos[bi].buffer = rndr->desc_info.material_ssbo.d.buffer.hndl;
        buffer_infos[bi].offset = fif_i * mat_buf_fif_sz;
        buffer_infos[bi].range = mat_buf_fif_sz;
    }

    // Create all of the image infos for each pool in the texture registry
    array<VkDescriptorImageInfo> image_infos;
    arr_init(&image_infos, &rndr->arenas.stack);
    arr_resize(&image_infos, rndr->pitems.textures.pools.size);
    for (u32 i = 0; i < image_infos.size; ++i) {
        image_infos[i].imageView = rndr->pitems.textures.pools[i].view;
        image_infos[i].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        // We will be using immutable samplers for this binding, so we can just set this to null
        image_infos[i].sampler = VK_NULL_HANDLE;
    }

    // Now we create all the descriptor writes referencing the above buffer/image infos..
    for (u32 i = 0; i < DESC_WRITE_COUNT; ++i) {
        auto cur_dw = &desc_writes[i];
        u32 fif = i / MAIN_DATA_WRITE_FIF_STRIDE;
        u32 bi = i % MAIN_DATA_WRITE_FIF_STRIDE;
        bool is_main_data = i < MAIN_DATA_WRITE_COUNT;
        cur_dw->sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        cur_dw->dstSet = is_main_data ? rndr->desc_info.main_data[fif] : rndr->desc_info.images;
        cur_dw->dstBinding = is_main_data ? bi : 0;
        cur_dw->dstArrayElement = 0;
        cur_dw->descriptorType = is_main_data ? main_data_write_types[bi] : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        cur_dw->descriptorCount = is_main_data ? 1 : rndr->pitems.textures.pools.size;
        cur_dw->pBufferInfo = is_main_data ? &buffer_infos[i] : nullptr;
        cur_dw->pImageInfo = !is_main_data ? image_infos.data : nullptr;
    }
    vkUpdateDescriptorSets(rndr->vk.inst.device.hndl, DESC_WRITE_COUNT, desc_writes, 0, nullptr);
    arr_terminate(&image_infos);
    return true;
}

intern b8 init_global_samplers(renderer *rndr)
{
    // Create image sampler
    vkr_sampler_cfg samp_cfg{};
    for (int i = 0; i < 3; ++i) {
        samp_cfg.address_mode_uvw[i] = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    }
    samp_cfg.mag_filter = VK_FILTER_LINEAR;
    samp_cfg.min_filter = VK_FILTER_LINEAR;
    samp_cfg.anisotropy_enable = true;
    samp_cfg.max_anisotropy = rndr->vk.inst.pdev_info.props.limits.maxSamplerAnisotropy;
    samp_cfg.border_color = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
    samp_cfg.compare_op = VK_COMPARE_OP_ALWAYS;
    samp_cfg.mipmap_mode = VK_SAMPLER_MIPMAP_MODE_LINEAR;

    int err = vkr_init_sampler(rndr->samplers, samp_cfg, &rndr->vk);
    if (err != err_code::VKR_NO_ERROR) {
        wlog("Failed to initialize sampler - vk err code: %d", err);
        return false;
    }
    return true;
}

intern void terminate_global_samplers(renderer *rndr)
{
    // Terminate all texture samplers
    for (u32 i = 0; i < RSAMPLER_TYPE_COUNT; ++i) {
        vkr_terminate_sampler(rndr->samplers[i], &rndr->vk);
    }
}

intern void init_geometry_stream_groups(renderer *rndr)
{
    // Geometry index/vertex buffers
    asrt(rndr->geom_groups.size == 0);
    hmap_init(&rndr->geom_group_id_map, &rndr->arenas.free_list);
}

intern void terminate_geometry_stream_groups(renderer *rndr)
{
    ilog("Terminating geometry stream groups");
    // Remove source geometry buffers
    for (u32 i = 0; i < rndr->geom_groups.size; ++i) {
        terminate_geometry_stream_group(&rndr->geom_groups[i], &rndr->vk);
    }
    rndr->geom_groups.size = 0;
    hmap_terminate(&rndr->geom_group_id_map);
}

intern void terminate_shader(rshader_info *shdr, vkr_context *vk)
{
    ilog("Terminating shader %s", shdr->name);
    for (u8 t = 0; t < RSHADER_STAGE_TYPE_COUNT; ++t) {
        vkr_terminate_shader_module(shdr->stages[t].sm, vk);
    }
    *shdr = {};
}

template<typename T>
intern void init_gpu_resource_cache(renderer *rndr, gpu_resource_cache<T> *cache, u32 elements)
{
    init_slot_pool(&cache->items, elements, &rndr->arenas.free_list);
    hmap_init(&cache->key_lut, &rndr->arenas.free_list, elements * 2);
}

template<typename T, typename TermFunc>
intern void terminate_gpu_resource_cache(renderer *rndr, gpu_resource_cache<T> *cache, TermFunc term_func, const char *lname)
{
    ilog("Terminating %u used %s (%lu total size with %lu free slots)",
         get_slot_used_count(cache->items),
         lname,
         cache->items.slots.size,
         cache->items.alloc.free_list.size);
    for (auto sliter = slot_pool_begin(&cache->items); is_valid(sliter); sliter = slot_pool_next(&cache->items, sliter)) {
        term_func(&sliter.item->gpu_d);
    }
    terminate_slot_pool(&cache->items);
    hmap_terminate(&cache->key_lut);
}

intern void init_blueprints(renderer *rndr)
{
    hmap_init(&rndr->blueprint_id_map, &rndr->arenas.free_list);
    init_slot_pool(&rndr->blueprints, MAX_BP_COUNT, &rndr->arenas.free_list);
}

intern void terminate_blueprints(renderer *rndr)
{
    ilog("Terminating render blueprints");
    while (!slot_pool_empty(rndr->blueprints)) {
        destroy_render_blueprint(rndr, slot_pool_begin(&rndr->blueprints).hndl);
    }
    terminate_slot_pool(&rndr->blueprints);
    hmap_terminate(&rndr->blueprint_id_map);
}

intern void terminate_rtechnique(rtechnique_info *info)
{
    ilog("Terminating technique %s with %lu pass pipelines", info->name, info->rpass_plines.size);
    *info = {};
}

intern void init_rproxy_items(rproxy_items *pitems, const renderer_cfg &rcfg, mem_arena *pf_arena, mem_arena_group *rndr_arenas, vkr_context *vk)
{
    init_slot_pool(&pitems->shaders, rcfg.acounts.shaders, &rndr_arenas->free_list, pf_arena);
    init_slot_pool(&pitems->techniques, rcfg.acounts.techniques, &rndr_arenas->free_list, pf_arena);
    init_ssbo_set_pool(&pitems->materials, rcfg.acounts.materials, rcfg.desc.material.user_data_sz, pf_arena, &rndr_arenas->free_list);
    init_slot_pool(&pitems->geometry, rcfg.acounts.geometries, &rndr_arenas->free_list, pf_arena);
    init_active_set_pool(&pitems->drawables, rcfg.acounts.drawables, pf_arena, &rndr_arenas->free_list);
    init_ssbo_set_pool(&pitems->transforms, rcfg.acounts.transforms, rcfg.desc.transform.user_data_sz, pf_arena, &rndr_arenas->free_list);
    rtexture_regisitry_cfg cfg{
        .render_fl = &rndr_arenas->free_list,
        .platform_fl = pf_arena,
        .scratch_stack = &rndr_arenas->stack,
        .pool_count = rcfg.texture_pool_count,
        .cfgs = rcfg.texture_pool_cfgs,
        .vk = vk,
    };
    init_rtexture_registry(&pitems->textures, cfg);
    init_resource_target_registry(&pitems->rtargets, pf_arena, rndr_arenas);
}

intern void terminate_rproxy_items(rproxy_items *pitems, vkr_context *vk)
{
    ilog("Terminating render resources...\n%u geoms, %u textures, %u mats, %u techniques, %u shdrs, %u rtextargets, %u rbuftargets, "
         "%u drawables, %u transforms",
         get_slot_used_count(pitems->geometry),
         get_slot_used_count(pitems->textures),
         get_slot_used_count(pitems->materials.items),
         get_slot_used_count(pitems->techniques),
         get_slot_used_count(pitems->shaders),
         get_slot_used_count(pitems->rtargets.buffers),
         get_slot_used_count(pitems->rtargets.textures),
         get_slot_used_count(pitems->drawables.items),
         get_slot_used_count(pitems->transforms.items));

    // Texture and buffer targets
    terminate_resource_target_registry(&pitems->rtargets, vk);

    // Geometries
    for (auto iter = slot_pool_begin(&pitems->geometry); is_valid(iter); iter = slot_pool_next(&pitems->geometry, iter)) {
        terminate_geometry(iter.item);
    }
    terminate_slot_pool(&pitems->geometry);

    // Terminate all images and image views
    terminate_rtexture_registry(&pitems->textures);

    // Materials
    terminate_ssbo_set_pool(&pitems->materials);

    // Techniques
    for (auto iter = slot_pool_begin(&pitems->techniques); is_valid(iter); iter = slot_pool_next(&pitems->techniques, iter)) {
        terminate_rtechnique(iter.item);
    }
    terminate_slot_pool(&pitems->techniques);

    // Shaders
    for (auto iter = slot_pool_begin(&pitems->shaders); is_valid(iter); iter = slot_pool_next(&pitems->shaders, iter)) {
        terminate_shader(iter.item, vk);
    }
    terminate_slot_pool(&pitems->shaders);

    // Drawables
    terminate_active_set_pool(&pitems->drawables);

    // Transforms
    terminate_ssbo_set_pool(&pitems->transforms);
}

intern void handle_window_resize(renderer *rndr)
{
    ilog("Recreating swapchain");
    // Recreating the swapchain will wait on all semaphores and fences before continuing
    auto dev = &rndr->vk.inst.device;
    vkr_device_wait_idle(dev);
    terminate_swapchain_framebuffers(rndr);
    vkr_terminate_swapchain(&dev->swapchain, &rndr->vk);
    asrt(vkr_init_swapchain(&dev->swapchain, &rndr->vk, rndr->window_pixel_size) == err_code::VKR_NO_ERROR);
    auto reg = &rndr->pitems.rtargets;
    for (auto rt_iter = slot_pool_begin(&reg->textures); is_valid(rt_iter); rt_iter = slot_pool_next(&reg->textures, rt_iter)) {
        if (rt_iter.hndl != reg->swapchain && test_flags(rt_iter.item->flags, RTARGET_TEXTURE_FLAG_RESIZE_WITH_WINDOW)) {
            rt_iter.item->cfg.dims = {dev->swapchain.extent.width, dev->swapchain.extent.height, 1};
            ilog("Resizing %s to {%u %u}", rt_iter.item->name, rt_iter.item->cfg.dims.x, rt_iter.item->cfg.dims.y);
            asrt(!rt_iter.item->iv_cfg.image);
            for (u32 fif = 0; fif < VKR_MAX_FIF; ++fif) {
                auto cur_i = &rt_iter.item->frames[fif];

                // Terminate any framebuffers associated with this image view
                // If the image is in a framebuffer with the swapchain image then it will have already have been
                // destroyed during the terminate swapchain framebuffers
                terminate_framebuffers_with_image(rndr, cur_i->view);

                vkr_terminate_image(&cur_i->image, &rndr->vk);
                vkr_terminate_image_view(cur_i->view, &rndr->vk);
                cur_i->image = {};
                cur_i->view = {};
                int result = vkr_init_image(&cur_i->image, rt_iter.item->cfg);
                asrt(result == err_code::VKR_NO_ERROR);

                // Update the image ptr
                rt_iter.item->iv_cfg.image = &cur_i->image;
                result = vkr_init_image_view(&cur_i->view, rt_iter.item->iv_cfg, &rndr->vk);
                asrt(result == err_code::VKR_NO_ERROR);
            }

            // Restore the image pointer to null
            rt_iter.item->iv_cfg.image = nullptr;
        }
    }
}

intern constexpr s64 WINDOW_RESIZE_DEBOUNCE_NS = 50000000;

intern bool window_resize_continue_check(renderer *rndr)
{
    // These stopwatch calls use live clock as they are before the frame lap_stopwatch. It's fine - they are not in
    // the hot path.
    if (test_flags(rndr->flags, RENDERER_FLAG_WINDOW_RESIZED)) {
        rndr->swapchain_resize_deadline = stopwatch_elapsed_ns(&rndr->sw) + WINDOW_RESIZE_DEBOUNCE_NS;
        unset_flags(rndr->flags, RENDERER_FLAG_WINDOW_RESIZED);
        return false;
    }
    if (rndr->swapchain_resize_deadline > 0) {
        if (stopwatch_elapsed_ns(&rndr->sw) < rndr->swapchain_resize_deadline) return false;
        // If the window is minimized, don't render
        if (rndr->window_pixel_size.w == 0 || rndr->window_pixel_size.h == 0) return false;
        handle_window_resize(rndr);
        rndr->swapchain_resize_deadline = 0;
    }
    return true;
}

// Everything on a fif's list is safe to free once that fif's fence has signaled - either it was recorded in to that
// fif's command buffer, or it was pushed here because that fif held the most recent submission that could have used it
intern void process_deferred_frees(renderer *rndr, idx_t fif)
{
    auto frees = &rndr->deferred_frees[fif];
    for (sizet i = 0; i < frees->size; ++i) {
        auto cur = &(*frees)[i];
        switch (cur->type) {
        case (DEFERRED_FREE_TYPE_BUFFER):
            vkr_terminate_buffer(&cur->buf, &rndr->vk);
            break;
        case (DEFERRED_FREE_TYPE_IMAGE):
            vkr_terminate_image(&cur->img, &rndr->vk);
            break;
        case (DEFERRED_FREE_TYPE_IMAGE_VIEW):
            vkr_terminate_image_view(cur->iv, &rndr->vk);
            break;
        case (DEFERRED_FREE_TYPE_PIPELINE):
            vkr_terminate_pipeline(cur->pl, &rndr->vk);
            break;
        case (DEFERRED_FREE_TYPE_VIRTUAL_ALLOC):
            vmaVirtualFree(cur->valloc.block, cur->valloc.alloc);
            break;
        default:
            elog("Invalid deferred free type recognized for %d", (u32)cur->type);
        }
    }
    // Don't need to call any dtors
    frees->size = 0;
}

intern void release_geometry_render_resources(renderer *rndr, rgeom_info *item, idx_t prev_fif)
{
    deferred_free df{.type = DEFERRED_FREE_TYPE_VIRTUAL_ALLOC};
    df.valloc = {item->vert_block, item->vert_mem};
    arr_push_back(&rndr->deferred_frees[prev_fif], df);
    item->vert_block = VK_NULL_HANDLE;
    item->vert_mem = VK_NULL_HANDLE;
    item->vert_offset = 0;

    df.valloc = {item->ind_block, item->ind_mem};
    arr_push_back(&rndr->deferred_frees[prev_fif], df);
    item->ind_block = VK_NULL_HANDLE;
    item->ind_mem = VK_NULL_HANDLE;
    item->ind_offset = 0;
}

intern void process_destroy_geom_event(renderer *rndr, const rgeom_handle &hndl, idx_t prev_fif)
{
    auto item = get_slot_item(&rndr->pitems.geometry, hndl);
    asrt(item);
    clear_slot(&rndr->pitems.geometry, hndl);
    release_geometry_render_resources(rndr, item, prev_fif);
}

intern void process_rgeom_upsert_event(renderer *rndr, const rproxy_upsert_rgeom_event &ev, idx_t fif)
{
    auto geom_item = get_slot_item(&rndr->pitems.geometry, ev.hndl);
    if (geom_item) {
        auto prev_fif = get_prev_fif(fif);
        release_geometry_render_resources(rndr, geom_item, prev_fif);
    }
    else {
        geom_item = place_slot(&rndr->pitems.geometry, ev.hndl);
    }

    auto gp = &rndr->geom_groups[ev.group];
    auto layout = &gp->layouts[ev.layout];

    // Set the vert/ind blocks
    geom_item->vert_block = layout->vert_block;
    geom_item->ind_block = gp->indices_block;
    strncpy(geom_item->name, ev.name, SMALL_STR_LEN - 1);

    // Copy subgeom data
    arr_copy(&geom_item->subgeom_vert_ind_counts, &ev.subgeom_vert_ind_counts);

    // This info is shared between the vert stream and ind stream virtual alloc
    VmaVirtualAllocationCreateInfo alloc_ci{};
    alloc_ci.flags = VMA_VIRTUAL_ALLOCATION_CREATE_STRATEGY_MIN_MEMORY_BIT;
    alloc_ci.pUserData = geom_item->name;

    // Create the virtual allocation using vert stream 0 which dictates the vert offset in to each stream
    alloc_ci.alignment = layout->vert_layout.bindings[0].stride;
    alloc_ci.size = ev.vert_count * alloc_ci.alignment;

    // A failed virtual allocation means the stream group is full - that is a sizing problem, not something the sim can
    // recover from, so it asserts like every other render side create failure
    VkDeviceSize vert_stream_byte_offset{};
    s32 result = vmaVirtualAllocate(geom_item->vert_block, &alloc_ci, &geom_item->vert_mem, &vert_stream_byte_offset);
    asrt(result == err_code::VKR_NO_ERROR && "Vma virtual allocate for vert stream failed");
    asrt(vert_stream_byte_offset % alloc_ci.alignment == 0);
    geom_item->vert_offset = vert_stream_byte_offset / alloc_ci.alignment;

    // Create the virtual allocation for indices
    alloc_ci.alignment = sizeof(ind_t);
    alloc_ci.size = ev.ind_count * alloc_ci.alignment;
    VkDeviceSize ind_stream_byte_offset{};
    result = vmaVirtualAllocate(geom_item->ind_block, &alloc_ci, &geom_item->ind_mem, &ind_stream_byte_offset);
    asrt(result == err_code::VKR_NO_ERROR && "Vma virtual allocate for indices stream failed");
    asrt(ind_stream_byte_offset % alloc_ci.alignment == 0);
    geom_item->ind_offset = ind_stream_byte_offset / alloc_ci.alignment;

    rupload_op uop{.type = RUPLOAD_OP_GEOMETRY};
    uop.geom.gslot = ev.hndl;
    uop.geom.group = ev.group;
    uop.geom.layout = ev.layout;
    // Copy our regions - these have size and srcOffset set correctly, we still need to fill dstOffset
    arr_copy(&uop.geom.regions, &ev.regions);
    // Copy the staging buf handles
    arr_copy(&uop.geom.staging_bufs, &ev.staging_bufs);

    // Now set the region dstOffsets
    for (u32 i = 0; i < ev.regions.size; ++i) {
        b8 is_ind_region = (i == ev.regions.size - 1);
        // If we are the last region, it is the index buffer
        sizet offset = is_ind_region ? geom_item->ind_offset : geom_item->vert_offset;
        u32 stride = is_ind_region ? sizeof(ind_t) : layout->vert_layout.bindings[i].stride;
        uop.geom.regions[i].dstOffset = offset * stride;
    }

    // Add the upload to our list
    arr_push_back(&rndr->pending_uploads[uop.type], uop);
}

intern void process_destroy_tex_event(renderer *rndr, const rtexture_handle &hndl)
{
    auto pool = &rndr->pitems.textures.pools[hndl.pool_idx];
    auto item = get_slot_item(&pool->tpool, hndl.hndl);
    asrt(item);
    clear_slot(&pool->tpool, hndl.hndl);
}

intern void process_rtexture_upsert_event(renderer *rndr, const rproxy_upsert_rtexture_event &ev, idx_t)
{
    auto pool = &rndr->pitems.textures.pools[ev.hndl.pool_idx];
    auto titem = get_slot_item(&pool->tpool, ev.hndl.hndl);
    if (titem) {
        // Nothing to do - textures are all preallocated in the slot pool
    }
    else {
        titem = place_slot(&pool->tpool, ev.hndl.hndl);
    }

    strncpy(titem->name, ev.name, SMALL_STR_LEN - 1);
    // Push an event to an internal queue
    rupload_op uop{.type = RUPLOAD_OP_TEXTURE};
    uop.texture.staging_buf = ev.staging_buf;
    uop.texture.tslot = ev.hndl;
    arr_push_back(&rndr->pending_uploads[uop.type], uop);
}

intern void release_texture_target_render_resources(renderer *rndr, rtexture_target *item)
{
    // Add in our deferred frees
    for (u32 i = 0; i < VKR_MAX_FIF; ++i) {
        deferred_free df{};
        df.type = DEFERRED_FREE_TYPE_IMAGE;
        df.img = item->frames[i].image;
        arr_push_back(&rndr->deferred_frees[i], df);

        df.type = DEFERRED_FREE_TYPE_IMAGE_VIEW;
        df.iv = item->frames[i].view;
        arr_push_back(&rndr->deferred_frees[i], df);
    }
}

intern void process_destroy_tex_target_event(renderer *rndr, const rtexture_target_handle &hndl)
{
    auto item = get_slot_item(&rndr->pitems.rtargets.textures, hndl);
    asrt(item);
    clear_slot(&rndr->pitems.rtargets.textures, hndl);
    release_texture_target_render_resources(rndr, item);
}

intern void process_rtexture_target_upsert_event(renderer *rndr, const rproxy_upsert_rtexture_target_event &ev, idx_t)
{
    auto item = get_slot_item(&rndr->pitems.rtargets.textures, ev.hndl);
    if (item) {
        release_texture_target_render_resources(rndr, item);
    }
    else {
        item = place_slot(&rndr->pitems.rtargets.textures, ev.hndl);
    }

    auto dev = &rndr->vk.inst.device;

    strncpy(item->name, ev.name, SMALL_STR_LEN - 1);
    item->flags = ev.flags;

    // If parameter not here its cause I want to leave at default on purpose
    item->cfg.format = get_vk_format(ev.format);
    bool is_color = (ev.type == RTARGET_TEXTURE_TYPE_COLOR || ev.type == RTARGET_TEXTURE_TYPE_CUBE_COLOR);
    item->cfg.usage =
        VK_IMAGE_USAGE_SAMPLED_BIT | (is_color ? VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT : VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
    item->cfg.im_create_flags = ev.type > RTARGET_TEXTURE_TYPE_DEPTH ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0;
    item->cfg.dims = test_flags(ev.flags, RTARGET_TEXTURE_FLAG_RESIZE_WITH_WINDOW)
                         ? uvec3{dev->swapchain.extent.width, dev->swapchain.extent.height, 1u}
                         : uvec3{ev.dims, 1u};
    item->cfg.mem_usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    item->cfg.alloc_flags = VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT;
    item->cfg.array_layers = ev.type > RTARGET_TEXTURE_TYPE_DEPTH ? 6u : 1u;
    item->cfg.priority = 1.0f;
    item->cfg.user_data = item->name;
    item->cfg.vma_alloc = &dev->vma_alloc;

    item->iv_cfg.view_type = ev.type > RTARGET_TEXTURE_TYPE_DEPTH ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D;
    item->iv_cfg.srange.baseArrayLayer = 0;
    item->iv_cfg.srange.layerCount = 1;
    item->iv_cfg.srange.baseMipLevel = 0;
    item->iv_cfg.srange.levelCount = 1;
    item->iv_cfg.srange.aspectMask = is_color ? VK_IMAGE_ASPECT_COLOR_BIT : VK_IMAGE_ASPECT_DEPTH_BIT;

    for (int i = 0; i < VKR_MAX_FIF; ++i) {
        auto cur_i = &item->frames[i];

        // Set config pointers
        cur_i->cfg = &item->cfg;
        cur_i->iv_cfg = &item->iv_cfg;

        int result = vkr_init_image(&cur_i->image, *cur_i->cfg);
        asrt(result == err_code::VKR_NO_ERROR);

        // Update image pointer, set config
        item->iv_cfg.image = &cur_i->image;
        result = vkr_init_image_view(&cur_i->view, *cur_i->iv_cfg, &rndr->vk);
        asrt(result == err_code::VKR_NO_ERROR);
    }

    // So we don't forget to update this to each per fif image on doing any resizes
    item->iv_cfg.image = nullptr;
}

intern void release_buffer_target_render_resources(renderer *rndr, rbuffer_target *item)
{
    // Add in our deferred frees
    for (u32 i = 0; i < VKR_MAX_FIF; ++i) {
        deferred_free df{};
        df.type = DEFERRED_FREE_TYPE_BUFFER;
        df.buf = item->frames[i].buffer;
        arr_push_back(&rndr->deferred_frees[i], df);
    }
}

intern void process_destroy_buf_target_event(renderer *rndr, const rbuffer_target_handle &hndl)
{
    auto item = get_slot_item(&rndr->pitems.rtargets.buffers, hndl);
    asrt(item);
    clear_slot(&rndr->pitems.rtargets.buffers, hndl);
    release_buffer_target_render_resources(rndr, item);
}

intern void process_rbuffer_target_upsert_event(renderer *rndr, const rproxy_upsert_rbuffer_target_event &ev, idx_t)
{
    rbuffer_target *item = get_slot_item(&rndr->pitems.rtargets.buffers, ev.hndl);
    if (item) {
        release_buffer_target_render_resources(rndr, item);
    }
    else {
        item = place_slot(&rndr->pitems.rtargets.buffers, ev.hndl);
    }

    strncpy(item->name, ev.name, SMALL_STR_LEN - 1);
    // TODO: Don't actually just have cfg in the ci - edit this to only include actual needed things - for now we just
    // use it
    item->cfg = ev.cfg;
    item->cfg.user_data = item->name;
    for (int i = 0; i < VKR_MAX_FIF; ++i) {
        auto cur_b = &item->frames[i];
        // Update config pointer
        cur_b->cfg = &item->cfg;
        int result = vkr_init_buffer(&cur_b->buffer, *cur_b->cfg);
        asrt(result == err_code::VKR_NO_ERROR);
    }
}

intern void release_shader_render_resources(rshader_info *item, vkr_context *vk)
{
    for (u32 j = 0; j < RSHADER_STAGE_TYPE_COUNT; ++j) {
        auto stage = &item->stages[j];
        vkr_terminate_shader_module(stage->sm, vk);
        stage->sm = VK_NULL_HANDLE;
        stage->specialized_info = nullptr;
        memset(stage->entry_point, 0, SMALL_STR_LEN);
    }
}

intern void process_destroy_shdr_event(renderer *rndr, const rshader_handle &hndl)
{
    auto item = get_slot_item(&rndr->pitems.shaders, hndl);
    asrt(item);
    clear_slot(&rndr->pitems.shaders, hndl);
    release_shader_render_resources(item, &rndr->vk);
}

intern void process_rshader_upsert_event(renderer *rndr, const rproxy_upsert_rshader_event &ev, idx_t)
{
    rshader_info *shdr = get_slot_item(&rndr->pitems.shaders, ev.hndl);
    if (shdr) {
        release_shader_render_resources(shdr, &rndr->vk);
    }
    else {
        shdr = place_slot(&rndr->pitems.shaders, ev.hndl);
    }

    strncpy(shdr->name, ev.name, SMALL_STR_LEN - 1);
    for (u8 i = 0; i < RSHADER_STAGE_TYPE_COUNT; ++i) {
        shdr->stages[i] = ev.stages[i];
    }
}

intern void process_rmaterial_upsert_event(renderer *rndr, const rproxy_upsert_rmaterial_event &ev, idx_t)
{
    auto mat = get_slot_item(&rndr->pitems.materials.items, ev.hndl);
    if (!mat) mat = place_slot(&rndr->pitems.materials.items, ev.hndl);

    strncpy(mat->name, ev.name, SMALL_STR_LEN - 1);
    mat->dstate = ev.dstate;
    mat->override_mask = ev.override_mask;
    arr_copy(&mat->techs, &ev.techs);
    arr_copy(&mat->textures, &ev.textures);

    // Copy ssbo extra data. If none then user_data_sz will be zero and ssbo_block will be nullptr
    auto user_data_sz = rndr->desc_info.material_ssbo.user_data_sz;
    void *ssbo_block = get_ssbo_user_data_block(&rndr->pitems.materials, ev.hndl.sid.si, user_data_sz);
    memcpy(ssbo_block, ev.ssbo_user_data, user_data_sz);

    // Set dirty bit
    bitset_set_bit(ev.hndl.sid.si, rndr->pitems.materials.dirty.data);

    // Clear all settle bits
    for (u8 fif = 0; fif < VKR_MAX_FIF; ++fif) {
        bitset_clear_bit(ev.hndl.sid.si, rndr->pitems.materials.settle[fif].data);
    }
}

intern void release_technique_render_resouces(renderer *rndr, rtechnique_info *item, idx_t prev_fif)
{
    for (u32 j = 0; j < item->rpass_plines.size; ++j) {
        auto pass = &item->rpass_plines[j];
        auto pl_item = get_slot_item(&rndr->pline_cache.items, pass->pline);
        asrt(release_slot(&rndr->pline_cache.items, pass->pline));
        asrt(hmap_remove(&rndr->pline_cache.key_lut, pl_item->key));

        deferred_free df{};
        df.type = DEFERRED_FREE_TYPE_PIPELINE;
        df.pl = (VkPipeline)pl_item->gpu_d;
        arr_push_back(&rndr->deferred_frees[prev_fif], df);
    }
    item->rpass_plines.size = 0;
}

intern void process_destroy_tech_event(renderer *rndr, const rtechnique_handle &hndl, idx_t prev_fif)
{
    auto item = get_slot_item(&rndr->pitems.techniques, hndl);
    asrt(item);
    clear_slot(&rndr->pitems.techniques, hndl);
    release_technique_render_resouces(rndr, item, prev_fif);
}

intern void process_rtechnique_upsert_event(renderer *rndr, const rproxy_upsert_rtechnique_event &ev, idx_t fif)
{
    auto rt_info = get_slot_item(&rndr->pitems.techniques, ev.hndl);
    if (rt_info) {
        idx_t prev_fif = get_prev_fif(fif);
        release_technique_render_resouces(rndr, rt_info, prev_fif);
    }
    else {
        rt_info = place_slot(&rndr->pitems.techniques, ev.hndl);
    }

    strncpy(rt_info->name, ev.name, SMALL_STR_LEN - 1);
    rt_info->rbp = ev.rbp;
    auto rbp_bp = get_render_blueprint(rndr, rt_info->rbp);
    asrt(rbp_bp);

    for (u32 i = 0; i < ev.passes.size; ++i) {
        auto cur_desc = &ev.passes[i];
        auto rbpp_i = find_rbp_pass(rbp_bp, cur_desc->bp_info.pid);
        asrt(rbpp_i < rbp_bp->passes.size);
        auto rbpp = &rbp_bp->passes[rbpp_i];
        asrt(cur_desc->bp_info.spi < rbpp->subpasses.size);

        auto shdr = get_slot_item(&rndr->pitems.shaders, cur_desc->shader);
        asrt(shdr);

        // Stream group stuff
        idx_t geom_gp = find_geometry_stream_group(rndr, rbpp->geom_streams_group);
        geom_stream_group *gsg = get_idxn_arr_item(rndr->geom_groups, geom_gp);
        asrt(gsg);
        asrt(cur_desc->geom_buffer_layout < gsg->layouts.size);
        auto vert_layout = get_idxn_arr_item(gsg->layouts, cur_desc->geom_buffer_layout);
        asrt(vert_layout);

        vkr_pipeline_cfg cfg{};
        cfg.rpass = (VkRenderPass)rbpp->vk_handle;
        cfg.subpass = cur_desc->bp_info.spi;
        cfg.vert_desc = vert_layout->vert_layout;
        cfg.layout_hndl = rndr->desc_info.pline_layout;

        ////////////////////
        // Shader Modules //
        ////////////////////
        vkr_pipeline_cfg_shader_stage stages[RSHADER_STAGE_TYPE_COUNT];
        cfg.stage_cnt = 0;
        for (u32 i = 0; i < RSHADER_STAGE_TYPE_COUNT; ++i) {
            if (shdr->stages[i].sm != VK_NULL_HANDLE) {
                auto stype = (rshader_stage_type)i;
                ++cfg.stage_cnt;
                stages[i].stage = get_vk_shader_stage_flag_bit(stype);
                stages[i].entry_point = shdr->stages[i].entry_point;
                stages[i].module = shdr->stages[i].sm;
                stages[i].specialized_info = shdr->stages[i].specialized_info;
            }
        }
        cfg.stages = stages;

        ////////////////////
        // Dynamic States //
        ////////////////////
        VkDynamicState dyn_states[] = {
            VK_DYNAMIC_STATE_VIEWPORT,
            VK_DYNAMIC_STATE_SCISSOR,
            VK_DYNAMIC_STATE_DEPTH_BIAS,
            VK_DYNAMIC_STATE_BLEND_CONSTANTS,
            VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK,
            VK_DYNAMIC_STATE_STENCIL_WRITE_MASK,
            VK_DYNAMIC_STATE_STENCIL_REFERENCE,
            VK_DYNAMIC_STATE_CULL_MODE,
            VK_DYNAMIC_STATE_FRONT_FACE,
            VK_DYNAMIC_STATE_STENCIL_TEST_ENABLE,
            VK_DYNAMIC_STATE_STENCIL_OP,
        };
        cfg.dynamic_states = dyn_states;
        cfg.dynamic_state_count = ARR_SIZE(dyn_states);

        //////////////
        // Viewports //
        //////////////
        // Dynamic - don't care
        cfg.viewports = nullptr;
        // Fixed
        cfg.vp_count = 1;

        /////////////
        // Scissor //
        /////////////
        // Dynamic - don't care
        cfg.scissors = nullptr;
        // Fixed
        cfg.scissor_count = 1;

        ////////////////////
        // Input Assembly //
        ////////////////////
        cfg.input_assembly.primitive_restart_enable = test_flags(cur_desc->tmask, RTECHNIQUE_DESC_FLAG_PRIMITIVE_RESTART_ENABLED);
        cfg.input_assembly.primitive_topology = get_vk_prim_topoloty(cur_desc->topology);

        /////////////////
        // Tesselation //
        /////////////////
        cfg.tessellation.patch_control_points = cur_desc->tess_patch_control_points;

        ///////////////////
        // Rasterization //
        ///////////////////
        cfg.raster.depth_clamp_enable = test_flags(cur_desc->tmask, RTECHNIQUE_DESC_FLAG_CLAMP_DEPTH);
        cfg.raster.rasterizer_discard_enable = test_flags(cur_desc->tmask, RTECHNIQUE_DESC_FLAG_DISCARD_RASTERIZER);
        cfg.raster.polygon_mode = get_vk_polygon_mode(cur_desc->poly_mode);
        // Fixed
        cfg.raster.line_width = 1.0f;
        cfg.raster.depth_bias_enable = test_flags(cur_desc->tmask, RTECHNIQUE_DESC_FLAG_DEPTH_BIAS);
        // Dynamic - don't care
        cfg.raster.cull_mode = VK_CULL_MODE_BACK_BIT;
        // Dynamic - don't care
        cfg.raster.front_face = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        // All of these valuess are dynamic - don't care
        cfg.raster.depth_bias_constant_factor = 0.0f;
        cfg.raster.depth_bias_slope_factor = 0.0f;
        cfg.raster.depth_bias_clamp = 0.0f;

        ///////////////
        // Blending  //
        ///////////////
        // Dynmic - don't care
        cfg.col_blend.blend_constants = {1.0f};
        cfg.col_blend.logic_op = get_vk_logic_op(cur_desc->logic_op);
        cfg.col_blend.logic_op_enabled = test_flags(cur_desc->tmask, RTECHNIQUE_DESC_FLAG_BLEND_LOGIC_OP);

        // We are setting all color attachments to have same blending - not all GPUs support different blending per att, so this is easier
        // to manage and more compatible.
        cfg.col_blend.attachments.size = get_rbp_slot_count(*rbpp, RBP_RES_USAGE_FLAG_COLOR_ATTACHMENT);
        for (u32 i = 0; i < cfg.col_blend.attachments.size; ++i) {
            auto cfg_att = &cfg.col_blend.attachments[i];
            auto desc_att = &cur_desc->atts_blending;
            cfg_att->blendEnable = desc_att->blend_enable;
            // Directly converts - just typedeffed u32
            cfg_att->colorWriteMask = desc_att->write_mask;

            // Color op
            cfg_att->colorBlendOp = get_vk_blend_op(desc_att->color.op);
            cfg_att->srcColorBlendFactor = get_vk_blend_factor(desc_att->color.src);
            cfg_att->dstColorBlendFactor = get_vk_blend_factor(desc_att->color.dst);

            // Alpha op
            cfg_att->alphaBlendOp = get_vk_blend_op(desc_att->alpha.op);
            cfg_att->srcAlphaBlendFactor = get_vk_blend_factor(desc_att->alpha.src);
            cfg_att->dstAlphaBlendFactor = get_vk_blend_factor(desc_att->alpha.dst);
        }

        ///////////////////
        // Depth Stencil //
        ///////////////////
        cfg.depth_stencil.depth_test_enable = test_flags(cur_desc->tmask, RTECHNIQUE_DESC_FLAG_DEPTH_TEST);
        cfg.depth_stencil.depth_write_enable = test_flags(cur_desc->tmask, RTECHNIQUE_DESC_FLAG_DEPTH_WRITE);
        cfg.depth_stencil.depth_compare_op = get_vk_compare_op(cur_desc->depth_compare_op);
        cfg.depth_stencil.depth_bounds_test_enable = test_flags(cur_desc->tmask, RTECHNIQUE_DESC_FLAG_DEPTH_BOUNDS_TEST);
        cfg.depth_stencil.min_depth_bounds = cur_desc->depth_bounds.x;
        cfg.depth_stencil.max_depth_bounds = cur_desc->depth_bounds.y;
        // Dynamic - don't care
        cfg.depth_stencil.stencil_test_enable = false;
        // Dynamic - don't care
        cfg.depth_stencil.front = {};
        // Dynamic - don't care
        cfg.depth_stencil.back = {};

        /////////////////////
        // Create pipeline //
        /////////////////////
        key_t key = ((u64)ev.hndl.sid.si << 32) | ((u64)rbpp_i << 16) | (u64)cur_desc->bp_info.spi;
        ilog("Creating new pipeline for key %lu", key);
        auto new_slot = acquire_slot(&rndr->pline_cache.items);
        asrt(is_valid(new_slot) && "Out of pipeline slots");
        new_slot.item->key = key;
        int result = vkr_init_pipeline((VkPipeline *)&new_slot.item->gpu_d, cfg, &rndr->vk);
        asrt(result == err_code::VKR_NO_ERROR);
        asrt(hmap_insert(&rndr->pline_cache.key_lut, key, new_slot.hndl));

        // Set the technique values
        rt_info->rpass_plines[i].bp_pass = rbpp_i;
        rt_info->rpass_plines[i].subpass = cur_desc->bp_info.spi;
        rt_info->rpass_plines[i].pline = new_slot.hndl;

        rt_info->rpass_plines[i].dstate = cur_desc->dstate;
        rt_info->rpass_plines[i].can_override = cur_desc->dstate_can_override;
        ++rt_info->rpass_plines.size;
    }
}

template<class T, sizet N, class Func>
intern void process_rproxy_event(renderer *rndr, spsc_queue<T, N> *q, idx_t fif, Func f)
{
    T ev{};
    spsc_pop(q, &ev);
    f(rndr, ev, fif);
}

intern void process_destroy_mat_event(renderer *rndr, const rmaterial_handle &hndl)
{
    auto item = get_slot_item(&rndr->pitems.materials.items, hndl);
    asrt(item);
    clear_slot(&rndr->pitems.materials.items, hndl);
    bitset_clear_bit(hndl.sid.si, rndr->pitems.materials.dirty.data);
    for (u8 fif = 0; fif < VKR_MAX_FIF; ++fif) {
        bitset_clear_bit(hndl.sid.si, rndr->pitems.materials.settle[fif].data);
    }
}

intern void process_rproxy_destroy_event(renderer *rndr, idx_t fif)
{
    rproxy_destroy_event ev{};
    spsc_pop(&rndr->proxy_events.rdestroy_q, &ev);
    idx_t prev_fif = get_prev_fif(fif);
    switch (ev.type) {
    case (RPROXY_DESTROY_EVENT_TEXTURE_TARGET):
        process_destroy_tex_target_event(rndr, ev.ttar);
        break;
    case (RPROXY_DESTROY_EVENT_BUFFER_TARGET):
        process_destroy_buf_target_event(rndr, ev.btar);
        break;
    case (RPROXY_DESTROY_EVENT_SHADER):
        process_destroy_shdr_event(rndr, ev.shdr);
        break;
    case (RPROXY_DESTROY_EVENT_TECHNIQUE):
        process_destroy_tech_event(rndr, ev.tech, prev_fif);
        break;
    case (RPROXY_DESTROY_EVENT_TEXTURE):
        process_destroy_tex_event(rndr, ev.tex);
        break;
    case (RPROXY_DESTROY_EVENT_GEOM):
        process_destroy_geom_event(rndr, ev.geom, prev_fif);
        break;
    case (RPROXY_DESTROY_EVENT_MATERAL):
        process_destroy_mat_event(rndr, ev.mat);
        break;
    default:
        elog("Invalid event type %d", ev.type);
    }
}

intern void process_frame_proxy_events(renderer *rndr, idx_t fif)
{
    // Drained in this order - the queue a create pushed to is what decides when it gets processed
    u8 ev_type{};
    while (spsc_pop(&rndr->proxy_events.frame_ops, &ev_type)) {
        switch (ev_type) {
        case RPROXY_EVENTQ_UPSERT_RTEX_TARGET:
            process_rproxy_event(rndr, &rndr->proxy_events.rtex_target_upsert_q, fif, process_rtexture_target_upsert_event);
            break;
        case RPROXY_EVENTQ_UPSERT_RBUF_TARGET:
            process_rproxy_event(rndr, &rndr->proxy_events.rbuf_target_upsert_q, fif, process_rbuffer_target_upsert_event);
            break;
        case RPROXY_EVENTQ_UPSERT_RSHDR:
            process_rproxy_event(rndr, &rndr->proxy_events.rshdr_upsert_q, fif, process_rshader_upsert_event);
            break;
        case RPROXY_EVENTQ_UPSERT_RTECH:
            process_rproxy_event(rndr, &rndr->proxy_events.rtech_upsert_q, fif, process_rtechnique_upsert_event);
            break;
        case RPROXY_EVENTQ_UPSERT_RTEX:
            process_rproxy_event(rndr, &rndr->proxy_events.rtex_upsert_q, fif, process_rtexture_upsert_event);
            break;
        case RPROXY_EVENTQ_UPSERT_RGEOM:
            process_rproxy_event(rndr, &rndr->proxy_events.rgeom_upsert_q, fif, process_rgeom_upsert_event);
            break;
        case RPROXY_EVENTQ_UPSERT_RMAT:
            process_rproxy_event(rndr, &rndr->proxy_events.rmat_upsert_q, fif, process_rmaterial_upsert_event);
            break;
        case RPROXY_EVENTQ_DESTROY:
            process_rproxy_destroy_event(rndr, fif);
            break;
        default:
            elog("Invalid event type %d", ev_type);
        }
    }
}

intern void record_pending_texture_upload(renderer *rndr, VkCommandBuffer cmd_buf, idx_t fif, const rupload_texture_op &top)
{
    rtexture_pool_item_ref rt{.hndl = top.tslot.hndl};
    auto pool = &rndr->pitems.textures.pools[top.tslot.pool_idx];
    rt.item = get_slot_item(&pool->tpool, rt.hndl);

    // If !rt.item, destroyed before its upload got recorded - nothing to upload, but the staging buffer still needs to go
    if (rt.item) {
        vkr_upload_to_texture_slots(pool, cmd_buf, &rt, 1, &top.staging_buf);
    }

    // The copy above only just got recorded - the staging buffer has to stay alive until this fif's submit has
    // actually completed on the GPU
    deferred_free df{.type = DEFERRED_FREE_TYPE_BUFFER, .buf = top.staging_buf};
    arr_push_back(&rndr->deferred_frees[fif], df);
}

intern void record_pending_geom_upload(renderer *rndr, VkCommandBuffer cmd_buf, idx_t fif, const rupload_geometry_op &gop)
{
    auto gp = &rndr->geom_groups[gop.group];
    auto layout = &gp->layouts[gop.layout];
    asrt(gop.regions.size == gop.staging_bufs.size);
    asrt(gop.staging_bufs.size == layout->vert_streams.size + 1);
    for (u32 i = 0; i < gop.staging_bufs.size; ++i) {
        bool is_ind_buf = (i == gop.staging_bufs.size - 1);
        auto *buf = is_ind_buf ? &gp->indice_stream.buffer : &layout->vert_streams[i].buffer;
        vkr_upload_buffer_data(buf, &gop.staging_bufs[i], &gop.regions[i], 1, cmd_buf);

        // The copy above only just got recorded - the staging buffer has to stay alive until this fif's submit has
        // actually completed on the GPU
        deferred_free df{.type = DEFERRED_FREE_TYPE_BUFFER, .buf = gop.staging_bufs[i]};
        arr_push_back(&rndr->deferred_frees[fif], df);
    }
}

u8 begin_render_frame(renderer *rndr)
{
    auto dev = &rndr->vk.inst.device;

    // Update finished frames which is used to get the current frame
    idx_t fif = get_fif_ind(rndr);
    auto *cur_fif = &rndr->fifs[fif];

    // Add all new proxy objects
    process_frame_proxy_events(rndr, fif);

    // Window resize
    if (!window_resize_continue_check(rndr)) {
        return INVALID_U8_IDX;
    }

    // We wait until this FIF's fence has been triggered before rendering the frame. FIF fences are created in a
    // triggered state so there will be no waiting on the first time. We then reset the fence (aka set it to
    // untriggered) and it is passed to the vkQueueSubmit call to trigger it again. So if not the first time rendering
    // this FIF, we are waiting for the vkQueueSubmit from the previous time this FIF was rendered to complete
    int vk_res = vkWaitForFences(dev->hndl, 1, &cur_fif->in_flight, VK_TRUE, UINT64_MAX);
    asrt(vk_res == VK_SUCCESS);

    // The fence going off means the GPU is done with everything this fif submitted last go-round, so anything that was
    // waiting on that to be destroyed can go now
    process_deferred_frees(rndr, fif);

    /////////////////////////////////
    // Acquire Swapchain Image Ind //
    /////////////////////////////////
    // Acquire the image, signal the image_avail semaphore once the image has been acquired. We get the index back, but
    // that doesn't mean the image is ready. The image is only ready (on the GPU side) once the image avail semaphore is triggered
    vk_res =
        vkAcquireNextImageKHR(dev->hndl, dev->swapchain.swapchain, UINT64_MAX, cur_fif->image_avail, VK_NULL_HANDLE, &cur_fif->cur_im_ind);

    // If the image is out of date we need to recreate the swapchain and our caller needs to exit early as
    // well. It seems that on some platforms, if the result from above is out of date or suboptimal, the semaphore
    // associated with it will never get triggered. So if we were to continue and just resize at the end of frame it
    // wouldn't work because the queue submit would never fire as it depends on this image available semaphore.
    // We use live stopwatch elapsed here as we don't call lap_stopwatch until after these waiting calls to keep the
    // render clock as close to possible as live
    if (vk_res == VK_ERROR_OUT_OF_DATE_KHR) {
        rndr->swapchain_resize_deadline = stopwatch_elapsed_ns(&rndr->sw) + WINDOW_RESIZE_DEBOUNCE_NS;
        return INVALID_U8_IDX;
    }
    asrt(vk_res == VK_SUCCESS || vk_res == VK_SUBOPTIMAL_KHR);

    // Split now that we have no more early returns
    lap_stopwatch(&rndr->sw);

    // Reset command pool
    for (u32 ti = 0; ti < cur_fif->thread_pools.size; ++ti) {
        vk_res = vkResetCommandPool(dev->hndl, cur_fif->thread_pools[ti].pool, {});
        asrt(vk_res == VK_SUCCESS);
    }

    reset_arena(&rndr->manifest_flinear);

    /////////////////////
    // Reset FIF Fence //
    /////////////////////
    // Here we reset the fence for the current frame fence as we know we are going to call queue submit which is the
    // only thing that will trigger the fence - so this is why this reset needs to come here (rather than right after
    // waiting) because if we return early due to swapchain resize, and we had reset the fence, then the next time our
    // frame came around we would just be stuck waiting forever
    vk_res = vkResetFences(dev->hndl, 1, &cur_fif->in_flight);
    asrt(vk_res == VK_SUCCESS);

    // Update our special swapchain handle
    auto sw = &rndr->vk.inst.device.swapchain;
    auto swapchain = get_rtexture_target(rndr, rndr->pitems.rtargets.swapchain);
    swapchain->frames[fif].view = sw->image_views[cur_fif->cur_im_ind];
    swapchain->frames[fif].image = sw->images[cur_fif->cur_im_ind];
    swapchain->frames[fif].state = {};

// Start GUI frame
#ifdef USE_IMGUI
    ImGui_ImplVulkan_NewFrame();
#endif
    return fif;
}

bool end_render_frame(rmanifest *m)
{
    asrt(m);
    auto dev = &m->rndr->vk.inst.device;
    auto *cur_frame = &m->rndr->fifs[m->fif];

    ////////////////////////////
    // Record Command Buffers //
    ////////////////////////////
    if (!execute_manifest(m)) {
        return false;
    }
    // Just use buf 0 for now
    auto buf = cur_frame->thread_pools[0].buf;

    //////////////////////////////////
    // Submit command buffer to GPU //
    //////////////////////////////////
    // Get the info ready to submit our command buffer to the queue. We need to wait until the image avail semaphore has
    // signaled, and then we need to trigger the render finished signal once the the command buffer completes
    VkSubmitInfo submit_info{};
    VkPipelineStageFlags wait_stages[] = {VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT};
    submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit_info.waitSemaphoreCount = 1;
    submit_info.pWaitSemaphores = &cur_frame->image_avail;
    submit_info.pWaitDstStageMask = wait_stages;
    submit_info.commandBufferCount = 1;
    submit_info.pCommandBuffers = &buf;
    submit_info.signalSemaphoreCount = 1;
    submit_info.pSignalSemaphores = &m->rndr->vk.inst.device.swapchain.renders_finished[cur_frame->cur_im_ind];
    s32 vk_res = vkQueueSubmit(dev->qfams[VKR_QUEUE_FAM_TYPE_GFX].qs[VKR_RENDER_QUEUE], 1, &submit_info, cur_frame->in_flight);
    asrt(vk_res == VK_SUCCESS);

    ///////////////////
    // Present Image //
    ///////////////////
    // Once the rendering signal has fired, present the image (show it on screen)
    VkPresentInfoKHR present_info{};
    present_info.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    present_info.waitSemaphoreCount = 1;
    present_info.pWaitSemaphores = &m->rndr->vk.inst.device.swapchain.renders_finished[cur_frame->cur_im_ind];
    present_info.swapchainCount = 1;
    present_info.pSwapchains = &dev->swapchain.swapchain;
    present_info.pImageIndices = &cur_frame->cur_im_ind;
    present_info.pResults = nullptr; // Optional - check for individual swaps
    vk_res = vkQueuePresentKHR(dev->qfams[VKR_QUEUE_FAM_TYPE_PRESENT].qs[VKR_RENDER_QUEUE], &present_info);

    // This purely helps with smoothness - it works fine without recreating the swapchain here and instead doing it on
    // the next frame, but it seems to resize more smoothly doing it here
    if (vk_res == VK_ERROR_OUT_OF_DATE_KHR || vk_res == VK_SUBOPTIMAL_KHR) {
        // Using live clock to match the other deadline calls. The early returns happen before lap_stopwatch so must
        // use live elapsed.
        m->rndr->swapchain_resize_deadline = stopwatch_elapsed_ns(&m->rndr->sw) + WINDOW_RESIZE_DEBOUNCE_NS;
        if (vk_res == VK_SUBOPTIMAL_KHR) {
            ++m->rndr->finished_frames;
        }
    }
    else {
        asrt(vk_res == VK_SUCCESS);
        ++m->rndr->finished_frames;
    }
    return true;
}

idx_t push_geometry_stream_group(renderer *rndr, const geometry_stream_group_desc &desc)
{
    asrt(desc.max_ind_count > 0);
    asrt(desc.layouts.size > 0);
    asrt(desc.layouts[0].streams.size > 0);
    asrt(desc.layouts[0].streams[0].attribs.size > 0);
    asrt(rndr->geom_groups.size <= rndr->geom_groups.capacity);
    u32 geom_id = (u32)rndr->geom_groups.size++;
    auto cur_group = &rndr->geom_groups[geom_id];

    // Create all vert layout groups
    cur_group->layouts.size = desc.layouts.size;
    sizet buffer_offset{0};
    bool failed{false};
    for (int i = 0; i < desc.layouts.size && !failed; ++i) {
        failed = !fill_geometry_layout_entry(&cur_group->layouts[i], buffer_offset, desc.layouts[i], &rndr->vk);
        buffer_offset += cur_group->layouts[i].vert_streams.size;
    }

    // Create the indice buffer and virtual block for the indice buffer
    if (!failed) {
        // Set debug name - ind buffer stores entry for whole geometry layout
        strncpy(cur_group->indice_stream.name, desc.name, SMALL_STR_LEN - 1);

        vkr_buffer_cfg alloc_cfg{};
        alloc_cfg.alloc_flags = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        alloc_cfg.sharing_mode = VK_SHARING_MODE_EXCLUSIVE;
        alloc_cfg.vma_alloc = &rndr->vk.inst.device.vma_alloc;
        alloc_cfg.usage = VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        alloc_cfg.buffer_size = desc.max_ind_count * sizeof(ind_t);
        alloc_cfg.user_data = cur_group->indice_stream.name;
        int result = vkr_init_buffer(&cur_group->indice_stream.buffer, alloc_cfg);
        failed = result != err_code::VKR_NO_ERROR;
        if (!failed) {
            // Create the virtual block for the indice buffer
            VmaVirtualBlockCreateInfo ci{};
            ci.size = alloc_cfg.buffer_size;
            ci.pAllocationCallbacks = &rndr->vk.arenas.alloc_cbs;
            result = vmaCreateVirtualBlock(&ci, &cur_group->indices_block);
            failed = result != VK_SUCCESS;
            if (failed) {
                wlog("Failed to create virtual block - error code: %d", result);
            }
        }
    }

    if (failed) {
        terminate_geometry_stream_group(cur_group, &rndr->vk);
        --rndr->geom_groups.size;
        return INVALID_IDX;
    }
    cur_group->id = make_rid(cur_group->indice_stream.name);
    hmap_insert(&rndr->geom_group_id_map, cur_group->id, geom_id);
    return geom_id;
}

idx_t find_geometry_stream_group(renderer *rndr, rid group_id)
{
    auto id_fiter = hmap_find(&rndr->geom_group_id_map, group_id);
    return id_fiter ? id_fiter->val : INVALID_IDX;
}

geometry_vert_layout_desc *push_geometry_layout(geometry_stream_group_desc *desc, u32 layout_max_vert_count)
{
    u32 ind = (u32)desc->layouts.size++;
    desc->layouts[ind].max_vert_count = layout_max_vert_count;
    return &desc->layouts[ind];
}

vert_stream_desc *push_geometry_stream(geometry_vert_layout_desc *vert_layout, const char *dbg_name)
{
    u32 ind = (u32)vert_layout->streams.size++;
    vert_layout->streams[ind].dbg_name = dbg_name;
    return &vert_layout->streams[ind];
}

void push_geometry_attribute(vert_stream_desc *stream, const vert_attrib_desc &att_desc)
{
    u32 ind = (u32)stream->attribs.size++;
    stream->attribs[ind] = att_desc;
}

void terminate_pending_uploads(renderer *rndr)
{
    for (u32 ti = 0; ti < RUPLOAD_OP_TYPE_COUNT; ++ti) {
        auto cur_list = &rndr->pending_uploads[ti];
        for (sizet i = 0; i < cur_list->size; ++i) {
            auto cur_op = &(*cur_list)[i];
            asrt(cur_op->type == ti);
            switch (cur_op->type) {
            case (RUPLOAD_OP_TEXTURE):
                vkr_terminate_buffer(&cur_op->texture.staging_buf, &rndr->vk);
                cur_op->texture = {};
                break;
            case (RUPLOAD_OP_GEOMETRY):
                cur_op->geom = {};
                break;
            default:
                elog("Failure - invalid type %d", (s32)cur_op->type);
            }
        }
        // Don't need to call any dtors
        cur_list->size = 0;
    }
}

void record_pending_uploads(renderer *rndr, VkCommandBuffer cmd_buf, idx_t fif)
{
    // Recorded in enum order - each list holds only its own type so this loop order is the type recording order
    u32 buff_copy_count = 0;
    for (u32 ti = 0; ti < RUPLOAD_OP_TYPE_COUNT; ++ti) {
        auto cur_list = &rndr->pending_uploads[ti];
        for (sizet i = 0; i < cur_list->size; ++i) {
            auto cur_op = &(*cur_list)[i];
            asrt(cur_op->type == ti);
            switch (cur_op->type) {
            case (RUPLOAD_OP_TEXTURE):
                record_pending_texture_upload(rndr, cmd_buf, fif, cur_op->texture);
                break;
            case (RUPLOAD_OP_GEOMETRY):
                record_pending_geom_upload(rndr, cmd_buf, fif, cur_op->geom);
                ++buff_copy_count;
                break;
            default:
                elog("Failure - invalid type %d", (s32)cur_op->type);
            }
        }
        // Don't need to call any dtors
        cur_list->size = 0;
    }

    // Create memory barrier for reading all of the stuff we just uploaded
    if (buff_copy_count > 0) {
        VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        mb.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT | VK_ACCESS_SHADER_READ_BIT;
        auto src_stage = VK_PIPELINE_STAGE_TRANSFER_BIT; // This is for vkCmdCopyBuffer
        auto dst_stage = VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT; // vertex/index buffers (geometry) | vertex ssbos | fragment ssbos |
                                                               // compute ssbos
        vkCmdPipelineBarrier(cmd_buf, src_stage, dst_stage, 0, 1, &mb, 0, nullptr, 0, nullptr);
    }
}

rtechnique_handle upsert_rtechnique(renderer *rndr, const rtechnique_desc &tdesc)
{
    bool new_slot = !is_valid(tdesc.hndl);
    if (tdesc.pass_count == 0) {
        return {};
    }
    asrt(tdesc.pass_count <= MAX_BP_PASS_COUNT);

    auto hndl = !new_slot ? tdesc.hndl : reserve_slot(&rndr->pitems.techniques);
    if (!is_valid(hndl)) {
        wlog("No more slots left for %s", tdesc.name);
        return {};
    }

    rproxy_upsert_rtechnique_event ev{};
    ev.hndl = hndl;
    ev.rbp = tdesc.rbp;
    strncpy(ev.name, tdesc.name, SMALL_STR_LEN - 1);
    ev.passes.size = tdesc.pass_count;
    for (sizet i = 0; i < tdesc.pass_count; ++i) {
        ev.passes[i] = tdesc.passes[i];
    }
    asrt(spsc_push(&rndr->proxy_events.rtech_upsert_q, ev));
    asrt(spsc_push(&rndr->proxy_events.frame_ops, (u8)RPROXY_EVENTQ_UPSERT_RTECH));
    return hndl;
}

rtexture_handle upsert_rtexture(renderer *rndr, const rtexture_desc &tdesc)
{
    asrt(rndr);
    asrt(tdesc.data);
    asrt(tdesc.meta.dims > uvec2{});
    asrt(tdesc.data_size > 0);
    asrt(tdesc.name);
    bool new_slot = !is_valid(tdesc.hndl);

    // Create rtexture event
    u64 key = hash_type(&tdesc.meta, sizeof(rtexture_meta));
    auto pool_fiter = hmap_find(&rndr->pitems.textures.pmap, key);
    if (!pool_fiter) return {};
    if (!new_slot && tdesc.hndl.pool_idx != pool_fiter->val) {
        wlog("Cannot upsert texture %s as texture meta has moved from pool %u to %u", tdesc.name, tdesc.hndl.pool_idx, pool_fiter->val);
        return {};
    }

    vkr_texture_pool *pool = &rndr->pitems.textures.pools[pool_fiter->val];
    auto hndl = !new_slot ? tdesc.hndl : rtexture_handle{.pool_idx = pool_fiter->val, .hndl = reserve_slot(&pool->tpool)};
    if (!is_valid(hndl)) {
        wlog("No more slots left for %s", tdesc.name);
        return {};
    }

    rproxy_upsert_rtexture_event ev{};
    ev.hndl = hndl;
    strncpy(ev.name, tdesc.name, SMALL_STR_LEN - 1);
    src_image_data im_data = tdesc.data;

    if (!vkr_stage_texture_upload(pool, &im_data, 1, &ev.staging_buf)) {
        if (new_slot) asrt(free_slot(&pool->tpool, ev.hndl.hndl));
        return {};
    }
    asrt(spsc_push(&rndr->proxy_events.rtex_upsert_q, ev));
    asrt(spsc_push(&rndr->proxy_events.frame_ops, (u8)RPROXY_EVENTQ_UPSERT_RTEX));
    return ev.hndl;
}

rgeom_handle upsert_rgeometry(renderer *rndr, const rgeom_desc &ci)
{
    // Make sure we have valid data
    asrt(ci.vert_count > 0);
    asrt(ci.vert_data);
    asrt(ci.ind_count > 0);
    asrt(ci.ind_data);
    asrt(ci.subgeom_cnt > 0);
    asrt(ci.subgeoms);
    asrt(ci.name);
    asrt(ci.group < rndr->geom_groups.size);
    auto gp = &rndr->geom_groups[ci.group];
    asrt(ci.layout < gp->layouts.size);
    auto layout = &gp->layouts[ci.layout];
    bool new_slot = !is_valid(ci.hndl);
    auto hndl = !new_slot ? ci.hndl : reserve_slot(&rndr->pitems.geometry);
    if (!is_valid(hndl)) {
        wlog("No more geometry slots left for %s", ci.name);
        return {};
    }

    rproxy_upsert_rgeom_event ev{};
    ev.hndl = hndl;
    ev.group = ci.group;
    ev.layout = ci.layout;
    ev.vert_count = ci.vert_count;
    ev.ind_count = ci.ind_count;
    strncpy(ev.name, ci.name, SMALL_STR_LEN - 1);
    arr_copy(&ev.subgeom_vert_ind_counts, ci.subgeoms, ci.subgeom_cnt);

    // Create staging buffers
    arr_resize(&ev.staging_bufs, layout->vert_streams.size + 1);
    arr_resize(&ev.regions, layout->vert_streams.size + 1);

    // Regions have their size/src offset filled here, and the render side fills the destination offset when it Vma
    // allocates as it gets the offset from that

    // Copy data for the vert buffers
    for (u32 streami = 0; streami < layout->vert_streams.size; ++streami) {
        auto cur_region = &ev.regions[streami];
        auto cur_stage_buf = &ev.staging_bufs[streami];

        // We can fill in the size for the region
        cur_region->size = ci.vert_count * layout->vert_layout.bindings[streami].stride;

        // And staging uses the size and fills in the source offset for the region
        s8 result = vkr_stage_buffer_data(cur_stage_buf, ci.vert_data[streami], cur_region, 1, &rndr->vk);

        // Kill everything and return empty handle if fail
        if (result != err_code::VKR_NO_ERROR) {
            for (u32 i = 0; i < streami; ++i) {
                vkr_terminate_buffer(&ev.staging_bufs[i], &rndr->vk);
            }
            if (new_slot) asrt(free_slot(&rndr->pitems.geometry, ev.hndl));
            return {};
        }
    }

    // Copy the ind buf data and fill what we can for region
    auto ind_region = &ev.regions[layout->vert_streams.size];
    auto ind_stage_buf = &ev.staging_bufs[layout->vert_streams.size];
    ind_region->size = ci.ind_count * sizeof(ind_t);
    s8 result = vkr_stage_buffer_data(ind_stage_buf, ci.ind_data, ind_region, 1, &rndr->vk);
    if (result != err_code::VKR_NO_ERROR) {
        for (u32 i = 0; i < layout->vert_streams.size; ++i) {
            vkr_terminate_buffer(&ev.staging_bufs[i], &rndr->vk);
        }
        if (new_slot) asrt(free_slot(&rndr->pitems.geometry, ev.hndl));
        return {};
    }

    asrt(spsc_push(&rndr->proxy_events.rgeom_upsert_q, ev));
    asrt(spsc_push(&rndr->proxy_events.frame_ops, (u8)RPROXY_EVENTQ_UPSERT_RGEOM));
    return ev.hndl;
}

rshader_handle upsert_rshader(renderer *rndr, const rshader_desc &sdr_info)
{
    bool new_slot = !is_valid(sdr_info.hndl);
    if (sdr_info.stage_cnt == 0) return {};
    auto hndl = !new_slot ? sdr_info.hndl : reserve_slot(&rndr->pitems.shaders);
    if (!is_valid(hndl)) {
        wlog("No more slots left for %s", sdr_info.name);
        return {};
    }

    asrt(sdr_info.name);
    asrt(sdr_info.stages);

    // Shader modules are created here on the sim thread - vkCreate* calls don't need external sync on the device
    // and the host allocator is thread aware. The render thread only copies the module handles into the pool item.
    rproxy_upsert_rshader_event ev{};
    ev.hndl = hndl;
    strncpy(ev.name, sdr_info.name, SMALL_STR_LEN - 1);
    for (u8 i = 0; i < sdr_info.stage_cnt; ++i) {
        auto cur_desc = &sdr_info.stages[i];
        auto cur_st = &ev.stages[cur_desc->stype];

        s32 result = vkr_init_shader_module(&cur_st->sm, cur_desc->src, cur_desc->src_byte_size, &rndr->vk);
        if (result != err_code::VKR_NO_ERROR) {
            for (u8 t = 0; t < RSHADER_STAGE_TYPE_COUNT; ++t) {
                if (ev.stages[t].sm) {
                    vkr_terminate_shader_module(ev.stages[t].sm, &rndr->vk);
                }
            }
            if (new_slot) asrt(free_slot(&rndr->pitems.shaders, hndl));
            return {};
        }

        strncpy(cur_st->entry_point, cur_desc->entry_point, SMALL_STR_LEN - 1);

        // Might want to add stuff here in the future - for now, null
        cur_st->specialized_info = nullptr;
    }

    asrt(spsc_push(&rndr->proxy_events.rshdr_upsert_q, ev));
    asrt(spsc_push(&rndr->proxy_events.frame_ops, (u8)RPROXY_EVENTQ_UPSERT_RSHDR));
    return hndl;
}

rmaterial_handle upsert_rmaterial(renderer *rndr, const rmaterial_desc &md)
{
    auto hndl = is_valid(md.hndl) ? md.hndl : reserve_slot(&rndr->pitems.materials.items);
    if (!is_valid(hndl)) {
        wlog("No more material slots left for %s", md.name);
        return {};
    }

    rproxy_upsert_rmaterial_event ev{};
    strncpy(ev.name, md.name, SMALL_STR_LEN - 1);
    ev.hndl = hndl;
    ev.dstate = md.dstate;
    ev.override_mask = md.override_mask;
    arr_copy(&ev.techs, md.techniques, md.technique_count);
    arr_copy(&ev.textures, md.textures, md.texture_count);
    capture_ssbo_user_data(ev.ssbo_user_data, MAX_MATERIAL_SSBO_USER_DATA_SIZE, rndr->desc_info.material_ssbo, md.ssbo_sim_user);

    asrt(spsc_push(&rndr->proxy_events.rmat_upsert_q, ev));
    asrt(spsc_push(&rndr->proxy_events.frame_ops, (u8)RPROXY_EVENTQ_UPSERT_RMAT));
    return hndl;
}

rdrawable_handle create_rdrawable(renderer *rndr)
{
    auto hndl = reserve_slot(&rndr->pitems.drawables.items);
    if (!is_valid(hndl)) {
        wlog("No more slots left for retained drawables");
        return {};
    }
    return hndl;
}

rtransform_handle create_rtransform(renderer *rndr)
{
    auto hndl = reserve_slot(&rndr->pitems.transforms.items);
    if (!is_valid(hndl)) {
        wlog("No more slots left for transforms");
        return {};
    }
    return hndl;
}

rformat get_swapchain_format(renderer *rnd)
{
    return get_rformat(rnd->vk.inst.device.swapchain.format);
}

rtexture_target_handle upsert_rtexture_target(renderer *rndr, const rtexture_target_desc &ci)
{
    bool new_slot = !is_valid(ci.hndl);
    auto hndl = !new_slot ? ci.hndl : reserve_slot(&rndr->pitems.rtargets.textures);
    if (!is_valid(hndl)) {
        wlog("No more slots left for %s", ci.name);
        return {};
    }

    rproxy_upsert_rtexture_target_event ev{};
    ev.hndl = hndl;
    strncpy(ev.name, ci.name, SMALL_STR_LEN - 1);
    if (!test_flags(ci.flags, RTARGET_TEXTURE_FLAG_RESIZE_WITH_WINDOW)) {
        asrt(ci.dims != svec2{});
    }
    ev.dims = ci.dims;
    ev.flags = ci.flags;
    ev.format = ci.format;
    ev.type = ci.type;

    asrt(spsc_push(&rndr->proxy_events.rtex_target_upsert_q, ev));
    asrt(spsc_push(&rndr->proxy_events.frame_ops, (u8)RPROXY_EVENTQ_UPSERT_RTEX_TARGET));
    // Hash the truncated name so the key matches the id the render thread sets on the item
    hmap_insert(&rndr->pitems.rtargets.texture_id_map, make_rid(ev.name), hndl);
    return hndl;
}

rtexture_target_handle find_rtexture_target(renderer *rndr, rid id)
{
    auto fiter = hmap_find(&rndr->pitems.rtargets.texture_id_map, id);
    return fiter ? fiter->val : rtexture_target_handle{};
}

rtexture_target *get_rtexture_target(renderer *rndr, rtexture_target_handle hndl)
{
    return get_slot_item(&rndr->pitems.rtargets.textures, hndl);
}

rbuffer_target_handle upsert_rbuffer_target(renderer *rndr, const rbuffer_target_desc &ci)
{
    bool new_slot = !is_valid(ci.hndl);
    auto hndl = !new_slot ? ci.hndl : reserve_slot(&rndr->pitems.rtargets.buffers);
    if (!is_valid(hndl)) {
        wlog("No more slots left for %s", ci.name);
        return {};
    }

    rproxy_upsert_rbuffer_target_event ev{};
    ev.hndl = hndl;
    strncpy(ev.name, ci.name, SMALL_STR_LEN - 1);
    ev.cfg = ci.cfg;
    asrt(spsc_push(&rndr->proxy_events.rbuf_target_upsert_q, ev));
    asrt(spsc_push(&rndr->proxy_events.frame_ops, (u8)RPROXY_EVENTQ_UPSERT_RBUF_TARGET));
    // Hash the truncated name so the key matches the id the render thread sets on the item
    hmap_insert(&rndr->pitems.rtargets.buffer_id_map, make_rid(ev.name), hndl);
    return hndl;
}

template<typename T>
bool destroy_rtype(renderer *rndr, slot_pool<T> *pool, const slot_handle<T> &hndl, const rproxy_destroy_event &de)
{
    auto result = free_slot(pool, hndl);
    if (!result) return result;
    asrt(spsc_push(&rndr->proxy_events.rdestroy_q, de));
    asrt(spsc_push(&rndr->proxy_events.frame_ops, (u8)RPROXY_EVENTQ_DESTROY));
    return true;
}

bool destroy_rtechnique(renderer *rndr, const rtechnique_handle &hndl)
{
    rproxy_destroy_event de{};
    de.type = RPROXY_DESTROY_EVENT_TECHNIQUE;
    de.tech = hndl;
    return destroy_rtype(rndr, &rndr->pitems.techniques, hndl, de);
}

// For textures don't call the helper because we have a different pool/handle we are freeing from than the handle we
// pass with the event. Textures are special - they have different pools depending on the properties of textures.
bool destroy_rtexture(renderer *rndr, const rtexture_handle &hndl)
{
    // Get which pool this texture is for and free the slot using the hndl.hndl (not just hndl)
    auto pool = &rndr->pitems.textures.pools[hndl.pool_idx];
    auto result = free_slot(&pool->tpool, hndl.hndl);
    if (!result) return result;

    // Now create the destroy event giving the hndl which includes info about which pool the texture is from
    rproxy_destroy_event de{};
    de.type = RPROXY_DESTROY_EVENT_TEXTURE;
    de.tex = hndl;

    // Push the destroy event and the frame event
    asrt(spsc_push(&rndr->proxy_events.rdestroy_q, de));
    asrt(spsc_push(&rndr->proxy_events.frame_ops, (u8)RPROXY_EVENTQ_DESTROY));
    return true;
}

bool destroy_rgeom(renderer *rndr, const rgeom_handle &hndl)
{
    rproxy_destroy_event de{};
    de.type = RPROXY_DESTROY_EVENT_GEOM;
    de.geom = hndl;
    return destroy_rtype(rndr, &rndr->pitems.geometry, hndl, de);
}

bool destroy_rshader(renderer *rndr, const rshader_handle &hndl)
{
    rproxy_destroy_event de{};
    de.type = RPROXY_DESTROY_EVENT_SHADER;
    de.shdr = hndl;
    return destroy_rtype(rndr, &rndr->pitems.shaders, hndl, de);
}

// The item is placed on the render thread so we can't read its id here - find the id map entry by handle instead. A
// stale handle won't match anything, so this is safe to call before knowing whether the destroy succeeds.
template<typename T>
intern void remove_target_id_map_entry(hmap<rid, slot_handle<T>> *id_map, const slot_handle<T> &hndl)
{
    auto iter = hmap_begin(id_map);
    while (iter) {
        if (iter->val == hndl) {
            hmap_erase(id_map, iter);
            return;
        }
        iter = hmap_next(id_map, iter);
    }
}

bool destroy_rtexture_target(renderer *rndr, const rtexture_target_handle &hndl)
{
    remove_target_id_map_entry(&rndr->pitems.rtargets.texture_id_map, hndl);
    rproxy_destroy_event de{};
    de.type = RPROXY_DESTROY_EVENT_TEXTURE_TARGET;
    de.ttar = hndl;
    return destroy_rtype(rndr, &rndr->pitems.rtargets.textures, hndl, de);
}

bool destroy_rbuffer_target(renderer *rndr, const rbuffer_target_handle &hndl)
{
    remove_target_id_map_entry(&rndr->pitems.rtargets.buffer_id_map, hndl);
    rproxy_destroy_event de{};
    de.type = RPROXY_DESTROY_EVENT_BUFFER_TARGET;
    de.btar = hndl;
    return destroy_rtype(rndr, &rndr->pitems.rtargets.buffers, hndl, de);
}

bool destroy_rmaterial(renderer *rndr, const rmaterial_handle &hndl)
{
    rproxy_destroy_event de{};
    de.type = RPROXY_DESTROY_EVENT_MATERAL;
    de.mat = hndl;
    return destroy_rtype(rndr, &rndr->pitems.materials.items, hndl, de);
}

bool destroy_rdrawable(renderer *rndr, const rdrawable_handle &hndl)
{
    return free_slot(&rndr->pitems.drawables.items, hndl);
}

bool destroy_rtransform(renderer *rndr, const rtransform_handle &hndl)
{
    return free_slot(&rndr->pitems.transforms.items, hndl);
}

rbuffer_target *get_rbuffer_target(renderer *rndr, rbuffer_target_handle hndl)
{
    return get_slot_item(&rndr->pitems.rtargets.buffers, hndl);
}

rbuffer_target_handle find_rbuffer_target(renderer *rndr, rid id)
{
    auto fiter = hmap_find(&rndr->pitems.rtargets.buffer_id_map, id);
    return fiter ? fiter->val : rbuffer_target_handle{};
}

#ifdef USE_IMGUI
void set_imgui_scale(f32 content_scale)
{
    // Reset to defaults first - ScaleAllSizes multiplies whatever is there so it would compound across calls
    ImGuiStyle &style = ImGui::GetStyle();
    style = ImGuiStyle();
    ImGui::StyleColorsDark(&style);
    style.ScaleAllSizes(content_scale);
    ImGui::GetIO().FontGlobalScale = content_scale;
}

void init_imgui(renderer *rndr, const rbp_pass &pass, void *window, f32 content_scale)
{
    auto dev = &rndr->vk.inst.device;
    init_mutex(&IMGUI_MEM_MUTEX);
    // 263 KB seems to be about the min required - we'll give it a MB
    init_free_list_arena(&rndr->imgui.fl, MB_SIZE, rndr->pf_arena, "imgui");

    // Use the main forward pass for imgui.. this might only change if we use deferred shading.. but i think the imgui
    // created pipeling only requires a color attachment
    rndr->imgui.rpass = (VkRenderPass)pass.vk_handle;

    ImGui::SetAllocatorFunctions(imgui_mem_alloc, imgui_mem_free, &rndr->imgui.fl);
    rndr->imgui.ctxt = ImGui::CreateContext();
    set_imgui_scale(content_scale);

    vkr_desc_cfg cfg{};
    cfg.max_sets = 1;
    cfg.max_desc_per_type[VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER] = IMGUI_IMPL_VULKAN_MINIMUM_IMAGE_SAMPLER_POOL_SIZE;
    cfg.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    if (vkr_init_desc_pool(&rndr->imgui.pool, cfg, &rndr->vk) != err_code::VKR_NO_ERROR) {
        wlog("Could not create imgui descriptor pool");
    }

    ImGui_ImplSDL3_InitForVulkan((SDL_Window *)window);

    ImGui_ImplVulkan_InitInfo init_info = {};
    init_info.ApiVersion = VKR_API_VERSION;
    init_info.Instance = rndr->vk.inst.hndl;
    init_info.PhysicalDevice = rndr->vk.inst.pdev_info.hndl;
    init_info.Device = rndr->vk.inst.device.hndl;
    init_info.QueueFamily = rndr->vk.inst.device.qfams[VKR_QUEUE_FAM_TYPE_GFX].fam_ind;
    init_info.Queue = rndr->vk.inst.device.qfams[VKR_QUEUE_FAM_TYPE_GFX].qs[VKR_RENDER_QUEUE];
    init_info.PipelineCache = VK_NULL_HANDLE;
    init_info.DescriptorPool = rndr->imgui.pool;
    init_info.Allocator = &rndr->vk.arenas.alloc_cbs;
    init_info.MinImageCount = VKR_MAX_FIF;
    init_info.ImageCount = rndr->vk.inst.device.swapchain.images.size;
    init_info.RenderPass = rndr->imgui.rpass;
    init_info.Subpass = 0;
    init_info.CheckVkResultFn = check_vk_result;
    // init_info.MSAASamples
    ImGui_ImplVulkan_Init(&init_info);

    if (!ImGui_ImplVulkan_CreateFontsTexture()) {
        wlog("Could not create imgui vulkan font texture");
    }

    auto sdl_event_func = [](void *sdl_event, void *) -> bool {
        auto *ev = (SDL_Event *)sdl_event;

        auto io = ImGui::GetIO();
        ImGui_ImplSDL3_ProcessEvent(ev);

        if (ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev->type == SDL_EVENT_MOUSE_BUTTON_UP || ev->type == SDL_EVENT_MOUSE_WHEEL) {
            return io.WantCaptureMouse;
        }
        // NOTE: We might uncomment this in the future but for now we don't need to capture keyboard..
        if (ev->type == SDL_EVENT_KEY_DOWN || ev->type == SDL_EVENT_KEY_UP) {
            return io.WantCaptureKeyboard;
        }
        return false;
    };

    set_platform_sdl_event_hook(window, {.cb = sdl_event_func});
}

void terminate_imgui(renderer *rndr)
{
    if (rndr->imgui.fl.start) {
        ilog("Shutting down imgui");
        ImGui_ImplVulkan_Shutdown();
        vkr_terminate_desc_pool(rndr->imgui.pool, &rndr->vk);
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext(rndr->imgui.ctxt);
        terminate_arena(&rndr->imgui.fl);
        terminate_mutex(&IMGUI_MEM_MUTEX);
    }
    else {
        ilog("Skipping imgui shutdown as already shut down");
    }
}
#endif

bool init_renderer(renderer *rndr, const renderer_cfg &p)
{
    asrt(p.platform->alloc_type != mem_alloc_type::POOL); // Cannot use pool arena here
    asrt(p.total_vk_thread_cnt >= ((u8)p.thread_idx + p.ex_rndr_threads + 1));

    rndr->mmax = p.mcounts;
    rndr->pf_arena = p.platform;
    rndr->thread_idx = p.thread_idx;
    rndr->sw = *p.pf_sw;

    // We temporarily set our renderer thread idx, then restore it at end of function
    u8 cached_thread_idx = vkr_get_vk_thread_idx();
    vkr_set_vk_thread_idx(rndr->thread_idx);

    // Carve out renderer arena amounts before render thread starts from the platform arena
    init_mem_arena_group(&rndr->arenas, p.arena_sizes, rndr->pf_arena, "rndr");
    init_linear_arena(&rndr->manifest_flinear,
                      calculate_manifest_approximate_needed_capacity(rndr->mmax, sizeof(mdraw_ssbo_data)),
                      rndr->pf_arena,
                      "rmanifest");
    rndr->window_pixel_size = get_window_pixel_size(p.win_hndl);

    // Vulkan
    vkr_cfg vkii{.app_name = "rdev",
                 .vi{1, 0, 0},
                 .upstream = rndr->pf_arena,
                 .thread_count = p.total_vk_thread_cnt,
                 .g_arena_cfg = p.vk_thread_arena_sizes,
                 .log_verbosity = LOG_DEBUG,
                 .inst_create_flags = INST_CREATE_FLAGS,
                 .li_flags = VKR_LOG_INFO_NONE,
                 .extra_instance_extension_names = ADDITIONAL_INST_EXTENSIONS,
                 .extra_instance_extension_count = ARR_SIZE(ADDITIONAL_INST_EXTENSIONS),
                 .device_extension_names = DEVICE_EXTENSIONS,
                 .device_extension_count = ARR_SIZE(DEVICE_EXTENSIONS),
                 .validation_layer_names = VALIDATION_LAYERS,
                 .validation_layer_count = VALIDATION_LAYER_COUNT,
                 .vsync = p.vsync};
    s32 result = vkr_init(&vkii, &rndr->vk, rndr->window_pixel_size, p.win_hndl);
    if (result != err_code::VKR_NO_ERROR) {
        // vkr_init tears down its own partial state on failure
        elog("Failed to initialize vulkan (code %d)", result);
        goto fail_arenas;
    }

    // Blueprints
    init_blueprints(rndr);

    // Pipeline cache (no pipelines yet)
    init_gpu_resource_cache(rndr, &rndr->pline_cache, 32);

    // Framebuffer cache (no framebuffers yet)
    init_gpu_resource_cache(rndr, &rndr->fb_cache, 16);

    // Geometry stream groups
    init_geometry_stream_groups(rndr);

    // Render resources
    init_rproxy_items(&rndr->pitems, p, rndr->pf_arena, &rndr->arenas, &rndr->vk);

    // Create transient command pool
    result = vkr_init_cmd_pool(&rndr->transient_pool,
                               rndr->vk.inst.device.qfams[VKR_QUEUE_FAM_TYPE_GFX].fam_ind,
                               VK_COMMAND_POOL_CREATE_TRANSIENT_BIT | VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
                               &rndr->vk);

    if (result != err_code::VKR_NO_ERROR) {
        elog("Failed to initialize transient command pool (code %d)", result);
        goto fail_vk;
    }

    // Setup frames in flight
    if (!init_frame_contexts(rndr, p.ex_rndr_threads + 1)) {
        elog("Failed to initialize frame contexts");
        goto fail_frame_ctxts;
    }

    // Samplers - must come before descriptor set layouts
    if (!init_global_samplers(rndr)) {
        elog("Failed to initialize global samplers");
        goto fail_samplers;
    }

    // Descriptor set layouts
    if (!init_global_descriptor_info(rndr, p.desc, p.acounts)) {
        elog("Failed to initialize global descriptor info");
        goto fail_desc_info;
    }

    // Setup our indice and vert buffer sbuffer
    vkr_set_vk_thread_idx(cached_thread_idx);
    return true;

    // Failure unwind - reverse of the init order above, each label falling through to the ones below it. A step that
    // fails jumps to its own label as it may be partially built - its terminate is safe on that since the renderer
    // starts zeroed and destroying a null vulkan handle is a no-op. On return false nothing is left to terminate.
fail_desc_info:
    terminate_global_descriptor_info(rndr);
fail_samplers:
    terminate_global_samplers(rndr);
fail_frame_ctxts:
    terminate_frame_contexts(rndr);
    vkr_terminate_cmd_pool(rndr->transient_pool, &rndr->vk);
fail_vk:
    terminate_rproxy_items(&rndr->pitems, &rndr->vk);
    terminate_geometry_stream_groups(rndr);
    terminate_gpu_resource_cache(
        rndr, &rndr->fb_cache, [rndr](vkr_framebuffer *fb) { vkr_terminate_framebuffer(fb, &rndr->vk); }, "framebuffers");
    terminate_gpu_resource_cache(
        rndr, &rndr->pline_cache, [rndr](gpu_handle *pl) { vkr_terminate_pipeline(*((VkPipeline *)pl), &rndr->vk); }, "pipelines");
    terminate_blueprints(rndr);
    vkr_terminate(&rndr->vk);
fail_arenas:
    // Preserve this order just in case the passed in arena was a stack arena
    terminate_arena(&rndr->manifest_flinear);
    terminate_mem_arena_group(&rndr->arenas);
    vkr_set_vk_thread_idx(cached_thread_idx);
    return false;
}

// Every event type needs an overload here, even if it owns nothing - there is deliberately no catch all template so
// that adding a new event type without deciding what it owns fails to compile
intern void terminate_rproxy_event(renderer *, u8 *)
{}

intern void terminate_rproxy_event(renderer *, rproxy_upsert_rtexture_target_event *)
{}

intern void terminate_rproxy_event(renderer *, rproxy_upsert_rbuffer_target_event *)
{}

intern void terminate_rproxy_event(renderer *, rproxy_upsert_rtechnique_event *)
{}

intern void terminate_rproxy_event(renderer *, rproxy_upsert_rmaterial_event *)
{}

intern void terminate_rproxy_event(renderer *, rproxy_destroy_event *)
{}

intern void terminate_rproxy_event(renderer *rndr, rproxy_upsert_rshader_event *ev)
{
    for (u8 ssi = 0; ssi < RSHADER_STAGE_TYPE_COUNT; ++ssi) {
        vkr_terminate_shader_module(ev->stages[ssi].sm, &rndr->vk);
    }
}

intern void terminate_rproxy_event(renderer *rndr, rproxy_upsert_rtexture_event *ev)
{
    vkr_terminate_buffer(&ev->staging_buf, &rndr->vk);
}

intern void terminate_rproxy_event(renderer *rndr, rproxy_upsert_rgeom_event *ev)
{
    for (sizet i = 0; i < ev->staging_bufs.size; ++i) {
        vkr_terminate_buffer(&ev->staging_bufs[i], &rndr->vk);
    }
}

template<typename ProxyEvType, sizet N>
intern void terminate_rproxy_queue(renderer *rndr, spsc_queue<ProxyEvType, N> *queue)
{
    ProxyEvType ev{};
    while (spsc_pop(queue, &ev)) {
        terminate_rproxy_event(rndr, &ev);
    }
}

intern void terminate_rproxy_event_qs(renderer *rndr)
{
    terminate_rproxy_queue(rndr, &rndr->proxy_events.frame_ops);
    terminate_rproxy_queue(rndr, &rndr->proxy_events.rtex_target_upsert_q);
    terminate_rproxy_queue(rndr, &rndr->proxy_events.rbuf_target_upsert_q);
    terminate_rproxy_queue(rndr, &rndr->proxy_events.rshdr_upsert_q);
    terminate_rproxy_queue(rndr, &rndr->proxy_events.rtech_upsert_q);
    terminate_rproxy_queue(rndr, &rndr->proxy_events.rtex_upsert_q);
    terminate_rproxy_queue(rndr, &rndr->proxy_events.rgeom_upsert_q);
    terminate_rproxy_queue(rndr, &rndr->proxy_events.rmat_upsert_q);
    terminate_rproxy_queue(rndr, &rndr->proxy_events.rdestroy_q);
}

void terminate_renderer(renderer *rndr)
{
    ilog("Terminating");

    // We temporarily set our renderer thread idx, then restore at end
    u8 cached_thread_idx = vkr_get_vk_thread_idx();
    vkr_set_vk_thread_idx(rndr->thread_idx);

    // Reset our linear arenas as this is the only way to make their logging show that they are empty
    reset_arena(&rndr->manifest_flinear);
    reset_arena(&rndr->arenas.scratch_flinear);

    // Device needs to be idle before finishing with everything
    vkr_device_wait_idle(&rndr->vk.inst.device);

    // Basically just remove all staging buffers
    terminate_pending_uploads(rndr);

    // Any events that posted on last frame that haven't been processed yet
    terminate_rproxy_event_qs(rndr);

    // Anything still waiting on a fence is safe to free now that the device is idle - must come before the geometry
    // stream groups are terminated as virtual allocs have to be freed before their blocks are destroyed
    for (idx_t i = 0; i < VKR_MAX_FIF; ++i) {
        process_deferred_frees(rndr, i);
    }

// IMGUI
#ifdef USE_IMGUI
    terminate_imgui(rndr);
#endif

    // Global descriptor set layouts
    terminate_global_descriptor_info(rndr);

    // Global samplers - must come after descriptor set layouts
    terminate_global_samplers(rndr);

    // Frame context
    terminate_frame_contexts(rndr);

    // Transient pool
    vkr_terminate_cmd_pool(rndr->transient_pool, &rndr->vk);

    // All textures/geometries/techniques/materials/textures
    terminate_rproxy_items(&rndr->pitems, &rndr->vk);

    // Geometry vert/index buffers
    terminate_geometry_stream_groups(rndr);

    // Framebuffer cache and all created framebuffers
    terminate_gpu_resource_cache(
        rndr, &rndr->fb_cache, [rndr](vkr_framebuffer *fb) { vkr_terminate_framebuffer(fb, &rndr->vk); }, "framebuffers");

    // Pipeline cache and all created pipelines
    terminate_gpu_resource_cache(
        rndr, &rndr->pline_cache, [rndr](gpu_handle *pl) { vkr_terminate_pipeline(*((VkPipeline *)pl), &rndr->vk); }, "pipelines");

    // Blueprints
    terminate_blueprints(rndr);

    // Vulkan
    vkr_terminate(&rndr->vk);

    // Preserve this order just in case the passed in arena was a stack arena
    terminate_arena(&rndr->manifest_flinear);
    terminate_mem_arena_group(&rndr->arenas);

    // Restore the thread idx
    vkr_set_vk_thread_idx(cached_thread_idx);
}

} // namespace nslib
