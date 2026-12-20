/* What a module gives the core. Two ports: host (the computer, for the tests) and bm20e (Fanstel
 * BM20E, Nordic nRF54LM20A, nRF Connect SDK). The port owns the main loop: it sleeps, wakes, and
 * calls agni_wake() with the reason. */
#ifndef PORT_H
#define PORT_H

#include <stdbool.h>
#include <stdint.h>

#include "../core/net.h"

/* The clock: seconds from 2000-01-01 00:00 UTC. */
uint32_t port_clock(void);
bool port_clock_kept(void);  /* the clock ran through the start: a mark kept with it */
void port_clock_set(uint32_t utc);
void port_alarm(uint32_t utc);  /* the clock's alarm A at an alarm's minute; 0 none */

/* The sensors, powered from a pin for each reading. */
bool port_sht45(int16_t *centi_c, uint16_t *centi_rh);
bool port_opt3001(uint16_t *lux);

/* The cells through their divider, 256 samples, in mV at the cells: at rest; under the radio's
 * load, sending, for the test at a start. */
uint16_t port_cells_mv(void);
uint16_t port_cells_radio_mv(void);

/* The relay's coil through its bridge, fed from the cells; false where the pulse was cut, at
 * 1.8 V by the ADC's analog watchdog. The cells' lowest through the last pulse, in mV. */
bool port_relay(bool on);
uint16_t port_pulse_mv(void);

/* From the next sleep on, the deepest sleep, woken by the lid switch alone: no readings, no radio,
 * the display off until it is written again; with the USB cable in the port stays awake for the
 * cable's window and the reset button, and sleeps once the cable is out. */
void port_sleep_lid(void);

/* The USB cable, known by its 5 V: true while it is in. The core is woken with AGNI_CABLE as it
 * comes and goes; while it is in, the phone's window is on it (frames_cable()) and the cells are
 * not judged. A port starts the core with the front off only with the cable in. */
bool port_cable(void);

/* The buttons, a bit each, 1 pressed, the reset button behind the cells' cover among them; the lid
 * switch, true while the front is off. */
enum { BUTTON_UP = 1, BUTTON_DOWN = 2, BUTTON_OK = 4, BUTTON_ESC = 8, BUTTON_MENU = 16,
       BUTTON_FUNCTION = 32, BUTTON_RESET = 64 };
uint8_t port_buttons(void);
bool port_lid(void);

/* What is fitted: the light and the light sensor found at each start; the function button by its
 * first press and DCF77 by its pulses, kept through agni_find() with DCF77's drop as T's level.
 * FITTED_THREAD is given by a port whose version carries Thread with Matter, never found. */
enum { FITTED_LIGHT = 1, FITTED_LIGHT_SENSOR = 2, FITTED_FUNCTION = 4, FITTED_DCF77 = 8,
       FITTED_THREAD = 16, FOUND_DROP_HIGH = 128 };
uint8_t port_fitted(void);

/* DCF77's receiver woken by its PON low, or put to sleep; while it is woken the port calls
 * dcf77_edge() at each edge of its T, a wake line. */
void port_dcf77(bool on);

/* The display: whole lines of the memory LCD, 240 lines of 300 dots from the top, 38 B a line,
 * the leftmost dot in the highest bit of its first byte, the last 4 bits unused; 1 black, which the
 * panel takes as 0 (TQ3C-8EAF0-E1YCA08-00, 9-1). */
void port_lcd(uint16_t first, uint16_t count, const uint8_t *lines);

/* Milliseconds from the start, for the buttons' holds, the menu and the blink; the core woken with
 * AGNI_BUTTON once, so many ms on (0: no such wake). */
uint32_t port_ms(void);
void port_wake_in(uint32_t ms);

/* The front light, 0 to 100 %. The piezo: one of the eight sounds, 0 to 7, its pattern of tones
 * played by the port; the volume, 1 to 4 by the duty, 5 rising from 1 to 4 within a minute, 0
 * silent; and the front light while it sounds: 0 dark, 1 blinking and 2 lit, both at
 * PORT_RING_LIGHT %, PORT_LIGHT_CAPPED port_light's but PORT_RING_LIGHT % at most, so that the
 * piezo and the light at its full never draw at once; port_light's own comes back when the piezo
 * is silenced. */
#define PORT_RING_LIGHT 10u
#define PORT_LIGHT_CAPPED 3u
void port_light(uint8_t percent);
void port_piezo(uint8_t sound, uint8_t volume, uint8_t light);

/* The flash, by region; where a region lies is the port's. */
typedef enum {
    REGION_GATEWAY, REGION_SETTINGS, REGION_EVENTS, REGION_BOOTLOG,
    REGION_NETWORK  /* the network stack's own data, the port's alone */
} port_region_t;
bool port_flash_read(port_region_t r, uint32_t at, void *buf, uint32_t len);
bool port_flash_write(port_region_t r, uint32_t at, const void *buf, uint32_t len);
bool port_flash_erase(port_region_t r, uint32_t page);

/* The radio: the phone's window over Bluetooth, and the gateway's network. A frame of at most
 * 20 B notified, or sent on the cable while it is in; false where the port's queue is full: it
 * calls frames_ready() when it has room again, and frames_closed() when the page disconnects
 * from Bluetooth. */
void port_window(bool open);
bool port_frame(const uint8_t *frame, unsigned n);
void port_report(net_item_t item, int32_t value);
/* A Bluetooth listener's advertisement (net.c): n bytes of advertising data, at most 31, sent not
 * connectable under the unit's own address some three times within a quarter of a second; left
 * out while the phone's window is open. */
void port_advertise(const uint8_t *ad, unsigned n);
bool port_network_joined(void);
void port_network_join(void);  /* the menu's joining: the stack looks for a network to join */
/* Off the network for good: the stack leaves it, telling its parent where it can, and clears what
 * it kept of it; nothing where none is kept. The port does the same by itself at a start that
 * finds a network kept while the settings name none or another. */
void port_network_leave(void);
/* The network's setup code, where it has one: Matter's QR code's text and its manual pairing code
 * of 11 digits; false on Zigbee and with no network. */
bool port_network_code(const char **qr, const char **manual);
/* The network stack's data kept in the flash, where it changed: called with Z's copy (net_keep). */
void port_network_keep(void);

/* Random bytes, from the processor's generator; the loader, which restarts the unit. */
void port_random(uint8_t *out, unsigned n);
void port_loader(void);

#endif
