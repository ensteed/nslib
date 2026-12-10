#include "static_mesh.h"

namespace nslib
{
void init_comp(static_mesh *sm, mem_arena *arena)
{
    // add_comp can copy a populated component in - only claim an arena if there isn't one
    if (!sm->mat_mapping.arena) {
        arr_init(&sm->mat_mapping, arena);
    }
}

void terminate_comp(static_mesh *sm)
{
    arr_terminate(&sm->mat_mapping);
}

} // namespace nslib
