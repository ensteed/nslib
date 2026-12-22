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

void restart_stopwatch(stopwatch *sw)
{
    sw->restart = clock_now(sw->ctype);
    sw->lap_start = sw->restart;
    sw->dt_ns = 0;
}

void lap_stopwatch(stopwatch *sw)
{
    timepoint cur = clock_now(sw->ctype);
    timepoint diff = timepoint_diff(&sw->lap_start, &cur);
    timepoint elapsed_tp = timepoint_diff(&sw->restart, &cur);

    sw->dt_ns = timepoint_nsec(&diff);
    sw->elapsed_ns = timepoint_nsec(&elapsed_tp);
    sw->dt = NSEC_TO_SEC(sw->dt_ns);
    sw->elapsed = NSEC_TO_SEC(sw->elapsed_ns);
    sw->lap_start = cur;
}

s64 stopwatch_lap_ns(const stopwatch *sw)
{
    timepoint cur = clock_now(sw->ctype);
    timepoint diff = timepoint_diff(&sw->lap_start, &cur);
    return timepoint_nsec(&diff);
}

s64 stopwatch_elapsed_ns(const stopwatch *sw)
{
    timepoint cur = clock_now(sw->ctype);
    timepoint diff = timepoint_diff(&sw->restart, &cur);
    return timepoint_nsec(&diff);
}

} // namespace nslib
