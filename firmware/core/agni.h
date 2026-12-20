/* NIC-Agni, the core: the thermostat's logic, the same on every module (PRINCIPLE.md). It knows no
 * module and no radio stack; the port (port/port.h) gives it the clock, the pins, the sensors, the
 * flash and the radio, and calls agni_wake() at each wake. */
#ifndef AGNI_H
#define AGNI_H

#include <stdbool.h>
#include <stdint.h>

/* Why the port woke the core. */
typedef enum {
    AGNI_START,   /* power on, a reset or a change of cells */
    AGNI_TICK,    /* the clock's wake, every AGNI_TICK_S */
    AGNI_BUTTON,  /* a button's line */
    AGNI_LID,     /* the lid switch */
    AGNI_ALARM,   /* the clock's alarm A: an alarm's minute */
    AGNI_PHONE,   /* a frame came in the phone's window: the port hands it to frames_received() */
    AGNI_NETWORK, /* the gateway wrote, over Zigbee or Thread */
    AGNI_CABLE    /* the USB cable came or went: port_cable() */
} agni_wake_t;

#define AGNI_FIRMWARE {0, 3, 0}  /* the firmware's version, as the project's */
#define AGNI_TICK_S 10u  /* a reading every 10 s, fixed (PRINCIPLE.md, The settings) */

void agni_wake(agni_wake_t why);
int16_t agni_set(void);  /* the set temperature, 0.01 C, a raise in it */
bool agni_room(int16_t *centi);  /* the room's, 0.01 C; false where the sensor failed: E1 */
bool agni_humidity(uint8_t *percent);  /* the room's, whole %; false where the sensor failed */
uint16_t agni_rh_centi(void);         /* the room's humidity, 0.01 %, as last read */
void agni_set_by_gateway(int16_t centi);  /* in Z or T, until it next changes */

/* What the buttons do outside the menu: the set temperature by the arrows until the program next
 * changes; the function button's raise, by the set amount for the set hours, every press kept in
 * the events. The gateway's hold keeps the set temperature as it is for the same hours, or ends
 * either. */
void agni_step(int dir);  /* by 0.5 C up (1) or down (-1), within the buttons' rights */
void agni_raise(void);
void agni_hold(bool on);
bool agni_raised(void);
/* A holiday from today: its days and its temperature, by 0.5 C, kept, the day it ends worked out
 * and the mode set. False while the clock is lost or the settings refuse it. */
bool agni_holiday(uint8_t days, uint8_t temp);
const struct program_table *agni_gateway(void);  /* Z or T, for their lists */

/* What the phone's frames read and write (FRAMES.md). */
#define AGNI_STATE_SIZE 17u
void agni_state(uint8_t out[AGNI_STATE_SIZE]);
const uint8_t *agni_settings(void);
bool agni_settings_write(const uint8_t *s);  /* false where a byte is out of its range */
const uint8_t *agni_key(void);
const uint8_t *agni_salt(void);
void agni_password(const uint8_t key[32], const uint8_t salt[16]);
/* The program, the settings and the password cleared, the unit off its network and the network's
 * data cleared; the settings as they come; what the port found stays, and the clock. */
void agni_factory_reset(void);
/* The same on a port that sleeps with the front off without the core, called at its start where
 * the reset button was held its 5 s: from the flash alone, no reading and no pulse; the port
 * sleeps again after it. */
void agni_reset_asleep(void);
/* What the port found, kept in the flash with the settings and written only when it changes:
 * FITTED_FUNCTION and FITTED_DCF77 with FOUND_DROP_HIGH (port.h). */
uint8_t agni_found(void);
void agni_find(uint8_t found);

#endif
