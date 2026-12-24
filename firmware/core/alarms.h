/* Two alarms on the piezo, each with its days and time, ringing 10 minutes at most, and the
 * snooze. */
#ifndef ALARMS_H
#define ALARMS_H

#include <stdbool.h>

void alarms_start(void);
void alarms_due(void);     /* the port's wake at the minute asked for */
void alarms_tick(void);    /* every reading: a minute missed, the end of the ring, a new plan */
bool alarms_ringing(void);
bool alarms_snooze(void);  /* a press: silenced, true if it rings again after the snooze */
void alarms_stop(void);    /* a button held, the snooze off, or the cells spent: no snooze */

#endif
