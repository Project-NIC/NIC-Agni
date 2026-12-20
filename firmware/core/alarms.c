/* The two alarms (PRINCIPLE.md, The settings): each rings on its days at its local time until a
 * button is pressed, 10 minutes at most; a press snoozes it where the snooze is set, and it rings
 * again so many minutes on. The clock's alarm A holds the nearer of the alarms and the snooze,
 * planned again at every reading, so that a change of the settings, the clock, the zone or summer
 * time follows within 10 s. None rings while the clock is lost. */
#include "alarms.h"
#include "agni.h"
#include "cells.h"
#include "clock.h"
#include "settings.h"
#include "../port/port.h"

#define RING_S 600u

static uint32_t planned;  /* the next alarm's minute, UTC; 0 none */
static uint32_t until;    /* the ring's end at the latest; 0 silent */
static uint32_t snoozed;  /* the snoozed ring's second, UTC; 0 none */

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
    uint32_t next = clock_known() ? next_after(now) : 0;
    if (snoozed && clock_known() && (!next || snoozed < next))
        next = snoozed;
    if (next != planned) {
        planned = next;
        port_alarm(next);
    }
}

/* The front light rings too where it is fitted, unless the cells are weak. */
static void ring(uint32_t now)
{
    const uint8_t *s = agni_settings();
    const bool light = (port_fitted() & FITTED_LIGHT) && cells_state() < CELLS_WEAK;
    until = now + RING_S;
    port_piezo(s[S_SOUND], s[S_VOLUME], light ? s[S_RING_LIGHT] : RING_LIGHT_OFF);
}

static void silence(void)
{
    if (until)
        port_piezo(0, 0, RING_LIGHT_OFF);
    until = 0;
}

static void check(void)
{
    const uint32_t now = port_clock();

    if (until && now >= until)
        silence();  /* 10 minutes unanswered: no snooze */
    if (planned && now >= planned) {
        if (now < planned + 60u && clock_known())  /* within its minute */
            ring(now);
        if (snoozed == planned)
            snoozed = 0;
        planned = 0;
    }
    plan(now);
}

void alarms_start(void)
{
    planned = until = snoozed = 0;
    port_piezo(0, 0, RING_LIGHT_OFF);
    port_alarm(0);
    plan(port_clock());
}

void alarms_due(void) { check(); }
void alarms_tick(void) { check(); }
bool alarms_ringing(void) { return until != 0; }

bool alarms_snooze(void)
{
    const uint8_t minutes = agni_settings()[S_SNOOZE];
    const bool snooze = until && minutes;
    silence();
    if (snooze) {
        snoozed = port_clock() + minutes * 60u;
        plan(port_clock());
    }
    return snooze;
}

void alarms_stop(void)
{
    silence();
    if (snoozed) {
        snoozed = 0;
        plan(port_clock());
    }
}
