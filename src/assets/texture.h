#pragma once
#include "asset_cache.h" // IWYU pragma: export
#include "asset_macros.h"
#include "../math/vector2.h"
#include "../render_defs.h"

namespace nslib
{

enum struct texture_usage : u8
{
    ALBEDO,
    NORMAL,
    GRAYSCALE,
    HDR,
};

enum texture_bits : u32
{
    TEXTURE_CUBEMAP_BIT = ASSET_USER_BASE_BIT
};

struct texture
{
    ASSET(TEXTURE, nsimg);
    void *pixels;
    uvec2 dims;
    u32 mip_levels;
    texture_usage usage;
    rtexture_handle rhndl;
};

DEFINE_ASSET_POOL_TYPE(texture);

texture_item_ref create_asset(texture_pool *pool, const texture &copy, const char *new_asset_name);
void init_asset(texture *tex);
void release_ram_data(texture *tex);
void terminate_asset(texture *tex);
sizet get_texture_memsize(const texture *tex);
u32 get_texture_pixel_count(const texture *tex);
const char *load_texture(texture *tex, const char *path);

} // namespace nslib
