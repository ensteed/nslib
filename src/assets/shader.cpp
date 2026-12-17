#include "../platform.h"
#include "shader.h"

namespace nslib
{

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

void process_shader_updates(shader_pool *apool, technique_pool *tpool)
{
    for (u32 di = 0; di < apool->dirty.size; ++di) {
        u64 word = apool->dirty[di];
        while (word) {
            u32 bit = ctz(word);
            u64 flag = make_flag<u64>(bit);
            idx_t slot_i = (di << BITSET_SHIFT<u64>) + bit;
            mark_techniques_dirty(tpool, apool->assets.slots[slot_i].item.id);
            // Mark render update
            set_flags(apool->ext.render_dirty[di], flag);
            unset_flags(word, flag);
        }
        apool->dirty[di] = word;
    }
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
