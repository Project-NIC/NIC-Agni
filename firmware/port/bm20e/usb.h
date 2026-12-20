/* The BM20E's USB cable (usb.c), for port.c and window.c: Zephyr's device stack with one CDC ACM
 * port, enabled while the cable is in, which carries the phone's frames as Bluetooth does
 * (FRAMES.md, Over the cable). */

#ifndef USB_H
#define USB_H

#include <stdbool.h>
#include <stdint.h>

void usb_start(void);             /* the stack started: the cable known from here on */
bool usb_wait(uint32_t ms);       /* the stack's first word of the cable waited for: it is in */
bool usb_cable(void);             /* the cable in, as the stack last told */
void usb_events(void);            /* from the main loop: the frames received, the port's room */
bool usb_frame(const uint8_t *frame, unsigned n);  /* sent; false where the port's queue is full */

#endif
