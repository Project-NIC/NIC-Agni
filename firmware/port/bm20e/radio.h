/* The radio's side of the BM20E's port, for port.c: the phone's window (window.c), the same in both
 * programs, and each program's radio, Zigbee's (radio.c) or Thread's with Matter
 * (radio_matter.cpp). The stacks run in Zephyr's threads of their own, and Zephyr shares the sleep
 * and the flash with them: the port asks for no window. The core is one thread's at a time: the
 * main loop holds it while it works and lets it go while it naps; the stack's thread takes it for
 * a gateway's write. */

#ifndef RADIO_H
#define RADIO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct bt_data;

void radio_start(void);
void radio_poll(void);             /* the radio's work, from the main loop */
uint32_t radio_due(uint32_t now);  /* ms until the radio's next work of its own */
void radio_tone(bool on);          /* a carrier sent, for the cells' test under the radio's load */
void radio_core(bool held);        /* window.c: the core held by the main loop, or let go */
void port_kick(void);              /* in port.c: the main loop woken for the radio's work */

/* This program's stack and its network: not yet known or being left; none kept; one kept. The
 * main loop leaves a kept network the settings no longer name, and waits with the other program
 * until none is kept (port.c, programs_check). */
enum radio_net { RADIO_NET_WAIT, RADIO_NET_NONE, RADIO_NET_KEPT };
enum radio_net radio_net(void);

/* window.c, from the radio: Bluetooth's host up, and the host's events from the main loop */
void window_start(void);
void window_events(void);

/* the radio's, from window.c: the window's advertising on or off, either asked again harmlessly */
void radio_advertise(bool on, const struct bt_data *ad, size_t n);
bool radio_own_links(void);  /* the stack's own links may come beside the page's: Matter's */
/* a Bluetooth listener's advertisement started, n bytes of advertising data, or with none the
 * one going stopped; and the one going waited out and stopped, before System OFF */
void radio_listener(const uint8_t *ad, unsigned n);
void radio_listen_end(void);

#ifdef __cplusplus
}
#endif

#endif
