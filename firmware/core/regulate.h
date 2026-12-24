/* The heating: the room against the set temperature with the hysteresis, the relay's pulses, the
 * output off by hand, the open window, the daily test pulse (PRINCIPLE.md, The settings, The
 * processor's day, The relay, The cells). */
#ifndef REGULATE_H
#define REGULATE_H

#include <stdbool.h>
#include <stdint.h>

/* Every start resets the relay first, but where the log holds the cells empty or bad, as the relay
 * was reset before that was written; so does the cover put back, as the cells' test repeats. */
void regulate_start(uint32_t now);
/* The cells empty or bad: the relay reset while it still can, after a cut pulse once a minute until
 * one is whole; then their event is written and the unit may sleep. */
void regulate_spent(uint32_t now);
/* The cover taken off: the relay reset while the cells are still in, and off until it is back; the
 * same before the loader, off until the next start. False where the pulse was cut. */
bool regulate_lid(uint32_t now);
/* The hysteresis is even about the set temperature, by 0.1 C: the heating starts at the set
 * temperature less it or below, stops at the set temperature plus it or above. may_switch is
 * false for a thermometer; window_on where the open window is switched on. */
#define NO_FROST INT16_MIN  /* the output off by hand heats for nothing */
void regulate_tick(int16_t room_centi, int16_t set_centi, int16_t frost_centi, uint8_t hyst,
                   bool may_switch, bool window_on, uint32_t now);
/* The output off by hand: by a hold of 10 s, cancelled from the phone or by another hold. */
void regulate_off(bool off);
/* The same taken back from the events' log at a start, without a new event. */
void regulate_off_back(bool off);
bool regulate_is_off(void);
bool regulate_window(void);  /* the window found open: the heating stopped for a while */
/* The test pulse: the way the relay stands, where it has not switched for 24 hours, and again
 * every 24 hours while nothing switches; a cut one leaves it as it was. */
void regulate_test(uint32_t now);
bool regulate_heating(void);

#endif
