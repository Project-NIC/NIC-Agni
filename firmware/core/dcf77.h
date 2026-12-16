/* The clock by DCF77, where its receiver is fitted and switched on (PRINCIPLE.md, The sensor). */
#ifndef DCF77_H
#define DCF77_H

#include <stdbool.h>
#include <stdint.h>

void dcf77_start(void);
void dcf77_tick(void);  /* every reading: the receiver woken or put to sleep */
void dcf77_stop(void);  /* asleep now: the cells spent */
/* From the port, as each edge of the receiver's T comes while it is woken: true as the carrier
 * drops, false as it rises again; ms as port_ms() gives it. */
void dcf77_edge(bool drop, uint32_t ms);
bool dcf77_on(void);

#endif
