#include "log.h"
#include <stdarg.h>

LogLevel loglevel = LOG_LEVEL_DEBUG;

void set_loglevel(LogLevel level)
{
    loglevel = level;
}

static void log_msg(const char *prefix, const char *format, va_list args)
{
    printf("[%s]\t", prefix);
    vprintf(format, args);
}

void ndcDebug(const char *format, ...)
{
    if (loglevel <= LOG_LEVEL_DEBUG) {
        va_list args;
        va_start(args, format);
        log_msg("DEBUG", format, args);
        va_end(args);
    }
}

void ndcWarn(const char *format, ...)
{
    if (loglevel <= LOG_LEVEL_WARNING) {
        va_list args;
        va_start(args, format);
        log_msg("WARN", format, args);
        va_end(args);
    }
}

void ndcError(const char *format, ...)
{
    if (loglevel <= LOG_LEVEL_ERROR) {
        va_list args;
        va_start(args, format);
        log_msg("ERROR", format, args);
        va_end(args);
    }
}