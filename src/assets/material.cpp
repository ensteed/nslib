#include "material.h"

namespace nslib
{

void init_asset(material *mat)
{
    arr_init(&mat->techniques, mat->fl);
}

void terminate_asset(material *mat)
{}

} // namespace nslib
