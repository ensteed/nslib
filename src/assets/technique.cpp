#include "technique.h"

namespace nslib
{

void process_technique_updates(technique_pool *pool)
{
    process_render_asset_updates(pool);
}

void init_asset(technique *tech)
{
    arr_init(&tech->passes, tech->fl);
}

void terminate_asset(technique *tech)
{
    arr_terminate(&tech->passes);
}

idx_t find_shader_pass(const technique &tech, const rid &shader)
{
    for (idx_t i = 0; i < tech.passes.size; ++i) {
        if (tech.passes[i].shader == shader) return i;
    }
    return INVALID_IDX;
}

u32 mark_techniques_dirty(technique_pool *pool, const rid &shader)
{
    u32 count = 0;
    for (auto iter = asset_pool_begin(pool); is_valid(iter); iter = asset_pool_next(pool, iter)) {
        if (find_shader_pass(*iter.item, shader) != INVALID_IDX) {
            mark_asset_dirty(pool, iter.hndl);
            ++count;
        }
    }
    return count;
}


} // namespace nslib
