/* The cells: the test at each start, their own values when put in, the reading every 10 s, their
 * states, the dips (PRINCIPLE.md, The cells). */
#ifndef CELLS_H
#define CELLS_H

#include <stdbool.h>
#include <stdint.h>

enum cells_state { CELLS_STRONG, CELLS_MEDIUM, CELLS_WEAK, CELLS_EMPTY, CELLS_BAD };

/* The cells' own values, from the start's test when they are put in; rest_mv 0 none yet. */
typedef struct {
    uint16_t rest_mv;  /* at rest */
    uint16_t coil_mv;  /* under the coil */
    uint16_t mohm;     /* their resistance, rough */
    int16_t centi;     /* the room's temperature, 0.01 C */
} cells_own_t;

/* A dip: the cells' fall under the coil and what they recovered to, kept in the RAM. */
typedef struct {
    uint32_t time;       /* seconds from 2000-01-01 00:00 UTC */
    uint16_t bottom_mv;  /* the lowest under the coil */
    uint16_t peak_mv;    /* what they recovered to */
    int16_t centi;       /* the room's temperature, 0.01 C */
} cells_dip_t;
#define CELLS_DIPS 32u

/* A start: the state and the own values taken back from the events' log, then the test, before
 * the relay is touched. True where empty or bad came back: the unit sleeps again at once. With
 * the USB cable in, no test, and weak, empty and bad do not hold, as in cells_cable(). */
bool cells_start(uint32_t now);
/* The cover taken off: weak, empty and bad no longer hold, and no pulse is judged. Put back: the
 * test again, at rest, then under the radio's load, the coil in the next pulse, and the cells' own
 * values anew, as the unit cannot tell whether the cells were changed. */
void cells_lid(bool off, uint32_t now);
/* The USB cable in: the divider reads USB's line, so the cells are not judged, weak, empty and bad
 * no longer hold, and no reading, test or pulse counts. Out: the test again where the cover is on;
 * where it is off, putting it back tests them. */
void cells_cable(bool in, uint32_t now);
/* The room's temperature, as last read: kept with the dips and the own values. */
void cells_room(int16_t centi);
/* The reading every 10 s, at rest. */
void cells_tick(void);
/* Every coil pulse: whole or cut at 1.8 V, the lowest under the coil. */
void cells_pulse(bool whole, uint16_t low_mv, uint32_t now);
/* The relay reset whole while the cells are empty or bad: their event is written, once. */
void cells_relay_reset(void);

enum cells_state cells_state(void);
bool cells_spent(void);  /* empty or bad, the relay reset whole: the unit sleeps */
uint16_t cells_rest_mv(void);
int16_t cells_headroom_mv(void);  /* under the coil at the last pulse, less 2.1 V; 0 none yet */
cells_own_t cells_own(void);
unsigned cells_dips(cells_dip_t out[CELLS_DIPS]);  /* the kept dips, the oldest first */

#endif
