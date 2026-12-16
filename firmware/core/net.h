/* The network as the core sees it: items, never Zigbee's or Matter's own numbers. The port
 * translates them: on Zigbee into the ZCL's clusters, on Thread into Matter's. One network at a
 * time; Bluetooth beside it serves only the phone's window. The gateway's program, Z, lives here,
 * in RAM, with its copy of the day in the flash (PRINCIPLE.md, The settings, The flash). */
#ifndef NET_H
#define NET_H

#include <stdbool.h>
#include <stdint.h>

#include "programs.h"

/* What the unit reports, and what the gateway may write (PRINCIPLE.md, The settings, the column
 * "from the gateway"); temperatures by 0.01 C, as the ZCL has them. */
typedef enum {
    NET_ROOM,         /* reported: the room's temperature; NET_NONE where the sensor failed */
    NET_HUMIDITY,     /* reported: 0.01 %; NET_NONE where the sensor failed */
    NET_HEATING,      /* reported: 1 while it heats, or cools */
    NET_CELLS,        /* reported: their state, cells.h */
    NET_CELLS_MV,     /* reported: their voltage at rest */
    NET_SET,          /* the set temperature: written only while Z is the program */
    NET_SCHEDULE,     /* 1 Z runs with its schedule, 0 it holds; reported 1 only while Z runs */
    NET_MODE, NET_PROGRAM, NET_SNOWFLAKE, NET_HYSTERESIS, NET_LOWEST, NET_HIGHEST,
    NET_RIGHTS, NET_UNITS, NET_ZONE, NET_SUMMER, NET_OPEN_WINDOW, NET_OUTPUT,
    NET_TIME,         /* written: seconds from 2000-01-01 00:00 UTC */
    NET_IDENTIFY,     /* written: the seconds the display blinks to be found, 0 stops it */
    NET_ITEMS
} net_item_t;
#define NET_NONE INT32_MIN  /* a value the unit has not */

void net_start(void);     /* Z read back from its copy, or empty where the copy is broken */
void net_tick(void);      /* every reading: the values reported as they change; Z's copy */
void net_clear(void);     /* a factory reset, a change of network: Z empty, its copy erased */
void net_keep(void);      /* Z's copy now, where Z changed since the last */
const gw_program_t *net_z(void);
bool net_z_runs(void);

/* Called by the port when the gateway writes; false where the item may not be written or the
 * value is out of its range, so that the port refuses it. */
bool net_write(net_item_t item, int32_t value);
/* A schedule received for the days (bit 0 Monday): up to 48 changes a day, in time order; it is
 * only stored, and changes no program. */
bool net_schedule(uint8_t days, uint8_t n, const gw_change_t *changes);
void net_schedule_clear(void);

#endif
