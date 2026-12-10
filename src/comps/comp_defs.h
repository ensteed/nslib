#pragma once
#include "../containers/string.h"

namespace nslib
{
using ent_id = u32;
struct comp_db;

enum comp_type
{
    COMP_TYPE_TRANSFORM,
    COMP_TYPE_CAMERA,
    COMP_TYPE_STATIC_MESH,
    COMP_TYPE_USER_BASE,
};

enum comp_bits : u8
{
    COMP_USER_BASE_BIT
};

using comp_flags = u64;

struct entity
{
    ent_id id;
    string name;
    comp_db *cdb;
};

} // namespace nslib
