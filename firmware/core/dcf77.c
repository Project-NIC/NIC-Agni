/* DCF77's time code (PTB, *DCF77 time code*; D. Mills, *Time and Standard Frequency Station
 * DCF77*): each second but the 59th the carrier drops, 0.1 s for a 0 and 0.2 s for a 1; the
 * missing 59th marks the minute, which begins with the next drop. The marks 0 to 58 carry the
 * time of the minute that follows: 0 always 0; 17 and 18 CEST and CET; 20 always 1; 21-27 the
 * minute, 28 its parity; 29-34 the hour, 35 its parity; 36-41 the day, 42-44 the weekday from
 * Monday 1, 45-49 the month, 50-57 the year in its century, 58 the parity of 36-57; BCD, the
 * parities even. A minute of 60 marks, a leap second's, is not used.
 *
 * The receiver wakes once a day at 3:00 of the unit's time, and while the clock is lost at the
 * start and every hour after; it sleeps again when two minutes in a row agree, the second set as
 * the clock, confirmed, or after 5 minutes. */
#include "dcf77.h"

#include "agni.h"
#include "clock.h"
#include "settings.h"
#include "../port/port.h"

#define TRY_S 300u     /* a reception at most */
#define AGAIN_S 3600u  /* while the clock is lost */
#define DAILY_MIN 180u /* 3:00 */

static bool on, tried;
static uint32_t since, last_try;  /* this reception's start; the last one's, by the clock */
static uint32_t last_day;         /* the local day of the last daily reception, +1; 0 none */
static uint32_t drop_at;          /* the last drop's start, ms */
static bool synced;               /* a minute's mark seen and every second since */
static uint8_t n;                 /* the marks of this minute so far */
static uint8_t bits[60];
static uint32_t previous;         /* the time the last good minute gave, UTC; 0 none */

static void power(bool wake)
{
    on = wake;
    port_dcf77(wake);
    synced = false;
    previous = 0;
    n = 0;
}

void dcf77_start(void)
{
    tried = false;
    last_day = 0;
    power(false);
}

void dcf77_stop(void)
{
    if (on)
        power(false);
}

bool dcf77_on(void) { return on; }

void dcf77_tick(void)
{
    const uint8_t *s = agni_settings();
    const uint32_t now = port_clock();

    if (!(port_fitted() & FITTED_DCF77) || !s[S_DCF77]) {
        dcf77_stop();
        return;
    }
    if (on) {
        if (now - since >= TRY_S)
            power(false);
        return;
    }
    bool due;
    if (!clock_known())
        due = !tried || now - last_try >= AGAIN_S;
    else {
        const uint32_t lt = clock_local_s(now, (int8_t)s[S_ZONE], s[S_SUMMER]);
        const uint32_t day = lt / 86400u + 1u, minute = lt % 86400u / 60u;
        due = day != last_day && minute >= DAILY_MIN && minute < DAILY_MIN + 5u;
        if (due)
            last_day = day;
    }
    if (due) {
        tried = true;
        since = last_try = now;
        power(true);
    }
}

/* A BCD field of count marks from the first, its weights 1, 2, 4, 8, 10, 20, 40, 80; -1 where its
 * units are past 9. */
static int bcd(unsigned first, unsigned count)
{
    static const uint8_t w[] = {1, 2, 4, 8, 10, 20, 40, 80};
    int units = 0, tens = 0;
    for (unsigned k = 0; k < count; k++) {
        if (k < 4)
            units += bits[first + k] * w[k];
        else
            tens += bits[first + k] * w[k];
    }
    return units > 9 ? -1 : units + tens;
}

static bool even(unsigned first, unsigned last)
{
    unsigned ones = 0;
    for (unsigned k = first; k <= last; k++)
        ones += bits[k];
    return ones % 2 == 0;
}

/* The minute just received, as UTC of the minute that begins now; 0 where it does not hold. */
static uint32_t minute_utc(void)
{
    if (n != 59 || bits[0] || !bits[20] || bits[17] == bits[18] || !even(21, 28) || !even(29, 35)
        || !even(36, 58))
        return 0;
    const int mi = bcd(21, 7), h = bcd(29, 6), d = bcd(36, 6), wd = bcd(42, 3), mo = bcd(45, 5),
              y = bcd(50, 8);
    if (mi < 0 || mi > 59 || h < 0 || h > 23 || d < 1 || d > 31 || wd < 1 || wd > 7 || mo < 1
        || mo > 12 || y < 0 || y > 99)
        return 0;
    /* the day must be in its month, and its weekday the one sent */
    const uint32_t noon = clock_utc((uint16_t)(2000 + y), (uint8_t)mo, (uint8_t)d, 12, 0, 0, false);
    uint16_t yy;
    uint8_t mm, dd, weekday;
    uint16_t minute;
    clock_date(noon, &yy, &mm, &dd);
    clock_local(noon, 0, false, &weekday, &minute);
    if (yy != 2000 + y || mm != mo || dd != d || weekday + 1 != wd)
        return 0;
    /* CET is UTC+1; CEST an hour more */
    return clock_utc((uint16_t)(2000 + y), (uint8_t)mo, (uint8_t)d, (uint8_t)h, (uint8_t)mi, 1,
                     false) - (bits[17] ? 3600u : 0u);
}

void dcf77_edge(bool drop, uint32_t ms)
{
    if (!on)
        return;
    if (!drop) {  /* the carrier back: the drop's length, a 0 or a 1 */
        const uint32_t len = ms - drop_at;
        if (synced && n < 60 && len >= 70 && len <= 130)
            bits[n++] = 0;
        else if (synced && n < 60 && len >= 170 && len <= 230)
            bits[n++] = 1;
        else
            synced = false;
        return;
    }
    const uint32_t gap = ms - drop_at;
    drop_at = ms;
    if (gap >= 1800 && gap <= 2200) {  /* the 59th missing: the minute begins with this drop */
        const uint32_t t = synced ? minute_utc() : 0;
        if (t && previous && t == previous + 60u) {
            clock_set(t + (port_ms() - ms) / 1000u);
            power(false);
            return;
        }
        previous = t;
        synced = true;
        n = 0;
    } else if (gap < 900 || gap > 1100)
        synced = false;  /* lost: the next minute's mark is waited for */
}
