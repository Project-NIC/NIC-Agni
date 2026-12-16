/* The two alarms (PRINCIPLE.md, The settings): each rings on its days at its local time until a
 * button is pressed, 10 minutes at most; the clock's alarm A holds the nearer, planned again at
 * every reading, so that a change of the settings, the clock, the zone or summer time follows
 * within 10 s. None rings while the clock is lost. */
#include "alarms.h"
#include "agni.h"
#include "clock.h"
#include "settings.h"
#include "../port/port.h"

#define RING_S 600u

static uint32_t planned;  /* the next alarm's minute, UTC; 0 none */
static uint32_t until;    /* the ring's end at the latest; 0 silent */

/* The nearest minute of an alarm that is on, after utc; 0 none. */
static uint32_t next_after(uint32_t utc)
{
    const uint8_t *s = agni_settings();
    const int8_t zone = (int8_t)s[S_ZONE];
    const bool summer = s[S_SUMMER] != 0;
    const uint32_t lt = clock_local_s(utc, zone, summer);
    uint8_t wd;
    uint16_t minute;
    uint32_t best = 0;

    clock_local(utc, zone, summer, &wd, &minute);
    for (unsigned a = 0; a < 2; a++) {
        const uint8_t *al = &s[a ? S_ALARM2 : S_ALARM1];  /* on, days, hour, minute */
        if (!al[0])
            continue;
        for (unsigned k = 0; k <= 7; k++) {
            if (!(al[1] >> ((wd + k) % 7) & 1))
                continue;
            uint16_t y;
            uint8_t m, d;
            clock_date(lt + k * 86400u, &y, &m, &d);
            const uint32_t t = clock_utc(y, m, d, al[2], al[3], zone, summer);
            if (t > utc) {
                if (!best || t < best)
                    best = t;
                break;
            }
        }
    }
    return best;
}

static void plan(uint32_t now)
{
    const uint32_t next = clock_known() ? next_after(now) : 0;
    if (next != planned) {
        planned = next;
        port_alarm(next);
    }
}

static void check(void)
{
    const uint32_t now = port_clock();
    const uint8_t *s = agni_settings();

    if (until && now >= until)
        alarms_stop();
    if (planned && now >= planned) {
        if (now < planned + 60u && clock_known()) {  /* within its minute */
            until = now + RING_S;
            port_piezo(s[S_SOUND], s[S_VOLUME]);
        }
        planned = 0;
    }
    plan(now);
}

void alarms_start(void)
{
    planned = until = 0;
    port_piezo(0, 0);
    port_alarm(0);
    plan(port_clock());
}

void alarms_due(void) { check(); }
void alarms_tick(void) { check(); }
bool alarms_ringing(void) { return until != 0; }

void alarms_stop(void)
{
    if (until)
        port_piezo(0, 0);
    until = 0;
}
