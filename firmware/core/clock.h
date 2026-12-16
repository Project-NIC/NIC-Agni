/* The unit's time: seconds from 2000-01-01 00:00 UTC; the time zone by whole hours; summer time by
 * the EU's rule; the clock lost or kept at a start (PRINCIPLE.md, The settings). */
#ifndef CLOCK_H
#define CLOCK_H

#include <stdbool.h>
#include <stdint.h>

void clock_start(void);     /* the clock is known where it ran through the start */
bool clock_known(void);     /* false while it is lost: the moon holds */
void clock_set(uint32_t utc);  /* set and confirmed: the menu, the phone, the gateway or DCF77 */
/* The seconds the unit has run: for what lasts a time, the phone's window, the raise, the open
 * window, the day to the test pulse, so that no setting of the clock cuts or stretches it. */
uint32_t clock_run_s(void);

/* Summer time: from 01:00 UTC on the last Sunday of March to 01:00 UTC on the last Sunday of
 * October (Directive 2000/84/EC, articles 2 and 3). */
bool clock_summer(uint32_t utc);
/* The local time in seconds from 2000-01-01 00:00 of the local calendar; its weekday (0 Monday)
 * and minute of the day; and back from a local date and time to UTC, the hour that summer time
 * repeats taken as summer's. */
uint32_t clock_local_s(uint32_t utc, int8_t zone, bool summer_auto);
void clock_local(uint32_t utc, int8_t zone, bool summer_auto, uint8_t *weekday, uint16_t *minute);
uint32_t clock_utc(uint16_t year, uint8_t month, uint8_t day, uint8_t hour, uint8_t minute,
                   int8_t zone, bool summer_auto);
/* The date of an instant from 2000, UTC for the logs' text, local for the screen. */
void clock_date(uint32_t utc, uint16_t *year, uint8_t *month, uint8_t *day);

#endif
