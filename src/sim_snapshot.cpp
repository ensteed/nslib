#include "sim_snapshot.h"

namespace nslib
{

void enqueue_draws(rmanifest *m)
{
    for (auto s = slot_pool_begin(&m->rndr->pitems.drawables); is_valid(s); s = slot_pool_next(&m->rndr->pitems.drawables, s)) {
        // Add a draw for each subgeom entry in the drawable
        for (u32 subg_i = 0; subg_i < s.item->items.size; ++subg_i) {
            auto cur_subg = &s.item->items[subg_i];
            auto mat = get_slot_item(&m->rndr->pitems.materials.items, cur_subg->mat);
            if (!mat) continue;
            // Loop over the techniques
            for (u32 tech_i = 0; tech_i < mat->techs.size; ++tech_i) {
                mdraw_params mdp{.transform_idx = s.item->tform.sid.si,
                                 .geom = cur_subg->geom,
                                 .subgeom = cur_subg->subgeom,
                                 .mat = cur_subg->mat,
                                 .tech = mat->techs[tech_i],
                                 .layers = s.item->layers};
                push_draw(m, mdp);
            }
        }
    }
}

void build_manifest(rmanifest *m, const sim_snapshot &ss, const platform_snapshot &pf_ss)
{
    m->pf_ss = &pf_ss;
    for (u32 view_i = 0; view_i < ss.viewport_ss_count; ++view_i) {
        auto cur_v = &ss.viewports[view_i];
        mview_params vparams{
            .vmeta = &cur_v->vdata,
            .proj = &cur_v->proj,
            .view_tf = cur_v->tf,
            .ssbo_user_data = cur_v->ssbo_user_data,
        };

        idx_t mview_i = push_view(m, vparams);
        for (u32 pass_i = 0; pass_i < cur_v->passes.size; ++pass_i) {
            auto cur_pass = &cur_v->passes[pass_i];
            mpass_params mp{
                .rbp = cur_v->rbp,
                .rbpp = cur_pass->rbpp,
                .norm_render_area = cur_pass->rndr_area,
                .assignments = cur_pass->targets.data,
                .assignment_count = cur_pass->targets.size,
                .ssbo_user_data = cur_pass->ssbo_user_data,
            };
            auto mpass_i = push_pass(m, mp);

            mrender_job_params jp{.pass = mpass_i,
                                  .view = mview_i,
                                  .max_draw_calls = get_slot_used_count(m->rndr->pitems.drawables),
                                  .cb = cur_pass->draw_func ? cur_pass->draw_func : draw_geometry,
                                  .cb_user = cur_pass->draw_func_userp};
            push_render_job(m, jp);
        }
    }
    enqueue_draws(m);
}

void apply_sim_snapshot(renderer *r, const sim_snapshot &ss)
{
    // Once we have destroys, they must be applied first!
    for (u32 i = 0; i < ss.tf_remove_count; ++i) {
        auto cur_h = ss.tf_removes[i].rhndl;
        clear_slot(&r->pitems.transforms.items, cur_h);
        bitset_clear_bit(cur_h.sid.si, r->pitems.transforms.dirty.data);
        for (u8 fif = 0; fif < MAX_FRAMES_IN_FLIGHT; ++fif) {
            bitset_clear_bit(cur_h.sid.si, r->pitems.transforms.settle[fif].data);
        }
    }
    for (u32 i = 0; i < ss.draw_remove_count; ++i) {
        auto cur_h = ss.draw_removes[i].rhndl;
        clear_slot(&r->pitems.drawables, cur_h);
    }

    for (u32 i = 0; i < ss.tf_update_count; ++i) {
        auto cur_tf = &ss.tf_updates[i];
        auto rt = get_slot_item(&r->pitems.transforms.items, cur_tf->hndl);

        // If this rt is new we need to set cur from prev step because SSBO prev gets set to rt.cur before rt.cur is
        // updated and SSBO cur gets set to it
        if (!rt) {
            rt = place_slot(&r->pitems.transforms.items, cur_tf->hndl);
            rt->cur = build_mat4_from_trs(cur_tf->prev_step);
        }

        // Skip updates we already applied - a transform is resent until its step is confirmed, so the same step
        // can arrive twice if the render thread took the previous snapshot after the sim peeked the fresh bit
        if (rt->update_step == cur_tf->step) continue;

        rt->prev_step = cur_tf->prev_step;
        rt->cur_step = cur_tf->cur_step;
        rt->update_step = cur_tf->step;

        // Copy ssbo extra data. If none then user_data_sz will be zero and ssbo_block will be nullptr
        auto user_data_sz = r->desc_info.transform_ssbo.user_data_sz;
        void *ssbo_block = get_ssbo_user_data_block(&r->pitems.transforms, cur_tf->hndl.sid.si, user_data_sz);
        memcpy(ssbo_block, cur_tf->ssbo_user_data, user_data_sz);

        // Set dirty bit
        bitset_set_bit(cur_tf->hndl.sid.si, r->pitems.transforms.dirty.data);

        // Clear all settle bits
        for (u8 fif = 0; fif < MAX_FRAMES_IN_FLIGHT; ++fif) {
            bitset_clear_bit(cur_tf->hndl.sid.si, r->pitems.transforms.settle[fif].data);
        }
    }

    for (u32 i = 0; i < ss.draw_update_count; ++i) {
        auto cur_draw = &ss.draw_updates[i];
        auto rt = get_slot_item(&r->pitems.drawables, cur_draw->hndl);
        if (!rt) {
            rt = place_slot(&r->pitems.drawables, cur_draw->hndl);
        }

        // Update drawable - pretty easy
        *rt = cur_draw->d;
    }
}

void apply_platform_snapshot(renderer *r, const platform_snapshot &ss)
{
    if (r->window_pixel_size != ss.window_pixel_size) {
        set_flags(r->flags, RENDERER_FLAG_WINDOW_RESIZED);
        r->window_pixel_size = ss.window_pixel_size;
    }
}

} // namespace nslib
