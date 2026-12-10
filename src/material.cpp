#include "material.h"

namespace nslib
{

material_item_ref create_asset(material_pool *pool, const material &copy, const char *new_asset_name)
{
    return create_render_asset_helper(pool, copy, new_asset_name);
}

void init_asset(material *mat)
{
    arr_init(&mat->techniques, mat->fl);
}

void terminate_asset(material *mat)
{}

} // namespace nslib
