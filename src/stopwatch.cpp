#include "stopwatch.h"

#if defined(PLATFORM_WIN32)
    #define NOMINMAX
    #include <windows.h>
#endif

namespace nslib
{
timepoint clock_now(s32 ctype)
{
    timepoint temp;
#if defined(PLATFORM_UNIX)
    clockid_t t;
    switch (ctype) {
    case (CLOCK_TYPE_MONOTONIC):
        t = CLOCK_MONOTONIC;
        break;
    case (CLOCK_TYPE_REALTIME):
        t = CLOCK_REALTIME;
        break;
    case (CLOCK_TYPE_PROCESS_CPU):
        t = CLOCK_PROCESS_CPUTIME_ID;
        break;
    case (CLOCK_TYPE_THREAD_CPU):
        t = CLOCK_THREAD_CPUTIME_ID;
        break;
    }
    clock_gettime(t, &temp.t);
#elif defined(PLATFORM_WIN32)
    LARGE_INTEGER t, f;
    QueryPerformanceCounter(&t);
    QueryPerformanceFrequency(&f);
    temp.t = t.QuadPart;
    temp.f = f.QuadPart;
#endif
    return temp;
}

timepoint timepoint_diff(const timepoint *start, const timepoint *end)
{
    timepoint temp;
#if defined(PLATFORM_UNIX)
    temp.t.tv_sec = end->t.tv_sec - start->t.tv_sec;
    temp.t.tv_nsec = end->t.tv_nsec - start->t.tv_nsec;
#elif defined(PLATFORM_WIN32)
    temp.t = end->t - start->t;
    temp.f = end->f;
#endif
    return temp;
}

s64 timepoint_nsec(const timepoint *spec)
{
    s64 ret{};
#if defined(PLATFORM_UNIX)
    ret = SEC_TO_NSEC(spec->t.tv_sec) + spec->t.tv_nsec;
#elif defined(PLATFORM_WIN32)
    ret = SEC_TO_NSEC(spec->t / spec->f) + SEC_TO_NSEC(spec->t % spec->f) / spec->f;
#endif
    return ret;
}

void stopwatch_restart(stopwatch *sw)
{
    sw->restart = clock_now(sw->ctype);
    sw->split = sw->restart;
    sw->dt_ns = 0;
}

void stopwatch_split(stopwatch *sw)
{
    timepoint cur = clock_now(sw->ctype);
    timepoint split_dt = timepoint_diff(&sw->split, &cur);
    sw->dt_ns = timepoint_nsec(&split_dt);
    sw->dt = nanos_to_sec(sw->dt_ns);
    sw->split = cur;
}

s64 stopwatch_split_dt(const stopwatch *sw)
{
    timepoint cur = clock_now(sw->ctype);
    timepoint split_dt = timepoint_diff(&sw->split, &cur);
    return timepoint_nsec(&split_dt);
}

s64 stopwatch_elapsed_dt(const stopwatch *sw)
{
    timepoint cur = clock_now(sw->ctype);
    timepoint split_dt = timepoint_diff(&sw->restart, &cur);
    return timepoint_nsec(&split_dt);
}

} // namespace nslib
