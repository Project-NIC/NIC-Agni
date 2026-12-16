#include "programs.h"

#include "settings.h"

#define WEEK_HALVES (7u * 48u)
#define HOLD_SINCE 0xFFFFu

enum { MON = 1, FRI = 16, WORK = 0x1F, WEEKEND = 0x60 };

/* P1 to P4, Watts 760's first four: the sun in these half hours, from and to (14 is 7:00), the
 * moon in the rest (PRINCIPLE.md, The settings). */
static const struct { uint8_t program, days, from, to; } fixed[] = {
    {PROGRAM_P1, WORK, 14, 18}, {PROGRAM_P1, WORK, 36, 46}, {PROGRAM_P1, WEEKEND, 16, 46},
    {PROGRAM_P2, WORK, 14, 18}, {PROGRAM_P2, WORK, 24, 28}, {PROGRAM_P2, WORK, 36, 46},
    {PROGRAM_P2, WEEKEND, 16, 46},
    {PROGRAM_P3, WORK, 14, 38},
    {PROGRAM_P4, FRI, 26, 48}, {PROGRAM_P4, WEEKEND, 0, 48}, {PROGRAM_P4, MON, 0, 14},
};

void programs_clear(gw_program_t *gw)
{
    for (unsigned d = 0; d < 7; d++)
        for (unsigned i = 0; i < GW_PER_DAY; i++) {
            gw->day[d][i].minute = GW_NONE;
            gw->day[d][i].centi = 0;
        }
}

bool programs_empty(const gw_program_t *gw)
{
    for (unsigned d = 0; d < 7; d++)
        if (gw->day[d][0].minute != GW_NONE)
            return false;
    return true;
}

bool programs_sun(const uint8_t *settings, uint8_t program, uint8_t weekday, uint8_t half)
{
    if (program >= PROGRAM_U1 && program <= PROGRAM_U4) {
        const uint8_t *day = &settings[S_U1 + (program - PROGRAM_U1) * U_BYTES
                                       + weekday * U_DAY_BYTES];
        return (day[half / 8] >> (half % 8)) & 1u;
    }
    for (unsigned i = 0; i < sizeof fixed / sizeof fixed[0]; i++)
        if (fixed[i].program == program && (fixed[i].days >> weekday & 1u)
            && half >= fixed[i].from && half < fixed[i].to)
            return true;
    return false;
}

/* The sun or the moon, the period since the last turn between them. */
static program_now_t grid(const uint8_t *s, uint8_t program, uint8_t weekday, uint16_t minute)
{
    unsigned h = weekday * 48u + minute / 30u;
    const bool sun = programs_sun(s, program, weekday, (uint8_t)(minute / 30u));
    program_now_t now = {(int16_t)((sun ? s[S_SUN] : s[S_MOON]) * 50), 0};
    for (unsigned k = 0; k < WEEK_HALVES; k++) {
        const unsigned p = (h + WEEK_HALVES - 1) % WEEK_HALVES;
        if (programs_sun(s, program, (uint8_t)(p / 48), (uint8_t)(p % 48)) != sun) {
            now.since = (uint16_t)(h * 30u);
            return now;
        }
        h = p;
    }
    return now;  /* the same all week */
}

/* The gateway's last change at or before now, looking back through the week. */
static program_now_t gateway(const gw_program_t *gw, uint8_t weekday, uint16_t minute)
{
    program_now_t now = {SET_HOLD, HOLD_SINCE};
    for (unsigned back = 0; back <= 7; back++) {
        const unsigned d = (weekday + 7u - back % 7u) % 7u;
        for (int i = (int)GW_PER_DAY - 1; i >= 0; i--) {
            const gw_change_t *c = &gw->day[d][i];
            if (c->minute == GW_NONE || (back == 0 && c->minute > minute))
                continue;
            now.centi = c->centi;
            now.since = (uint16_t)(d * 1440u + c->minute);
            return now;
        }
    }
    return now;  /* empty: the set temperature holds */
}

program_now_t programs_now(const uint8_t *settings, const gw_program_t *gw, bool gw_runs,
                           uint8_t weekday, uint16_t minute)
{
    const uint8_t program = settings[S_PROGRAM];
    if (program == PROGRAM_Z || program == PROGRAM_T) {
        if (!gw_runs) {
            const program_now_t hold = {SET_HOLD, HOLD_SINCE};
            return hold;
        }
        return gateway(gw, weekday, minute);
    }
    return grid(settings, program, weekday, minute);
}
