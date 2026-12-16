/* The radio's side of the WB5MMG's port, for port.c. */
#ifndef RADIO_H
#define RADIO_H

#include <stdbool.h>
#include <stdint.h>

void radio_start(void);
void radio_poll(void);       /* the radio's work, from the main loop */
void radio_events(void);     /* the same without the unit's asking its parent: the front off */
uint32_t radio_due(uint32_t now);  /* ms until the radio's next work of its own */
bool radio_busy(void);       /* the radio's core wants the processor awake */
void radio_tone(bool on);    /* a carrier sent, for the cells' test under the radio's load */
void radio_listen_end(void); /* a listener's advertisement waited out and stopped */
void radio_erase(bool on);   /* an erase of the flash coming, the radio's core told */

#endif
