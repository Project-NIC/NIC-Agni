#include "regulate.h"

#include "cells.h"
#include "events.h"
#include "../port/port.h"

#define DAY_S 86400u

/* The open window: a fall of 2 C in a minute stops the heating for 20 minutes, or until the room
 * is back where it was before the fall; the page's examples, their values open (PRINCIPLE.md, The
 * processor's day). */
#define WINDOW_FALL_CENTI 200
#define WINDOW_S (20u * 60u)
#define RING 6u  /* the last minute's readings, every 10 s */

static bool heating, off, window, lid;
static bool known = true;  /* the relay's state known: not after a cut pulse that would move it */
static bool cut;           /* the last pulse was cut */
static uint32_t pulsed;    /* the last pulse's time */
static uint32_t switched;  /* the last whole switching or test pulse, or the start */
static int16_t ring[RING];
static unsigned filled, at;
static uint32_t window_until;
static int16_t window_back;

/* A pulse, measured by the cells: a cut one toward the state the relay holds leaves it so, one
 * toward the other leaves it unknown. */
static bool pulse(bool on, uint32_t now)
{
    const bool whole = port_relay(on);

    cells_pulse(whole, port_pulse_mv(), now);
    cut = !whole;
    pulsed = now;
    if (whole) {
        heating = on;
        known = true;
    } else if (on != heating)
        known = false;
    return whole;
}

/* Empty cells: the relay reset while it still can, after a cut pulse once a minute until one is
 * whole; then the cells' event is written. */
static void reset_empty(uint32_t now)
{
    if (!(known && !heating) && (!cut || now - pulsed >= 60u))
        pulse(false, now);
    if (known && !heating)
        cells_relay_reset();
}

static bool spent(void)
{
    const enum cells_state c = cells_state();
    return c == CELLS_EMPTY || c == CELLS_BAD;
}

void regulate_start(uint32_t now)
{
    window = cut = false;
    lid = port_lid();
    filled = at = 0;
    switched = now;
    if (spent()) {  /* the relay was reset as the cover moved, or before the cells were empty */
        heating = false;
        known = true;
    } else {
        heating = true;  /* not known until the start's pulse is whole */
        known = false;
        pulse(false, now);
    }
    if (cells_state() == CELLS_EMPTY)
        reset_empty(now);
}

void regulate_lid(uint32_t now)
{
    lid = true;
    if (!(known && !heating))
        pulse(false, now);
}

void regulate_off(bool on)
{
    if (on != off)
        events_add(on ? EVENT_OUTPUT_OFF : EVENT_OUTPUT_ON);
    off = on;
}

void regulate_off_back(bool on) { off = on; }
bool regulate_is_off(void) { return off; }
bool regulate_window(void) { return window; }
bool regulate_heating(void) { return heating; }

static void watch_window(int16_t room, bool on, uint32_t now)
{
    const bool full = filled == RING;
    const int16_t minute_ago = ring[at];

    ring[at] = room;
    at = (at + 1) % RING;
    if (!full)
        filled++;
    if (!on)
        window = false;
    else if (window)
        window = now < window_until && room < window_back;
    else if (full && room <= minute_ago - WINDOW_FALL_CENTI) {
        window = true;
        window_until = now + WINDOW_S;
        window_back = minute_ago;
    }
}

void regulate_tick(int16_t room_centi, int16_t set_centi, int16_t frost_centi, uint8_t hyst,
                   bool may_switch, bool window_on, uint32_t now)
{
    const int16_t h = (int16_t)(hyst * 5);
    bool want = heating;

    if (spent()) {
        if (cells_state() == CELLS_EMPTY)
            reset_empty(now);
        return;
    }
    watch_window(room_centi, window_on, now);
    if (off)  /* by hand: against frost alone, where it is set */
        set_centi = frost_centi;
    if (!may_switch || set_centi == NO_FROST || window || lid)
        want = false;
    else if (heating && room_centi >= set_centi + h)
        want = false;
    else if (!heating && room_centi <= set_centi - h)
        want = true;
    if (want != heating) {
        if (pulse(want, now))
            switched = now;
        if (cells_state() == CELLS_EMPTY)
            reset_empty(now);
    }
}

void regulate_test(uint32_t now)
{
    if (spent() || now - switched < DAY_S)
        return;
    switched = now;
    pulse(heating, now);
    if (cells_state() == CELLS_EMPTY)
        reset_empty(now);
}
