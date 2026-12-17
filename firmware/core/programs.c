#include "programs.h"

#include <stddef.h>

#include "settings.h"

#define HOLD_SINCE 0xFFFFu

/* P1 to P4, the four days of Watts 760's first programs: each change's half hour (14 is 7:00)
 * and whether the sun comes with it, in time order (PRINCIPLE.md, The settings). */
static const struct { uint8_t program, half, sun; } fixed[] = {
    {PROGRAM_P1, 14, 1}, {PROGRAM_P1, 18, 0}, {PROGRAM_P1, 36, 1}, {PROGRAM_P1, 46, 0},
    {PROGRAM_P2, 14, 1}, {PROGRAM_P2, 18, 0}, {PROGRAM_P2, 24, 1}, {PROGRAM_P2, 28, 0},
    {PROGRAM_P2, 36, 1}, {PROGRAM_P2, 46, 0},
    {PROGRAM_P3, 16, 1}, {PROGRAM_P3, 46, 0},
    {PROGRAM_P4, 14, 1}, {PROGRAM_P4, 38, 0},
};

static const change_t none = {CHANGE_NONE, 0};

/* A change of P5 to P8 in the settings: its minute, then its value, little-endian. */
static unsigned own_at(uint8_t program, unsigned i)
{
    return S_P5 + (program - PROGRAM_P5) * OWN_BYTES + i * 4u;
}

static change_t get(const uint8_t *b)
{
    const change_t c = {(uint16_t)(b[0] | b[1] << 8), (int16_t)(uint16_t)(b[2] | b[3] << 8)};
    return c;
}

static void put(uint8_t *b, change_t c)
{
    b[0] = (uint8_t)c.minute;
    b[1] = (uint8_t)(c.minute >> 8);
    b[2] = (uint8_t)c.value;
    b[3] = (uint8_t)((uint16_t)c.value >> 8);
}

void programs_clear(program_t *p)
{
    for (unsigned d = 0; d < 7; d++)
        for (unsigned i = 0; i < PER_DAY; i++)
            p->day[d][i] = none;
}

bool programs_empty(const program_t *p)
{
    for (unsigned d = 0; d < 7; d++)
        for (unsigned i = 0; i < PER_DAY; i++)
            if (p->day[d][i].minute != CHANGE_NONE)
                return false;
    return true;
}

void programs_day(const uint8_t *settings, uint8_t program, change_t day[OWN_PER_DAY])
{
    unsigned n = 0;
    for (unsigned i = 0; i < OWN_PER_DAY; i++)
        day[i] = program >= PROGRAM_P5 && program <= PROGRAM_P8
               ? get(&settings[own_at(program, i)]) : none;
    for (unsigned k = 0; k < sizeof fixed / sizeof fixed[0]; k++)
        if (fixed[k].program == program) {
            day[n].minute = (uint16_t)(fixed[k].half * 30u);
            day[n++].value = fixed[k].sun ? VALUE_SUN : VALUE_MOON;
        }
}

void programs_week(const uint8_t *settings, program_t *p)
{
    programs_clear(p);
    for (unsigned d = 0; d < 7; d++)
        programs_day(settings, settings[S_WEEK + d], p->day[d]);
}

/* As they come: the sun from 6:00, the moon from 22:00. */
void programs_own_defaults(uint8_t *settings)
{
    const change_t sun = {6 * 60, VALUE_SUN}, moon = {22 * 60, VALUE_MOON};
    for (uint8_t program = PROGRAM_P5; program <= PROGRAM_P8; program++)
        for (unsigned i = 0; i < OWN_PER_DAY; i++)
            put(&settings[own_at(program, i)], i == 0 ? sun : i == 1 ? moon : none);
}

/* A program's changes on half hours, each later than the one before, each the sun or the moon,
 * the unused places after them. */
int programs_own_check(const uint8_t *settings)
{
    for (uint8_t program = PROGRAM_P5; program <= PROGRAM_P8; program++) {
        bool ended = false;
        int before = -1;
        for (unsigned i = 0; i < OWN_PER_DAY; i++) {
            const unsigned at = own_at(program, i);
            const change_t c = get(&settings[at]);
            if (c.minute == CHANGE_NONE) {
                ended = true;
                continue;
            }
            if (ended || c.minute >= 1440u || c.minute % 30u || (int)c.minute <= before
                || (c.value != VALUE_SUN && c.value != VALUE_MOON))
                return (int)at;
            before = c.minute;
        }
    }
    return -1;
}

void programs_own_put(uint8_t *settings, uint8_t program, const change_t given[OWN_PER_DAY])
{
    change_t day[OWN_PER_DAY];
    unsigned n = 0;
    for (unsigned i = 0; i < OWN_PER_DAY; i++) {
        const change_t c = given[i];
        unsigned k = 0;
        if (c.minute == CHANGE_NONE)
            continue;
        while (k < n && day[k].minute < c.minute)
            k++;
        if (k < n && day[k].minute == c.minute) {
            day[k] = c;  /* the same time: the later place stays */
            continue;
        }
        for (unsigned m = n++; m > k; m--)
            day[m] = day[m - 1];
        day[k] = c;
    }
    for (unsigned i = 0; i < OWN_PER_DAY; i++)
        put(&settings[own_at(program, i)], i < n ? day[i] : none);
}

change_t programs_own_at(const uint8_t *settings, uint8_t program, unsigned i)
{
    return get(&settings[own_at(program, i)]);
}

void programs_own_set(uint8_t *settings, uint8_t program, unsigned i, change_t c)
{
    put(&settings[own_at(program, i)], c);
}

/* The last change at or before a minute of a day, looking back through the week, and its day;
 * of two at one time the later place; NULL in an empty table. */
static const change_t *last(const program_t *p, uint8_t weekday, uint16_t minute, unsigned *day)
{
    for (unsigned back = 0; back <= 7; back++) {
        const unsigned d = (weekday + 7u - back % 7u) % 7u;
        const change_t *best = NULL;
        for (unsigned i = 0; i < PER_DAY; i++) {
            const change_t *c = &p->day[d][i];
            if (c->minute == CHANGE_NONE || (back == 0 && c->minute > minute))
                continue;
            if (!best || c->minute >= best->minute)
                best = c;
        }
        if (best) {
            *day = d;
            return best;
        }
    }
    return NULL;
}

bool programs_sun(const program_t *p, uint8_t weekday, uint8_t half)
{
    unsigned day;
    const change_t *c = last(p, weekday, (uint16_t)(half * 30u), &day);
    return c && c->value == VALUE_SUN;
}

program_now_t programs_now(const uint8_t *settings, const program_t *gw, bool gw_runs,
                           uint8_t weekday, uint16_t minute)
{
    static program_t table;  /* the week, made anew: the settings may have changed */
    const int16_t sun = (int16_t)(settings[S_SUN] * 50), moon = (int16_t)(settings[S_MOON] * 50);
    program_now_t now = {SET_HOLD, HOLD_SINCE};  /* a gateway's program empty or stopped */
    unsigned day;

    if (settings[S_PROGRAM] != RUNS_WEEK) {
        if (!gw_runs)
            return now;
    } else {
        programs_week(settings, &table);
        gw = &table;
        now.centi = moon;  /* a week without a change: the moon */
    }
    const change_t *c = last(gw, weekday, minute, &day);
    if (c) {
        now.centi = c->value == VALUE_SUN ? sun : c->value == VALUE_MOON ? moon : c->value;
        now.since = (uint16_t)(day * 1440u + c->minute);
    }
    return now;
}
