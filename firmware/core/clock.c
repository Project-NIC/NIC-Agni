#include "clock.h"

#include "events.h"

#include "../port/port.h"

#define DAY_S 86400u

static bool known;

void clock_start(void)
{
    known = port_clock_kept();
    if (!known)
        events_add(EVENT_CLOCK_LOST);
}
bool clock_known(void) { return known; }

void clock_set(uint32_t utc)
{
    port_clock_set(utc);
    known = true;
}

/* From the port's milliseconds, which wrap after 49 days: the whole seconds since the last call
 * added up, the rest left for the next. */
uint32_t clock_run_s(void)
{
    static uint32_t run_s, run_ms;
    const uint32_t d = (port_ms() - run_ms) / 1000u;
    run_s += d;
    run_ms += d * 1000u;
    return run_s;
}

/* Days from 2000-01-01 to a date of the Gregorian calendar (H. Hinnant, days_from_civil). */
static int32_t days_from_date(int32_t y, uint32_t m, uint32_t d)
{
    y -= m <= 2;
    const int32_t era = (y >= 0 ? y : y - 399) / 400;
    const uint32_t yoe = (uint32_t)(y - era * 400);
    const uint32_t doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
    const uint32_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int32_t)doe - 730425;  /* to 1970-01-01, 719468, then 10957 days */
}

static uint8_t weekday_of(int32_t days) { return (uint8_t)((days % 7 + 7 + 5) % 7); }  /* Sat */

/* The instant of 01:00 UTC on the last Sunday of a month of 31 days. */
static uint32_t last_sunday_1h(int32_t y, uint32_t m)
{
    int32_t d = days_from_date(y, m, 31);
    d -= (weekday_of(d) + 1) % 7;  /* back to Sunday, 6 */
    return (uint32_t)d * DAY_S + 3600u;
}

bool clock_summer(uint32_t utc)
{
    const int32_t days = (int32_t)(utc / DAY_S);
    int32_t y = 2000 + days / 366;  /* at most one year short */
    while (days_from_date(y + 1, 1, 1) <= days)
        y++;
    return utc >= last_sunday_1h(y, 3) && utc < last_sunday_1h(y, 10);
}

uint32_t clock_local_s(uint32_t utc, int8_t zone, bool summer_auto)
{
    int64_t t = (int64_t)utc + zone * 3600;
    if (summer_auto && clock_summer(utc))
        t += 3600;
    return t < 0 ? 0 : (uint32_t)t;
}

void clock_local(uint32_t utc, int8_t zone, bool summer_auto, uint8_t *weekday, uint16_t *minute)
{
    const uint32_t t = clock_local_s(utc, zone, summer_auto);
    *weekday = weekday_of((int32_t)(t / DAY_S));
    *minute = (uint16_t)((t % DAY_S) / 60);
}

uint32_t clock_utc(uint16_t year, uint8_t month, uint8_t day, uint8_t hour, uint8_t minute,
                   int8_t zone, bool summer_auto)
{
    int64_t t = (int64_t)days_from_date(year, month, day) * DAY_S + hour * 3600 + minute * 60
              - zone * 3600;
    if (summer_auto && clock_summer((uint32_t)(t - 3600)))
        t -= 3600;
    return t < 0 ? 0 : (uint32_t)t;
}

/* Days from 2000-01-01 back to a date (H. Hinnant, civil_from_days). */
void clock_date(uint32_t utc, uint16_t *year, uint8_t *month, uint8_t *day)
{
    const uint32_t z = utc / DAY_S + 10957u + 719468u;  /* from 0000-03-01 */
    const uint32_t era = z / 146097u, doe = z - era * 146097u;
    const uint32_t yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
    const uint32_t doy = doe - (365u * yoe + yoe / 4u - yoe / 100u), mp = (5u * doy + 2u) / 153u;
    const uint32_t m = mp < 10u ? mp + 3u : mp - 9u;
    *year = (uint16_t)(yoe + era * 400u + (m <= 2u));
    *month = (uint8_t)m;
    *day = (uint8_t)(doy - (153u * mp + 2u) / 5u + 1u);
}
