#pragma once
#include "asset_cache.h" // IWYU pragma: export
#include "asset_macros.h"
#include "render_ext.h"
#include "../containers/array.h"
#include "raster_defs.h"
#include "../render_defs.h"

namespace nslib
{

struct gvert
{
    vec3 pos;
    vec3 norm;
    vec3 tan;
    vec2 uv;
    u32 col;
};

pup_func(gvert)
{
    pup_member(pos);
    pup_member(norm);
    pup_member(tan);
    pup_member(uv);
    pup_member(col);
}

struct gskinned_vert_info
{
    uvec4 bone_ids;
    vec4 bone_weights;
};

pup_func(gskinned_vert_info)
{
    pup_member(bone_ids);
    pup_member(bone_weights);
}

struct subgeom_range
{
    // Indice offset
    u32 offset;
    // Indice count
    u32 count;
    small_str mat_slot_name;
    idx_t mat_slot_ind;
};

pup_func(subgeom_range)
{
    pup_member(offset);
    pup_member(count);
    pup_member(mat_slot_name);
    pup_member(mat_slot_ind);
}

struct geometry
{
    ASSET(GEOMETRY, geom);
    array<u32> inds;
    array<gvert> verts;
    array<gskinned_vert_info> skinned_verts_info;
    array<subgeom_range> sm_info;
    geometry_topology topology;

    rgeom_handle rhndl;
};

pup_func(geometry)
{
    pup_member(inds);
    pup_member(verts);
    pup_member(skinned_verts_info);
    pup_member(sm_info);
    pup_enum_member(geometry_topology, u8, topology);
}

DEFINE_ASSET_POOL_TYPE(geometry, renderer_asset_ext<rgeom_handle>);
void process_geometry_updates(geometry_pool *gpool);

void init_asset(geometry *geom);
void terminate_asset(geometry *geom);
ASSET_DEFAULT_COPY(geometry);

void release_ram_data(geometry *geom);
void make_unit_rect(geometry *geom);
void make_unit_cube(geometry *geom);
void make_unit_sphere(geometry *geom, u32 precision);

idx_t find_subgeom_by_mat_slot(const geometry *geom, idx_t mat_slot);

} // namespace nslib
