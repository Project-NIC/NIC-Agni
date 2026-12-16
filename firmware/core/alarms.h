/* Two alarms on the piezo, each with its days and time, ringing 10 minutes at most. */
#ifndef ALARMS_H
#define ALARMS_H

#include <stdbool.h>

void alarms_start(void);
void alarms_due(void);    /* the clock's alarm A */
void alarms_tick(void);   /* every reading: a minute missed, the end of the ring, a new plan */
bool alarms_ringing(void);
void alarms_stop(void);   /* a button pressed, or the cells spent */

#endif
