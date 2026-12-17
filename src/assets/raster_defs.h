#pragma once
#include "../archive_common.h"
#include "../math/vector4.h"

namespace nslib
{

enum geometry_topology : u8
{
    GEOMETRY_TOPOLOGY_POINT_LIST,
    GEOMETRY_TOPOLOGY_LINE_LIST,
    GEOMETRY_TOPOLOGY_LINE_STRIP,
    GEOMETRY_TOPOLOGY_TRIANGLE_LIST,
    GEOMETRY_TOPOLOGY_TRIANGLE_STRIP,
    GEOMETRY_TOPOLOGY_TRIANGLE_FAN
};

enum raster_flag
{
    RASTER_FLAG_NONE,
    RASTER_FLAG_CULL_FRONT = make_flag<u8>(0),
    RASTER_FLAG_CULL_BACK = make_flag<u8>(1),
    RASTER_FLAG_DEPTH_TEST = make_flag<u8>(2),
    RASTER_FLAG_DEPTH_WRITE = make_flag<u8>(3),
    RASTER_FLAG_STENCIL_TEST = make_flag<u8>(4),
};
using raster_flags = u8;

// The parts of technique pass state that can be overwritten by a material
enum raster_override_state_flag
{
    RASTER_OVERRIDE_STATE_NONE = 0,
    RASTER_OVERRIDE_STATE_CULLING = make_flag<u8>(0),
    RASTER_OVERRIDE_STATE_STENCIL_TEST = make_flag<u8>(1),
    RASTER_OVERRIDE_STATE_STENCIL_MODE = make_flag<u8>(2),
    RASTER_OVERRIDE_STATE_BLEND_CONSTANTS = make_flag<u8>(3),
    RASTER_OVERRIDE_STATE_DEPTH_BIAS = make_flag<u8>(4),
    RASTER_OVERRIDE_STATE_ALL = (RASTER_OVERRIDE_STATE_CULLING | RASTER_OVERRIDE_STATE_STENCIL_TEST | RASTER_OVERRIDE_STATE_STENCIL_MODE |
                                 RASTER_OVERRIDE_STATE_BLEND_CONSTANTS | RASTER_OVERRIDE_STATE_DEPTH_BIAS),
};
using raster_override_state_flags = u8;

enum blend_mode
{
    BLEND_MODE_OPAQUE,
    BLEND_MODE_MASKED,
    BLEND_MODE_TRANSPARENT,
    BLEND_MODE_ADDITIVE,
    // Used blend mode constants
    BLEND_MODE_CONSTANT,
};

enum depth_mode
{
    DEPTH_MODE_NORMAL,
    DEPTH_MODE_ALWAYS,
    DEPTH_MODE_BEHIND,
    DEPTH_MODE_MATCH,
    DEPTH_MODE_OFF,
};

enum stencil_mode
{
    STENCIL_MODE_OFF,
    STENCIL_MODE_WRITE,
    STENCIL_MODE_CLIP_INSIDE,
    STENCIL_MODE_CLIP_OUTSIDE,
};

enum polygon_mode
{
    POLYGON_MODE_FILL,
    POLYGON_MODE_LINE,
    POLYGON_MODE_POINT,
};

struct raster_state
{
    raster_flags rmask;
    stencil_mode sm;
    // Only used by blend mode constant
    vec4 blend_constants;
    vec3 depth_bias;
};

pup_func(raster_state)
{
    pup_member(rmask);
    pup_enum_member(stencil_mode, u32, sm);
    pup_member(blend_constants);
    pup_member(depth_bias);
}

} // namespace nslib
