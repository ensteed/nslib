#include "material.h"

namespace nslib
{

void init_asset(material *mat)
{
    arr_init(&mat->techniques, mat->fl);
}

void terminate_asset(material *mat)
{}

void process_material_updates(material_pool *pool)
{
    process_render_asset_updates(pool);
}

} // namespace nslib
