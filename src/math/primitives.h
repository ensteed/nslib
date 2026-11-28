#pragma once

#include "matrix4.h"

namespace nslib
{

template<class T>
struct rectangle
{
    T x;
    T y;
    T w;
    T h;
};

pup_func_tt(rectangle)
{
    pup_member(x);
    pup_member(y);
    pup_member(w);
    pup_member(h);
}

template<class T>
struct cube_generic
{
    vector3<T> min;
    vector3<T> max;
};

pup_func_tt(cube_generic)
{
    pup_member(min);
    pup_member(max);
}

template<typename T>
struct transform_trs_generic
{
    vector3<T> pos;
    quaternion<T> orientation;
    vector3<T> scale{1};
};

template<typename T>
transform_trs_generic<T> interpolate_trs(const transform_trs_generic<T> &prev, const transform_trs_generic<T> &current, T alpha)
{
    return {
        .pos = math::lerp(prev.pos, current.pos, alpha),
        .orientation = math::nlerp(prev.orientation, current.orientation, alpha),
        .scale = math::lerp(prev.scale, current.scale, alpha),
    };
}

template<typename T>
transform_trs_generic<T> apply_trs(const transform_trs_generic<T> &lhs, const transform_trs_generic<T> &rhs)
{
    return {.pos = lhs.pos + lhs.orientation * (lhs.scale * rhs.pos),
            .orientation = lhs.orientation * rhs.orientation,
            .scale = lhs.scale * rhs.scale};
}

template<typename T>
matrix4<T> build_mat4_from_trs(const transform_trs_generic<T> &trs)
{
    return math::model_tform(trs.pos, trs.orientation, trs.scale);
}

using s8rect = rectangle<s8>;
using s16rect = rectangle<s16>;
using srect = rectangle<s32>;
using s64rect = rectangle<s64>;
using u8rect = rectangle<u8>;
using u16rect = rectangle<u16>;
using urect = rectangle<u32>;
using u64rect = rectangle<u64>;
using rect = rectangle<f32>;
using f64rect = rectangle<f64>;

using s8cube = cube_generic<s8>;
using s16cube = cube_generic<s16>;
using scube = cube_generic<s32>;
using s64cube = cube_generic<s64>;
using u8cube = cube_generic<u8>;
using u16cube = cube_generic<u16>;
using ucube = cube_generic<u32>;
using u64cube = cube_generic<u64>;
using cube = cube_generic<f32>;
using f64cube = cube_generic<f64>;

using s8transform_trs = transform_trs_generic<s8>;
using s16transform_trs = transform_trs_generic<s16>;
using stransform_trs = transform_trs_generic<s32>;
using s64transform_trs = transform_trs_generic<s64>;
using u8transform_trs = transform_trs_generic<u8>;
using u16transform_trs = transform_trs_generic<u16>;
using utransform_trs = transform_trs_generic<u32>;
using u64transform_trs = transform_trs_generic<u64>;
using transform_trs = transform_trs_generic<f32>;
using f64transform_trs = transform_trs_generic<f64>;

} // namespace nslib
