/* The ten programs (PRINCIPLE.md, The settings): P1 to P4 fixed, U1 to U4 one's own, Z from the
 * Zigbee gateway, T from the Thread gateway. Z and T share one store, as one network runs at a
 * time; a change of network empties it. */
#ifndef PROGRAMS_H
#define PROGRAMS_H

#include <stdbool.h>
#include <stdint.h>

#define PROGRAMS 10u
enum program {
    PROGRAM_P1, PROGRAM_P2, PROGRAM_P3, PROGRAM_P4,
    PROGRAM_U1, PROGRAM_U2, PROGRAM_U3, PROGRAM_U4,
    PROGRAM_Z, PROGRAM_T
};

/* A change of the gateway's program, 4 B: its minute of the day and its temperature by 0.01 C;
 * up to 48 a day, a day's changes in time order, an unused place GW_NONE. */
#define GW_PER_DAY 48u
#define GW_NONE 0xFFFFu
typedef struct {
    uint16_t minute;
    int16_t centi;
} gw_change_t;
typedef struct gw_program {
    gw_change_t day[7][GW_PER_DAY];  /* from Monday; 1344 B, as PRINCIPLE.md has it */
} gw_program_t;

#define SET_HOLD INT16_MIN  /* the program changes nothing: the set temperature holds */

/* What the program running gives now: its temperature by 0.01 C, or SET_HOLD, and the minute of
 * the week its period began; the set temperature follows it when the period changes, so the
 * arrows and the gateway change it until the program next changes. */
typedef struct {
    int16_t centi;
    uint16_t since;
} program_now_t;

void programs_clear(gw_program_t *gw);
bool programs_empty(const gw_program_t *gw);
bool programs_sun(const uint8_t *settings, uint8_t program, uint8_t weekday, uint8_t half);
program_now_t programs_now(const uint8_t *settings, const gw_program_t *gw, bool gw_runs,
                           uint8_t weekday, uint16_t minute);

#endif
