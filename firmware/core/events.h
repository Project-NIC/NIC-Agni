/* The events' log: a record of 64 B an event, with its number, its time and a CRC-32 as the boot
 * log's, in a ring of 16 kB; given to the phone as plain text, an event a line in key=value
 * (PRINCIPLE.md, The cells, The flash; FRAMES.md, The events' log). */
#ifndef EVENTS_H
#define EVENTS_H

#include <stdbool.h>
#include <stdint.h>

#include "cells.h"

enum event {
    EVENT_LID, EVENT_OUTPUT_OFF, EVENT_OUTPUT_ON, EVENT_FUNCTION_BUTTON, EVENT_RIGHTS,
    EVENT_NETWORK, EVENT_CELLS_OWN, EVENT_CELLS_WEAK, EVENT_CELLS_EMPTY, EVENT_CELLS_BAD,
    EVENT_PULSE_CUT, EVENT_CLOCK_LOST, EVENT_RESET, EVENT_COUNT
};

#define EVENTS_BYTES 64u
#define EVENTS_SIZE 16384u

/* The ring's newest record found, the next place after it. */
void events_start(void);
void events_add(enum event e);
/* The rights (settings.h, enum rights) or the network now (enum network; none where it left). */
void events_add_value(enum event e, int32_t value);
/* The cells' own values when put in. */
void events_cells_own(const cells_own_t *own);
/* The cells weak, empty or bad, or a cut pulse, with the last dip. */
void events_cells_dip(enum event e, const cells_dip_t *dip);

/* The output off by hand holds through a restart until it is cancelled; a factory reset cancels
 * it. */
bool events_output_off(void);
/* The network the newest such event has the unit on (settings.h, enum network): none where it
 * left, after a factory reset, or with no such event. */
uint8_t events_network(void);
/* The cells' last state that holds, weak, empty or bad, and their own values, unless the lid was
 * opened since: else strong, and no values (rest_mv 0). */
enum cells_state events_cells_back(cells_own_t *own);

/* The records whose check holds, and one as its line of text, the oldest first, ended by a NUL
 * and no line feed: the line's length, or -1 where there is no such record. */
unsigned events_count(void);
int events_line(unsigned index, char *out, unsigned room);
/* The same record's time, UTC since 1970, and its event, for the menu; its word as in the text. */
bool events_get(unsigned index, uint32_t *utc, uint8_t *event);
const char *events_word(uint8_t event);

#endif
