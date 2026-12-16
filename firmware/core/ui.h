/* The display, the menu and the buttons with their rights (PRINCIPLE.md, The display, The
 * buttons). */
#ifndef UI_H
#define UI_H

#include <stdint.h>

void ui_start(void);
void ui_buttons(uint8_t pressed);
void ui_tick(void);
void ui_sleep(void);  /* the cells spent, or the cover off: the screen cleared, the unit asleep */
/* The gateway's Identify: the whole picture turned over every half second for the seconds given, 0
 * stops it; called with the core taken, the port then waking its main loop. */
void ui_identify(uint16_t seconds);
/* The main screen's texts as drawn, x, y, width and height each, for the test. */
unsigned ui_boxes(int16_t out[][4], unsigned room);

#endif
