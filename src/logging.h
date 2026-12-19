#pragma once

#include <cstdio>
#include <cstdint>
#include "osdef.h"

#define tlog(...) nslib::lprint(nslib::GLOBAL_LOGGER, nslib::LOG_TRACE, __FILE__, __func__, __LINE__, __VA_ARGS__)
#define dlog(...) nslib::lprint(nslib::GLOBAL_LOGGER, nslib::LOG_DEBUG, __FILE__, __func__, __LINE__, __VA_ARGS__)
#define ilog(...) nslib::lprint(nslib::GLOBAL_LOGGER, nslib::LOG_INFO, __FILE__, __func__, __LINE__, __VA_ARGS__)
#define wlog(...) nslib::lprint(nslib::GLOBAL_LOGGER, nslib::LOG_WARN, __FILE__, __func__, __LINE__, __VA_ARGS__)
#define elog(...) nslib::lprint(nslib::GLOBAL_LOGGER, nslib::LOG_ERROR, __FILE__, __func__, __LINE__, __VA_ARGS__)
#define clog(...) nslib::lprint(nslib::GLOBAL_LOGGER, nslib::LOG_CRITICAL, __FILE__, __func__, __LINE__, __VA_ARGS__)

#define wlog_once(...)                                                                                                                     \
    do {                                                                                                                                   \
        static b8 wlogged_ = false;                                                                                                        \
        if (!wlogged_) {                                                                                                                   \
            wlogged_ = true;                                                                                                               \
            wlog(__VA_ARGS__);                                                                                                             \
        }                                                                                                                                  \
    } while (0)

#define elog_once(...)                                                                                                                     \
    do {                                                                                                                                   \
        static b8 elogged_ = false;                                                                                                        \
        if (!elogged_) {                                                                                                                   \
            elogged_ = true;                                                                                                               \
            elog(__VA_ARGS__);                                                                                                             \
        }                                                                                                                                  \
    } while (0)

#if defined(__GNUC__) || defined(__clang__)
    #define PRINTF_FMT(fmt_idx, args_idx) __attribute__((format(printf, fmt_idx, args_idx)))
#else
    #define PRINTF_FMT(fmt_idx, args_idx)
#endif

struct tm;
namespace nslib
{
struct logging_ctxt;

dllapi extern logging_ctxt *GLOBAL_LOGGER;

struct log_event
{
    va_list ap;
    const char *fmt;
    const char *file;
    const char *func;
    tm *time;
    void *udata;
    int line;
    int level;
    uint64_t thread_id;
};

using logging_cbfn = void(log_event *ev);
using logging_lock_cbfn = void(bool lock, void *udata);

struct logging_cb_data
{
    logging_cbfn *fn;
    void *udata;
    int level;
};

struct lock_cb_data
{
    logging_lock_cbfn *fn;
    void *udata;
};

enum
{
    LOG_TRACE,
    LOG_DEBUG,
    LOG_INFO,
    LOG_WARN,
    LOG_ERROR,
    LOG_CRITICAL
};

logging_ctxt *create_logger(const char *name, int level, bool quiet);
void destroy_logger(logging_ctxt *logger);
const char *logging_level_string(logging_ctxt *logger, int level);
void set_logging_lock(logging_ctxt *logger, const lock_cb_data &cb_data);
void set_logging_level(logging_ctxt *logger, int level);
int logging_level(logging_ctxt *logger);
void set_quiet_logging(logging_ctxt *logger, bool enable);
int add_logging_fp(logging_ctxt *logger, FILE *fp, int level);
int add_logging_callback(logging_ctxt *logger, const logging_cb_data &cb_data);
void lprint(logging_ctxt *logger, int level, const char *file, const char *func, int line, const char *fmt, ...) PRINTF_FMT(6,7);

} // namespace nslib
