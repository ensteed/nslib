#include "render_thread.h"
#include "render_manifest.h"
#include "render_shader_data.h"
#include "platform.h"
#include "logging.h"

#if defined(USE_IMGUI)
    #include "third_party/imgui/imgui.h"
#endif

namespace nslib
{

#if defined(USE_IMGUI)
// Both must run on the thread that owns the imgui allocator (the platform thread) -
// IM_NEW/IM_DELETE route through rndr->imgui.fl, which is not thread-safe. The render
// thread may READ the returned ImDrawData (RenderDrawData) but must never free it.
// Requires: #include "third_party/imgui/imgui.h"

// Deep-copies src into a freshly allocated ImDrawData. Valid until you free_imgui_draw_data it,
// independent of imgui's next NewFrame(). src must be live (post-Render, pre-next-NewFrame).
ImDrawData *clone_imgui_draw_data(const ImDrawData *src)
{
    ImDrawData *dst = IM_NEW(ImDrawData);
    dst->Valid = src->Valid;
    dst->CmdListsCount = src->CmdListsCount;
    dst->TotalIdxCount = src->TotalIdxCount;
    dst->TotalVtxCount = src->TotalVtxCount;
    dst->DisplayPos = src->DisplayPos;
    dst->DisplaySize = src->DisplaySize;
    dst->FramebufferScale = src->FramebufferScale;
    dst->OwnerViewport = nullptr; // backend doesn't need it single-viewport

    // CloneOutput() deep-copies each list's CmdBuffer/IdxBuffer/VtxBuffer into a new heap
    // ImDrawList. Clip rects and texture refs ride along inside CmdBuffer.
    dst->CmdLists.reserve(src->CmdListsCount);
    for (int i = 0; i < src->CmdListsCount; ++i) {
        dst->CmdLists.push_back(src->CmdLists[i]->CloneOutput());
    }
    return dst;
}

// Frees the cloned lists and the ImDrawData itself. Safe on null.
void free_imgui_draw_data(ImDrawData *dd)
{
    if (!dd) {
        return;
    }
    for (int i = 0; i < dd->CmdLists.Size; ++i) {
        IM_DELETE(dd->CmdLists[i]);
    }
    // IM_DELETE(dd) runs ~ImDrawData(), whose ImVector destructor frees CmdLists' own
    // pointer array - so no need to clear it first.
    IM_DELETE(dd);
}
#endif

intern const u32 FRESH_BIT = make_flag<u32>(2);

intern const sim_snapshot *get_sim_read_slot(render_thread *rt)
{
    return &rt->sim_ss.payloads[rt->sim_ss.read_idx & ~FRESH_BIT];
}

intern const platform_snapshot *get_platform_read_slot(render_thread *rt)
{
    return &rt->pf_ss.payloads[rt->pf_ss.read_idx & ~FRESH_BIT];
}

intern void apply_sim_snapshot(render_thread *rt)
{
    const sim_snapshot *ss = get_sim_read_slot(rt);
    rt->cfg.apply_sim_ss(rt->cfg.rndr, *ss, rt->cfg.apply_sim_ss_user);
}

intern void apply_platform_snapshot(render_thread *rt)
{
    const platform_snapshot *ss = get_platform_read_slot(rt);
    rt->cfg.apply_pf_ss(rt->cfg.rndr, *ss, rt->cfg.apply_pf_ss_user);
}

// The one place a frame actually gets rendered. INLINE and PIPELINED both land here, so the
// only difference between the modes is which thread the call happens on.
intern bool render_one_frame(render_thread *rt)
{

    const sim_snapshot *ss = get_sim_read_slot(rt);
    const platform_snapshot *pf_ss = get_platform_read_slot(rt);

    // Reset renderer linear arena
    reset_arena(&rt->cfg.rndr->arenas.scratch_flinear);

    u8 fif = begin_render_frame(rt->cfg.rndr);

    // Invalid return idx means we skip the frame, but let's not busy spin here
    if (fif == INVALID_U8_IDX) {
        if (rt->cfg.mode != RENDER_THREAD_MODE_INLINE) sleep_ns(1000000); // 1 ms
        return true;
    }

    create_rmanifest_params cp{.rndr = rt->cfg.rndr,
                               .fif = fif,
                               .sim_step = ss->step,
                               .sim_fixed_dt_ns = rt->cfg.fixed_timestep_ns,
                               .sim_real_dt_ns = ss->real_step_ns,
                               .sim_step_anchor_ns = ss->step_anchor_ns,
                               .ssbo_user_data = ss->ssbo_user_data};
    rmanifest *m = create_manifest(cp);

    rt->cfg.build(m, *ss, *pf_ss, rt->cfg.build_user);
    return end_render_frame(m);
}

template<typename T, typename Lambda>
intern void apply_snapshot(T *ss, Lambda apply_func)
{
    u32 cur = ss->pub_idx.load(std::memory_order_relaxed);
    // Peek to see if the snapshot is fresh - if so get it and exchange in the read idx without the fresh bit set
    if (test_flags(cur, FRESH_BIT)) {
        ss->read_idx = ss->pub_idx.exchange(ss->read_idx & ~FRESH_BIT, std::memory_order_acq_rel);
        apply_func();
    }
}

intern void render_thread_proc(void *arg)
{
    ilog("Starting render thread");
    auto rt = (render_thread *)arg;
    vkr_set_vk_thread_idx(rt->cfg.rndr->thread_idx);
    while (!rt->shutdown.load(std::memory_order_relaxed)) {
        apply_snapshot(&rt->sim_ss, [rt]() { apply_sim_snapshot(rt); });
        apply_snapshot(&rt->pf_ss, [rt]() { apply_platform_snapshot(rt); });

        // We test for the fresh bit because on first render frame when starting up there will be nothing...
        if (test_flags(rt->sim_ss.read_idx, FRESH_BIT)) {
            bool keep_running = render_one_frame(rt);
            // We use the same shutdown flag so sim can read this flag also and shutdown if needed
            if (!keep_running) rt->shutdown.store(true, std::memory_order_relaxed);
        }
    }
}

sim_snapshot *get_sim_write_slot(render_thread *rt)
{
    return &rt->sim_ss.payloads[rt->sim_ss.write_idx];
}

// Must be called from the platform thread.
platform_snapshot *get_platform_write_slot(render_thread *rt)
{
    return &rt->pf_ss.payloads[rt->pf_ss.write_idx];
}

bool init_render_thread(render_thread *rt, mem_arena *upstream, const render_thread_cfg &cfg)
{
    intern char FRAME_PAYLOAD_BUFFER[24]{};
    asrt(cfg.rndr);
    asrt(cfg.build);
    asrt(cfg.apply_sim_ss);
    asrt(cfg.apply_pf_ss);
    asrt(upstream);
    asrt(cfg.sim_snapshot_arena_size > 0);
    rt->cfg = cfg;

    // Inline we simply don't create the thread
    for (int i = 0; i < RENDER_PAYLOAD_COUNT; ++i) {
        snprintf(FRAME_PAYLOAD_BUFFER, 24, "frame-%1u-sim-payload", i + 1);
        init_arena(&rt->sim_ss.payloads[i].arena, cfg.sim_snapshot_arena_size, mem_alloc_type::LINEAR, upstream, FRAME_PAYLOAD_BUFFER);
        snprintf(FRAME_PAYLOAD_BUFFER, 24, "frame-%1u-pf-payload", i + 1);
        init_arena(&rt->pf_ss.payloads[i].arena, cfg.platform_snapshot_arena_size, mem_alloc_type::LINEAR, upstream, FRAME_PAYLOAD_BUFFER);
    }

    if (cfg.mode == RENDER_THREAD_MODE_INLINE) {
        return true;
    }

    thread_desc tdesc{};
    tdesc.arenas = &cfg.rndr->arenas;
    tdesc.idx = rt->cfg.rndr->thread_idx;
    tdesc.name = "render";
    if (!start_thread(&rt->thrd, tdesc, render_thread_proc, rt)) {
        // Nothing is left for the caller to terminate on failure
        elog("Failed to start render thread");
        for (int i = 0; i < RENDER_PAYLOAD_COUNT; ++i) {
            terminate_arena(&rt->pf_ss.payloads[i].arena);
            terminate_arena(&rt->sim_ss.payloads[i].arena);
        }
        return false;
    }
    return true;
}

void terminate_render_thread(render_thread *rt)
{
    // Inline mode never created the thread, but the payload arenas are created in every mode
    if (rt->cfg.mode != RENDER_THREAD_MODE_INLINE) {
        rt->shutdown.store(true, std::memory_order_relaxed);
        join_thread(&rt->thrd);
    }
    // Each slot's clone is normally freed when that slot cycles back around to being the write slot, so at
    // shutdown the published and render owned slots are still holding one. We are on the platform thread here
    // (the imgui allocator's owner) and the renderer outlives this call, so it is safe to free them now.
    for (u32 i = 0; i < RENDER_PAYLOAD_COUNT; ++i) {
#if defined(USE_IMGUI)
        free_imgui_draw_data((ImDrawData *)rt->pf_ss.payloads[i].imgui_data);
        rt->pf_ss.payloads[i].imgui_data = nullptr;
#endif
        terminate_arena(&rt->pf_ss.payloads[i].arena);
        terminate_arena(&rt->sim_ss.payloads[i].arena);
    }
}

void update_confirmed_sim_step(render_thread *rt)
{
    u32 cur = rt->sim_ss.pub_idx.load(std::memory_order_acquire);
    // If fresh bit isn't set, we KNOW the published step was read by render thread
    if (!test_flags(cur, FRESH_BIT)) {
        rt->confirmed_step = rt->published_step;
    }
}

bool submit_platform_frame(render_thread *rt)
{
    auto rfp = get_platform_write_slot(rt);
#if defined(USE_IMGUI)
    ImGui::Render();
    rfp->imgui_data = clone_imgui_draw_data(ImGui::GetDrawData());
#endif
    // Handoff the snapshot to the render thread
    auto prev = rt->pf_ss.pub_idx.exchange(rt->pf_ss.write_idx | FRESH_BIT, std::memory_order_acq_rel);
    rt->pf_ss.write_idx = prev & ~FRESH_BIT;

    auto next_rfp = get_platform_write_slot(rt);
    reset_arena(&next_rfp->arena);

#if defined(USE_IMGUI)
    if (next_rfp->imgui_data) {
        free_imgui_draw_data((ImDrawData *)next_rfp->imgui_data);
        next_rfp->imgui_data = nullptr;
    }
#endif

    if (rt->cfg.mode == RENDER_THREAD_MODE_INLINE) {
        apply_snapshot(&rt->pf_ss, [rt]() { apply_platform_snapshot(rt); });
        if (!test_flags(rt->sim_ss.read_idx, FRESH_BIT)) return true;
        return render_one_frame(rt);
    }
    return !rt->shutdown.load(std::memory_order_relaxed);
}

void submit_sim_step(render_thread *rt)
{
    auto rfp = get_sim_write_slot(rt);

    // Handoff the snapshot to the render thread
    auto prev = rt->sim_ss.pub_idx.exchange(rt->sim_ss.write_idx | FRESH_BIT, std::memory_order_acq_rel);

    // If fresh bit isn't set, we KNOW the published step was read by render thread
    if (!test_flags(prev, FRESH_BIT)) {
        rt->confirmed_step = rt->published_step;
    }
    rt->published_step = rfp->step;
    rt->sim_ss.write_idx = prev & ~FRESH_BIT;

    auto next_rfp = get_sim_write_slot(rt);
    reset_arena(&next_rfp->arena);

    if (rt->cfg.mode == RENDER_THREAD_MODE_INLINE) {
        apply_snapshot(&rt->sim_ss, [rt]() { apply_sim_snapshot(rt); });
    }
}

} // namespace nslib
