/* The programs (PRINCIPLE.md, The settings): P1 to P8 are days, P1 to P4 fixed and P5 to P8 one's
 * own, and the week names one of them for each of its days; Z from the Zigbee gateway and T from
 * the Thread gateway are weeks. Whatever runs, runs as one record, a week of changes. Z and T
 * share one store, as one network runs at a time; a change of network empties it. */
#ifndef PROGRAMS_H
#define PROGRAMS_H

#include <stdbool.h>
#include <stdint.h>

#define PROGRAMS 8u
enum program {
    PROGRAM_P1, PROGRAM_P2, PROGRAM_P3, PROGRAM_P4,
    PROGRAM_P5, PROGRAM_P6, PROGRAM_P7, PROGRAM_P8
};

/* A change, 4 B: its minute of the day and what it sets, a temperature by 0.01 C or the sun's or
 * the moon's; up to 48 a day, an unused place CHANGE_NONE. P1 to P8 set the sun or the moon on
 * half hours, at most 8 times a day; Z and T set temperatures to the minute. */
#define PER_DAY 48u
#define OWN_PER_DAY 8u
#define CHANGE_NONE 0xFFFFu
#define VALUE_SUN 0x7FFE
#define VALUE_MOON 0x7FFF
typedef struct {
    uint16_t minute;
    int16_t value;
} change_t;
typedef struct program_table {
    change_t day[7][PER_DAY];  /* from Monday; 1344 B, as PRINCIPLE.md has it */
} program_t;

#define SET_HOLD INT16_MIN  /* the program changes nothing: the set temperature holds */

/* What the program running gives now: its temperature by 0.01 C, or SET_HOLD, and the minute of
 * the week its change came; the set temperature follows it when the change is a new one, so the
 * arrows and the gateway change it until the program next changes. */
typedef struct {
    int16_t centi;
    uint16_t since;
} program_now_t;

void programs_clear(program_t *p);
bool programs_empty(const program_t *p);
/* A day's program in its 8 places: P1 to P4 from their hours, P5 to P8 from the settings. */
void programs_day(const uint8_t *settings, uint8_t program, change_t day[OWN_PER_DAY]);
/* The week as the record: each day's program put on its day. */
void programs_week(const uint8_t *settings, program_t *p);
/* P5 to P8 in the settings: as they come; the first byte that does not hold, or -1; and a day's
 * 8 places put in, in time order, of two at one time the later place. */
void programs_own_defaults(uint8_t *settings);
int programs_own_check(const uint8_t *settings);
void programs_own_put(uint8_t *settings, uint8_t program, const change_t day[OWN_PER_DAY]);
/* A place of P5 to P8 as it lies, read and written while the program is being changed. */
change_t programs_own_at(const uint8_t *settings, uint8_t program, unsigned i);
void programs_own_set(uint8_t *settings, uint8_t program, unsigned i, change_t c);
/* Whether the sun holds from a half hour of a day: the last change at or before it, back through
 * the week; the moon in an empty table. */
bool programs_sun(const program_t *p, uint8_t weekday, uint8_t half);
program_now_t programs_now(const uint8_t *settings, const program_t *gw, bool gw_runs,
                           uint8_t weekday, uint16_t minute);

#endif
