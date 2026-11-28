#pragma once
#include "sim_snapshot.h"

namespace nslib
{
struct track_rdraw_dyn_state
{
    idx_t last_pline{INVALID_IDX};
    idx_t last_material{INVALID_IDX};
    rdraw_dyn_state dstate;
};

struct render_job_cb_params
{
    // Manifest pass
    const mpass *mp;
    // Manifest view
    const mview *mv;
    // Current framebuffer
    const vkr_framebuffer *fb;
    // Renderer source data
    const rgeometry_pool *geometry;
    const rmaterial_pool *materials;
    const rpipeline_cache *plines;
    // Geometry stream group for this pass
    const geom_stream_group *geom_gp;
    const global_descriptor_info *desc_info;
    // Frame in flight index
    idx_t fif;
    // Dynamic state tracked at the job level - each draw function should update this as it goes
    track_rdraw_dyn_state *dyn_state;
    // Draw functions for extended dynamic state (needed for rpi has to use extension)
    const vkr_eds1_fptrs *fns;

    // Job draw calls
    const array<mdraw_call> *dcs;
    const array<idx_t> *instanced_dcs;
    // This job's offset
    u32 job_instance_offset;
    u64 cmd_buf;
    const platform_snapshot *pf_ss;
};

} // namespace nslib
