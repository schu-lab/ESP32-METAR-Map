// ============================================================================
// datetime.ino -- format a METAR observation epoch for display and logging.
//
// The API returns the observation time as a Unix epoch. We use the standard C
// time library (gmtime_r / strftime) instead of hand-rolled calendar math.
// ============================================================================
#include <time.h>

// UTC "YYYY-MM-DDTHH:MM:SSZ" -- used for serial logging.
String metarTimeUTC(time_t epoch) {
    struct tm t;
    gmtime_r(&epoch, &t);
    char buf[21];
    strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &t);
    return String(buf);
}

// Local "YYYY-MM-DD HH:MM" with TIMEZONE_OFFSET_HOURS applied -- shown on OLED.
String metarTimeLocal(time_t epoch) {
    time_t shifted = epoch + (time_t)TIMEZONE_OFFSET_HOURS * 3600;
    struct tm t;
    gmtime_r(&shifted, &t);  // gmtime of a shifted epoch == local wall clock
    char buf[17];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", &t);
    return String(buf);
}
