#pragma once
#include "asset_cache.h" // IWYU pragma: export
#include "asset_macros.h"
#include "render_ext.h"
#include "../containers/array.h"
#include "../render_defs.h"
#include "technique.h"

namespace nslib
{

enum shader_stage_type
{
    SHADER_STAGE_TYPE_VERTEX,
    SHADER_STAGE_TYPE_FRAGMENT,
    SHADER_STAGE_TYPE_COMPUTE,
    SHADER_STAGE_TYPE_COUNT,
};

struct shader_stage
{
    small_str entry_point;
    shader_stage_type stype;
    byte_array src;
};

struct shader
{
    ASSET(SHADER, efx);
    array<shader_stage> stages;
    rshader_handle rhndl;
};

DEFINE_ASSET_POOL_TYPE(shader, renderer_asset_ext<rshader_handle>);

void init_asset(shader *shdr);
void terminate_asset(shader *shdr);
ASSET_DEFAULT_COPY(shader);

void process_shader_updates(shader_pool *apool, technique_pool *tpool);

void release_ram_data(shader *shdr);
const char *load_shader(shader *shdr, const char *path);
const char *get_shader_stage_str(shader_stage_type stype);

} // namespace nslib
