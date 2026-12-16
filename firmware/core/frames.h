/* The phone's frames: one transfer, a frame of at most 20 B with the operation, the item and the
 * part in its header; each write signed (FRAMES.md). */
#ifndef FRAMES_H
#define FRAMES_H

#include <stdbool.h>
#include <stdint.h>

#define FRAME_SIZE 20u

void frames_open(void);  /* the window opened by a hold at the unit */
void frames_received(const uint8_t *frame, unsigned n);
void frames_ready(void);   /* the port's queue has room again: the read goes on */
void frames_closed(void);  /* the page disconnected: the window ends */
void frames_tick(void);    /* the window ends 2 min after the last frame, 10 min at most */
bool frames_window(void);   /* the window is open */
uint16_t frames_locked(void);  /* the seconds the window stays locked; 0 not locked */

#endif
