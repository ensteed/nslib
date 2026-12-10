#include "technique.h"

namespace nslib
{

void init_asset(technique *tech)
{
    arr_init(&tech->passes, tech->fl);
}

void terminate_asset(technique *tech)
{
    arr_terminate(&tech->passes);
}

} // namespace nslib
