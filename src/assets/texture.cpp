#include "../third_party/stb/stb_image.h"
#include "texture.h"

namespace nslib
{

texture_item_ref create_asset(texture_pool *pool, const texture &copy, const char *new_asset_name)
{
    return create_render_asset_helper(pool, copy, new_asset_name);
}

void init_asset(texture *tex)
{}

void release_ram_data(texture *tex)
{
    mem_free(tex->pixels, tex->fl);
}

void terminate_asset(texture *tex)
{
    release_ram_data(tex);
}

u32 get_texture_pixel_count(const texture *tex)
{
    return tex->dims.w * tex->dims.h * (test_flags(tex->flags, make_flag(TEXTURE_CUBEMAP_BIT)) ? 6 : 1);
}

u8 get_pixel_byte_size(texture_usage usage)
{
    switch (usage) {
    case (texture_usage::ALBEDO):
        return 4;
    case (texture_usage::NORMAL):
        return 2;
    case (texture_usage::GRAYSCALE):
        return 1;
    case (texture_usage::HDR):
        return 8;
    default:
        asrt_break("Unhandled texture usage type");
        return 0;
    }
}

sizet get_texture_memsize(const texture *tex)
{
    return get_texture_pixel_count(tex) * get_pixel_byte_size(tex->usage);
}

const char *load_texture(texture *tex, const char *path)
{
    s32 channels{};
    auto stb_pixels = stbi_load(path, (s32 *)&tex->dims.w, (s32 *)&tex->dims.h, (s32 *)&channels, STBI_rgb_alpha);
    if (!stb_pixels) {
        return stbi_failure_reason();
    }

    if (channels != STBI_rgb_alpha) {
        ilog("Converted %s from %d to %d channels", path, channels, STBI_rgb_alpha);
        channels = STBI_rgb_alpha;
    }
    tex->usage = texture_usage::ALBEDO;
    auto sz = get_texture_memsize(tex);
    ilog("Allocating %lu bytes for texture (%lu bytes left in arena)", sz, tex->fl->total_size - tex->fl->used);
    tex->pixels = mem_alloc(sz, tex->fl);
    tex->mip_levels = 1;
    memcpy(tex->pixels, stb_pixels, sz);
    stbi_image_free(stb_pixels);
    return nullptr;
}

} // namespace nslib
