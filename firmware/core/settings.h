/* The settings: 182 B, a byte each and the programs P5 to P8, the same bytes in the flash
 * (FRAMES.md, The settings). */
#ifndef SETTINGS_H
#define SETTINGS_H

#include <stdbool.h>
#include <stdint.h>

#define SETTINGS_SIZE 182u
#define SETTINGS_LAYOUT 6u

/* The byte of each setting, in the order of FRAMES.md; tests/check_layout.py holds them to it. */
enum settings_byte {
    S_LAYOUT = 0, S_MODE = 1, S_SUN = 2, S_MOON = 3, S_SNOW = 4, S_HYST = 5, S_OFFSET = 6,
    S_LOWEST = 7, S_HIGHEST = 8, S_RIGHTS = 9, S_SHOWN = 10, S_UNITS = 11, S_HOURS = 12,
    S_ZONE = 13, S_SUMMER = 14, S_LIGHT = 15, S_BRIGHT = 16, S_DYNAMIC = 17, S_THRESHOLD = 18,
    S_LIGHT_S = 19, S_BLINK = 20, S_WINDOW = 21, S_FUNCTION = 22, S_OUTPUT = 23, S_NETWORK = 24,
    S_DCF77 = 25, S_ALARM1 = 26, S_ALARM1_DAYS = 27, S_ALARM1_HOUR = 28, S_ALARM1_MIN = 29,
    S_ALARM2 = 30, S_ALARM2_DAYS = 31, S_ALARM2_HOUR = 32, S_ALARM2_MIN = 33, S_SOUND = 34,
    S_VOLUME = 35, S_PROGRAM = 36, S_WHEN_OFF = 37, S_WEEK = 38, S_HOLIDAY_DAYS = 45,
    S_HOLIDAY_TEMP = 46, S_HOLIDAY_YEAR = 47, S_HOLIDAY_MONTH = 48, S_HOLIDAY_DAY = 49,
    S_RAISE_HOURS = 50, S_RAISE = 51, S_P5 = 52, S_RING_LIGHT = 180, S_SNOOZE = 181
};

#define OWN_BYTES 32u  /* one of P5 to P8: 8 changes of 4 B (programs.h) */

/* MODE_HOLIDAY holds the holiday's temperature until the day S_HOLIDAY_YEAR to S_HOLIDAY_DAY
 * begins, then the program runs again. */
enum mode {
    MODE_PROGRAM = 0, MODE_SUN = 1, MODE_MOON = 2, MODE_SNOWFLAKE = 3, MODE_HOLIDAY = 4
};
/* What runs in the program's mode, S_PROGRAM: the week of P1 to P8, or the gateway's. */
enum runs { RUNS_WEEK = 0, RUNS_Z = 1, RUNS_T = 2 };
enum rights { RIGHTS_FREE = 0, RIGHTS_LIMITS = 1, RIGHTS_LOCKED = 2 };
enum output { OUTPUT_HEATING = 0, OUTPUT_THERMOMETER = 1, OUTPUT_COOLING = 2 };
/* The front light while an alarm rings; the snooze is in minutes, 0, 5, 10 or 15, 0 none. */
enum ring_light { RING_LIGHT_OFF = 0, RING_LIGHT_BLINKS = 1, RING_LIGHT_LIT = 2 };
#define VOLUME_RISING 5u  /* the alarm's volume rising from 1 to 4 */
/* NETWORK_THREAD and the program T where the port carries Thread alone. */
enum network { NETWORK_NONE = 0, NETWORK_ZIGBEE = 1, NETWORK_LISTENER = 2, NETWORK_THREAD = 3 };

void settings_defaults(uint8_t s[SETTINGS_SIZE]);
/* The first byte out of its range, or -1 where all hold. */
int settings_check(const uint8_t s[SETTINGS_SIZE]);

/* The settings with the password's key and salt, kept in the flash as whole copies: each change
 * writes a new copy with its number and a CRC-32, the newest whole copy counts, and a full page
 * is left for the other, erased (PRINCIPLE.md, The flash). The key, 32 B, and the salt, 16 B, are
 * zero where no password is set. False where no copy holds. */
bool settings_from_flash(uint8_t s[SETTINGS_SIZE], uint8_t key[32], uint8_t salt[16],
                         uint8_t *found);
void settings_to_flash(const uint8_t s[SETTINGS_SIZE], const uint8_t key[32],
                       const uint8_t salt[16], uint8_t found);

#endif
