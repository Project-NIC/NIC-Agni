/* The radio's side of the WBA5MMG's port, for port.c: the WB5MMG's calls, the clocks and the
 * sleep that ST's link layer shares with the port, and the flash's windows. */
#ifndef RADIO_H
#define RADIO_H

#include <stdbool.h>
#include <stdint.h>

void radio_clocks(void);       /* the 32 MHz crystal and ST's clock manager */
void radio_start(void);
void radio_poll(void);         /* the radio's work, from the main loop */
uint32_t radio_due(uint32_t now);  /* ms until the radio's next work of its own */
bool radio_busy(void);         /* the radio wants the processor awake */
bool radio_may_stop(void);     /* the link layer allows Stop 1 */
void radio_sleep(bool stop);   /* before the WFI, the interrupts off */
void radio_wake(bool stop);    /* after it, the interrupts still off */
void radio_clock_back(void);   /* after Stop, the interrupts on: the crystal back */
void radio_tone(bool on);      /* a carrier sent, for the cells' test under the radio's load */
void radio_listen_end(void);   /* a listener's advertisement waited out and stopped */
void radio_window(uint32_t us);  /* a time of us microseconds clear of the radio, waited for */
bool radio_window_open(void);  /* that time not yet past */
void radio_window_end(void);   /* that time given back */

#endif
