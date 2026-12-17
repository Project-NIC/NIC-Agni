/* The ten programs (PRINCIPLE.md, The settings): P1 to P4 fixed, P5 to P8 one's own, Z from the
 * Zigbee gateway, T from the Thread gateway. Every program is a week of changes in one record. Z
 * and T share one store, as one network runs at a time; a change of network empties it. */
#ifndef PROGRAMS_H
#define PROGRAMS_H

#include <stdbool.h>
#include <stdint.h>

#define PROGRAMS 10u
enum program {
    PROGRAM_P1, PROGRAM_P2, PROGRAM_P3, PROGRAM_P4,
    PROGRAM_P5, PROGRAM_P6, PROGRAM_P7, PROGRAM_P8,
    PROGRAM_Z, PROGRAM_T
};

/* A change, 4 B: its minute of the day and what it sets, a temperature by 0.01 C or the sun's or
 * the moon's; up to 48 a day, an unused place CHANGE_NONE. P1 to P8 set the sun or the moon on
 * half hours, P5 to P8 at most 8 times a day; Z and T set temperatures to the minute. */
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
/* P1 to P8 as the table: P1 to P4 from their hours, P5 to P8 from the settings. */
void programs_table(const uint8_t *settings, uint8_t program, program_t *p);
/* P5 to P8 in the settings: as they come; the first byte that does not hold, or -1; and a
 * table's first 8 places of each day put in, in time order, of two at one time the later place. */
void programs_own_defaults(uint8_t *settings);
int programs_own_check(const uint8_t *settings);
void programs_own_put(uint8_t *settings, uint8_t program, const program_t *p);
/* Whether the sun holds from a half hour of a day: the last change at or before it, back through
 * the week; the moon in an empty table. */
bool programs_sun(const program_t *p, uint8_t weekday, uint8_t half);
program_now_t programs_now(const uint8_t *settings, const program_t *gw, bool gw_runs,
                           uint8_t weekday, uint16_t minute);

#endif
