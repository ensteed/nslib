#pragma once
#include "asset_cache.h" // IWYU pragma: export
#include "asset_macros.h"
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

DEFINE_ASSET_POOL_TYPE(technique);

technique_item_ref create_asset(technique_pool *pool, const technique &copy, const char *new_asset_name);
void init_asset(technique *tech);
void terminate_asset(technique *tech);

} // namespace nslib
