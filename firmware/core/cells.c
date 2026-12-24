/* The cells (PRINCIPLE.md, The cells). The pulse's cut at 1.8 V is the port's, which samples the
 * cells through it; the core hears of it as a pulse that is not whole. */
#include "cells.h"

#include "events.h"
#include "../port/port.h"

/* Empty at 2.1 V under the coil's load: below it the coil loses its margin. */
#define EMPTY_MV 2100u

/* The loads of the start's test: the radio sending, some 21 mA from the cells (nRF54LM20A v1.0,
 * 11.2.1.6 and 11.2.1.4, through the converter at some 85 %, from 2.4 V); the coil, 22 ohm (TE
 * PE014F02, coil F02), with the bridge, 1.05 ohm (TI DRV8210, SLVSFY8B), its current from the
 * voltage under it. */
#define RADIO_MA 21u
#define COIL_MOHM 23050u

/* The values, one table for every kind of cell; all open, from the first units' dips: their
 * figures here only let the logic run. */
#define MEDIUM_PCT 50u        /* open: of the headroom the cells had when put in */
#define WEAK_PCT 20u          /* open */
#define LEAST_MV 200u         /* open: the least headroom, weak whatever their share */
#define MOST_MOHM 2000u       /* open: fresh cells 0.05-0.6 ohm, poor ones several */

static enum cells_state state;
static bool written;         /* empty or bad, the relay reset: their event written */
static bool cable, lid_off;  /* the USB cable in; the cover off */
static uint16_t rest_mv, radio_mv;
static bool testing;      /* the test awaits its coil pulse */
static int16_t room;      /* the last room's temperature */
static cells_own_t own;

static bool following;    /* a dip followed after a pulse */
static cells_dip_t dip;
static cells_dip_t dips[CELLS_DIPS];
static unsigned kept, next;

/* Strong and medium follow the headroom up and down; weak, empty and bad hold. */
static void become(enum cells_state s)
{
    if (s == state || (state >= CELLS_WEAK && s < state))
        return;
    state = s;
    if (s == CELLS_WEAK)
        events_cells_dip(EVENT_CELLS_WEAK, &dip);
}

static void keep(void)
{
    following = false;
    dips[next] = dip;
    next = (next + 1) % CELLS_DIPS;
    if (kept < CELLS_DIPS)
        kept++;
}

static void test(uint32_t now)
{
    rest_mv = port_cells_mv();
    radio_mv = port_cells_radio_mv();
    dip = (cells_dip_t){now, radio_mv, rest_mv, room};
    testing = radio_mv > EMPTY_MV;
    if (!testing)
        become(CELLS_BAD);
}

bool cells_start(uint32_t now)
{
    const enum cells_state back = events_cells_back(&own);

    state = CELLS_STRONG;
    written = testing = following = lid_off = false;
    kept = next = 0;
    cable = port_cable();
    if (cable) {  /* the unit runs from USB: the test once the cable is out */
        state = back >= CELLS_WEAK ? CELLS_STRONG : back;
        return false;
    }
    if (back == CELLS_EMPTY || back == CELLS_BAD) {  /* written once the relay was reset */
        state = back;
        written = true;
        return true;
    }
    state = back;
    test(now);
    return false;
}

static void free_states(void)
{
    if (state >= CELLS_WEAK)
        state = CELLS_STRONG;
    written = testing = false;
}

void cells_lid(bool off, uint32_t now)
{
    lid_off = off;
    if (off) {
        free_states();
        return;
    }
    own = (cells_own_t){0, 0, 0, 0};  /* the cells may be others: their own values anew */
    if (!cable)
        test(now);
}

void cells_cable(bool in, uint32_t now)
{
    cable = in;
    if (in) {
        free_states();
        following = false;
    } else if (!lid_off)
        test(now);
}

void cells_room(int16_t centi) { room = centi; }

void cells_tick(void)
{
    if (cable)
        return;  /* USB's line, not the cells' */
    rest_mv = port_cells_mv();
    if (!following)
        return;
    if (rest_mv > dip.peak_mv)  /* still recovering */
        dip.peak_mv = rest_mv;
    else                        /* it holds, or falls only slowly */
        keep();
}

void cells_pulse(bool whole, uint16_t low_mv, uint32_t now)
{
    if (cable || lid_off)  /* USB's line; cells that may be changed by the time they are judged */
        return;
    if (following)
        keep();
    if (state >= CELLS_EMPTY)  /* the resets that follow: the dip that found them stays */
        return;
    dip = (cells_dip_t){now, low_mv, low_mv, room};
    if (!whole) {
        testing = false;
        events_cells_dip(EVENT_PULSE_CUT, &dip);
        become(CELLS_EMPTY);
        return;
    }
    if (low_mv < EMPTY_MV) {
        testing = false;
        become(CELLS_EMPTY);
        return;
    }
    following = true;
    if (testing) {  /* the resistance from the radio's dip and the coil's */
        const uint32_t coil_ma = (uint32_t)low_mv * 1000u / COIL_MOHM;
        const uint32_t mohm = coil_ma > RADIO_MA && radio_mv > low_mv
            ? (uint32_t)(radio_mv - low_mv) * 1000u / (coil_ma - RADIO_MA) : 0;
        testing = false;
        if (mohm > MOST_MOHM) {
            become(CELLS_BAD);
            return;
        }
        if (own.rest_mv == 0) {  /* new cells: their own values */
            own = (cells_own_t){rest_mv, low_mv, (uint16_t)mohm, room};
            events_cells_own(&own);
        }
    }
    if (own.rest_mv == 0)
        return;
    const uint32_t h = low_mv - EMPTY_MV;
    const uint32_t h_own = own.coil_mv > EMPTY_MV ? own.coil_mv - EMPTY_MV : 0;
    if (h < LEAST_MV || h * 100u < WEAK_PCT * h_own)
        become(CELLS_WEAK);
    else
        become(h * 100u < MEDIUM_PCT * h_own ? CELLS_MEDIUM : CELLS_STRONG);
}

void cells_relay_reset(void)
{
    if (state >= CELLS_EMPTY && !written) {
        written = true;
        events_cells_dip(state == CELLS_EMPTY ? EVENT_CELLS_EMPTY : EVENT_CELLS_BAD, &dip);
    }
}

enum cells_state cells_state(void) { return state; }
bool cells_spent(void) { return state >= CELLS_EMPTY && written; }
uint16_t cells_rest_mv(void) { return rest_mv; }
int16_t cells_headroom_mv(void) { return dip.bottom_mv ? (int16_t)(dip.bottom_mv - EMPTY_MV) : 0; }
cells_own_t cells_own(void) { return own; }

unsigned cells_dips(cells_dip_t out[CELLS_DIPS])
{
    for (unsigned i = 0; i < kept; i++)
        out[i] = dips[(next + CELLS_DIPS - kept + i) % CELLS_DIPS];
    return kept;
}
