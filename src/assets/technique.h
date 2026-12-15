#pragma once
#include "asset_cache.h" // IWYU pragma: export
#include "asset_macros.h"
#include "render_ext.h"
#include "../containers/array.h"
#include "raster_defs.h"
#include "../render_defs.h"

namespace nslib
{

struct technique_pass
{
    // Shader id
    rid shader;
    // Blueprint pass id and subpass index
    rid bp_pass;
    idx_t bp_subpass;
    // Which layout the technique uses within the stream group. The stream group is specified in the blueprint pass.
    idx_t gsg_layout;
    // Default state is provided for each material referencing this technique - we use these values unless the material
    // specifically overrides it
    raster_state dflt_st{.rmask = RASTER_FLAG_CULL_BACK | RASTER_FLAG_DEPTH_TEST | RASTER_FLAG_DEPTH_WRITE,
                         .sm = STENCIL_MODE_OFF,
                         .blend_constants{1.0f},
                         .depth_bias{}};
    // This is a mask of all raster properties that CAN be overridden
    raster_override_state_flags can_override{RASTER_OVERRIDE_STATE_ALL};
    depth_mode dm{DEPTH_MODE_NORMAL};
    blend_mode bm{BLEND_MODE_OPAQUE};
    polygon_mode poly_mode{POLYGON_MODE_FILL};
    geometry_topology topology{GEOMETRY_TOPOLOGY_TRIANGLE_LIST};
};

struct technique
{
    ASSET(TECHNIQUE, tech);
    // Blueprint id
    rid bpid;
    // Pass per render blueprint pass
    array<technique_pass> passes;
    rtechnique_handle rhndl;
};

DEFINE_ASSET_POOL_TYPE(technique, renderer_asset_ext<rtechnique_handle>);
void process_technique_updates(technique_pool *pool);

void init_asset(technique *tech);
void terminate_asset(technique *tech);
ASSET_DEFAULT_COPY(technique);

// Return pass index if found, otherwise invalid idx
idx_t find_shader_pass(const technique &tech, const rid &shader);

// Mark all techniques dirty that have a pass which references shader. Return the number of techniques marked dirty.
u32 mark_techniques_dirty(technique_pool *pool, const rid &shader);

} // namespace nslib
