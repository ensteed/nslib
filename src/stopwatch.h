#pragma once

#include "osdef.h"
#if defined(PLATFORM_UNIX)
#include <ctime>
#endif

#include "basic_types.h"

    
#define NSEC_TO_SEC(nsec) (((f64)nsec) / 1000000000.0)
#define NSEC_TO_MSEC(nsec) (((f64)nsec) / 1000000.0)
#define NSEC_TO_USEC(nsec) (((f64)nsec) / 1000.0)
#define SEC_TO_NSEC(sec) s64(sec * 1000000000)
#define MSEC_TO_NSEC(msec) s64(msec * 1000000)
#define USEC_TO_NSEC(usec) s64(usec * 1000)

namespace nslib
{

enum clock_type
{
    CLOCK_TYPE_MONOTONIC,
    CLOCK_TYPE_REALTIME,
    CLOCK_TYPE_PROCESS_CPU,
    CLOCK_TYPE_THREAD_CPU
};

struct timepoint
{
#if defined(PLATFORM_UNIX) 
    timespec t;
#elif defined(PLATFORM_WIN32)
    s64 t;
    s64 f;
#endif
};

struct stopwatch
{
    s32 ctype{};

    // Start of the current lap - set at restart and lap
    timepoint lap_start;

    // Time point at restart
    timepoint restart;

    // Time, in ns, between the last two laps (updated with lap_stopwatch)
    s64 dt_ns;
    // Same as dt_ns but in seconds
    f32 dt;

    // Time, in ns, between the last lap and restart (updated with lap_stopwatch)
    s64 elapsed_ns;
    // Same as elapsed_ns but in seconds
    f64 elapsed;
};

inline f64 nanos_to_sec(s64 ns) {
    return (f64)ns / 1000000000.0;
}

timepoint clock_now(s32 ctype);

timepoint timepoint_diff(const timepoint *start, const timepoint *end);

s64 timepoint_nsec(const timepoint *spec);

// Restart the stopwatch setting all timepoints to current time
void restart_stopwatch(stopwatch *sw);

// Start a new lap at the current time, updating dt_ns/dt with the length of the lap just finished and elapsed_ns/elapsed
void lap_stopwatch(stopwatch *sw);

// Return elapsed nanoseconds between now and the start of the current lap
s64 stopwatch_lap_ns(const stopwatch *sw);

// Return elapsed nanoseconds between now and last restart
s64 stopwatch_elapsed_ns(const stopwatch *sw);
} // namespace nslib
