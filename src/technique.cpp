#include "technique.h"

namespace nslib
{

technique_item_ref create_asset(technique_pool *pool, const technique &copy, const char *new_asset_name)
{
    return create_render_asset_helper(pool, copy, new_asset_name);
}

void init_asset(technique *tech)
{
    arr_init(&tech->passes, tech->fl);
}

void terminate_asset(technique *tech)
{
    arr_terminate(&tech->passes);
}

} // namespace nslib
