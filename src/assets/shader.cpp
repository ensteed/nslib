#include "../platform.h"
#include "shader.h"

namespace nslib
{

shader_item_ref create_asset(shader_pool *pool, const shader &copy, const char *new_asset_name)
{
    return create_render_asset_helper(pool, copy, new_asset_name);
}

void init_asset(shader *shdr)
{
    arr_init(&shdr->stages, shdr->fl, 8);
}

void release_ram_data(shader *shdr)
{
    for (u32 i = 0; i < shdr->stages.size; ++i) {
        arr_terminate(&shdr->stages[i].src);
    }
}

void terminate_asset(shader *shdr)
{
    release_ram_data(shdr);
    arr_terminate(&shdr->stages);
}

const char *load_shader(shader *shdr, const char *path)
{
    arr_resize(&shdr->stages, 2);
    shdr->stages[0].stype = SHADER_STAGE_TYPE_VERTEX;
    shdr->stages[1].stype = SHADER_STAGE_TYPE_FRAGMENT;
    for (u32 i = 0; i < shdr->stages.size; ++i) {
        auto cur_stage = &shdr->stages[i];
        strncpy(cur_stage->entry_point, "main", SMALL_STR_LEN - 1);
        string str(shdr->frame_lin, path);
        str_append(&str, cur_stage->stype == SHADER_STAGE_TYPE_VERTEX ? ".vert.spv" : ".frag.spv");
        arr_init(&cur_stage->src, shdr->fl);
        platform_file_err_desc err{};
        read_file(str_cstr(str), &cur_stage->src, 0, &err);
        if (err.code != err_code::file::FILE_NO_ERROR) {
            release_ram_data(shdr);
            return err.str;
        }
        else {
            ilog("%s: loaded %s from %s", ls(shdr->name), get_shader_stage_str(cur_stage->stype), ls(str));
        }
    }
    return nullptr;
}

const char *get_shader_stage_str(shader_stage_type stype)
{
    switch (stype) {
    case (SHADER_STAGE_TYPE_VERTEX):
        return "vertex";
    case (SHADER_STAGE_TYPE_FRAGMENT):
        return "fragment";
    case (SHADER_STAGE_TYPE_COMPUTE):
        return "compute";
    default:
        return "undefined";
    }
}

} // namespace nslib
