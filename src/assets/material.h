#pragma once
#include "asset_cache.h" // IWYU pragma: export
#include "asset_macros.h"
#include "render_ext.h"
#include "../containers/array.h"
#include "raster_defs.h"
#include "../render_defs.h"

namespace nslib
{

enum mat_sampler_slot
{
    MAT_SAMPLER_SLOT_ALBEDO,
    MAT_SAMPLER_SLOT_NORMAL,
    MAT_SAMPLER_SLOT_COUNT
};

enum mat_sampler_type
{
    MAT_SAMPLER_TYPE_LINEAR_REPEAT,
    MAT_SAMPLER_TYPE_COUNT
};

enum material_bits
{
    MATERIAL_USE_COLOR_BIT = ASSET_USER_BASE_BIT,
};

enum mat_texture_source : u8
{
    MAT_TEXTURE_SOURCE_ASSET,
    MAT_TEXTURE_SOURCE_TARGET
};

struct texture_info
{
    rid id{};
    mat_sampler_type sampler{MAT_SAMPLER_TYPE_LINEAR_REPEAT};
    mat_texture_source src_type;
};

pup_func(texture_info)
{
    pup_member(id);
    pup_member(sampler);
    pup_enum_member(mat_texture_source, u8, src_type);
}

// Material references textures and pipelines, which both must be uploaded to GPUa
struct material
{
    ASSET(MATERIAL, mat);
    vec4 col;

    // Techniques contain which blueprint they are for
    array<rid> techniques;

    // Techniuqe overrides (if override_mask contains bit for thing to override)
    // NOTE: The bits set in rmask here that don't pertain to bits in override_mask do nothing if set. For example,
    // setting DEPTH_TEST will never do anything because it's not something a material can override
    raster_state overrides;

    // Which state to override, if can be overridden
    raster_override_state_flags override_mask;

    // Textures used by material
    texture_info textures[MAT_SAMPLER_SLOT_COUNT];

    // Handle given back by renderer
    rmaterial_handle rhndl;
};

pup_func(material)
{
    pup_member(col);
    pup_member(techniques);
    pup_member(overrides);
    pup_member(override_mask);
    pup_member(textures);
}

DEFINE_ASSET_POOL_TYPE(material, renderer_asset_ext<rmaterial_handle>);

void init_asset(material *mat);
void terminate_asset(material *mat);
ASSET_DEFAULT_COPY(material);

void process_material_updates(material_pool *pool);

} // namespace nslib
