#include "settings.h"

#include <string.h>

#include "crc32.h"
#include "programs.h"
#include "../port/port.h"

/* As it comes (PRINCIPLE.md, The settings). Temperatures by 0.5 C: 42 is 21 C. */
void settings_defaults(uint8_t s[SETTINGS_SIZE])
{
    memset(s, 0, SETTINGS_SIZE);
    s[S_LAYOUT] = SETTINGS_LAYOUT;
    s[S_MODE] = MODE_PROGRAM;
    s[S_SUN] = 42;
    s[S_MOON] = 34;
    s[S_SNOW] = 14;
    s[S_HYST] = 2;            /* +-0.2 C by 0.1; +-0.1 to +-5 C */
    s[S_LOWEST] = 10;
    s[S_HIGHEST] = 60;
    s[S_ZONE] = 1;            /* +1 Prague */
    s[S_SUMMER] = 1;
    s[S_LIGHT] = 2;           /* below the threshold */
    s[S_BRIGHT] = 0;          /* open in PRINCIPLE.md */
    s[S_THRESHOLD] = 0;       /* open in PRINCIPLE.md */
    s[S_LIGHT_S] = 5;
    s[S_ALARM1_DAYS] = 0x1F;  /* Monday to Friday */
    s[S_ALARM1_HOUR] = 6;
    s[S_ALARM2_DAYS] = 0x60;  /* Saturday and Sunday */
    s[S_ALARM2_HOUR] = 8;
    s[S_VOLUME] = 4;
    s[S_RING_LIGHT] = RING_LIGHT_BLINKS;
    s[S_SNOOZE] = 10;
    s[S_PROGRAM] = RUNS_WEEK;
    memset(&s[S_WEEK], PROGRAM_P5, 7);
    s[S_HOLIDAY_DAYS] = 7;
    s[S_HOLIDAY_TEMP] = 24;   /* 12 C */
    s[S_HOLIDAY_MONTH] = 1;
    s[S_HOLIDAY_DAY] = 1;
    s[S_RAISE_HOURS] = 2;
    s[S_RAISE] = 4;           /* 2 C */
    s[S_WHEN_OFF] = 1;        /* the snowflake against frost while the output is off */
    programs_own_defaults(s);
}

static int out(uint8_t v, uint8_t lo, uint8_t hi) { return v < lo || v > hi; }

int settings_check(const uint8_t s[SETTINGS_SIZE])
{
    static const struct { uint8_t at, lo, hi; } range[] = {
        {S_LAYOUT, SETTINGS_LAYOUT, SETTINGS_LAYOUT}, {S_MODE, 0, 4}, {S_SUN, 10, 60},
        {S_MOON, 10, 60}, {S_SNOW, 10, 34}, {S_HYST, 1, 50}, {S_LOWEST, 10, 60},
        {S_HIGHEST, 10, 60},
        {S_RIGHTS, 0, 2}, {S_SHOWN, 0, 3}, {S_UNITS, 0, 1}, {S_HOURS, 0, 1}, {S_SUMMER, 0, 1},
        {S_LIGHT, 0, 2}, {S_DYNAMIC, 0, 1}, {S_BLINK, 0, 1}, {S_WINDOW, 0, 1},
        {S_FUNCTION, 0, 1}, {S_OUTPUT, 0, 2}, {S_NETWORK, 0, 3}, {S_DCF77, 0, 1},
        {S_ALARM1, 0, 1}, {S_ALARM1_DAYS, 0, 0x7F}, {S_ALARM1_HOUR, 0, 23},
        {S_ALARM1_MIN, 0, 59}, {S_ALARM2, 0, 1}, {S_ALARM2_DAYS, 0, 0x7F},
        {S_ALARM2_HOUR, 0, 23}, {S_ALARM2_MIN, 0, 59}, {S_SOUND, 0, 7},
        {S_VOLUME, 1, VOLUME_RISING},
        {S_PROGRAM, 0, RUNS_T}, {S_WHEN_OFF, 0, 1},
        {S_WEEK, 0, PROGRAMS - 1}, {S_WEEK + 1, 0, PROGRAMS - 1}, {S_WEEK + 2, 0, PROGRAMS - 1},
        {S_WEEK + 3, 0, PROGRAMS - 1}, {S_WEEK + 4, 0, PROGRAMS - 1},
        {S_WEEK + 5, 0, PROGRAMS - 1}, {S_WEEK + 6, 0, PROGRAMS - 1},
        {S_HOLIDAY_DAYS, 1, 99}, {S_HOLIDAY_TEMP, 10, 60}, {S_HOLIDAY_YEAR, 0, 99},
        {S_HOLIDAY_MONTH, 1, 12}, {S_HOLIDAY_DAY, 1, 31}, {S_RAISE_HOURS, 1, 24},
        {S_RAISE, 1, 10}, {S_RING_LIGHT, 0, 2}, {S_SNOOZE, 0, 15},
    };
    for (unsigned i = 0; i < sizeof range / sizeof range[0]; i++)
        if (out(s[range[i].at], range[i].lo, range[i].hi))
            return range[i].at;
    if ((int8_t)s[S_OFFSET] < -30 || (int8_t)s[S_OFFSET] > 30)
        return S_OFFSET;
    if ((int8_t)s[S_ZONE] < -12 || (int8_t)s[S_ZONE] > 14)
        return S_ZONE;
    if (s[S_SNOOZE] % 5u)
        return S_SNOOZE;
    if (s[S_LOWEST] > s[S_HIGHEST])
        return S_HIGHEST;
    if (s[S_OUTPUT] == OUTPUT_COOLING && s[S_MODE] >= MODE_SNOWFLAKE)
        return S_MODE;  /* neither the snowflake nor a holiday is offered while cooling */
    if (s[S_BRIGHT] != 0 && out(s[S_BRIGHT], 1, 10))  /* 0 while its value is open */
        return S_BRIGHT;
    return programs_own_check(s);
}

/* A copy, little-endian: 0-3 its number, from 1; 4-185 the settings; 186-217 the key; 218-233
 * the salt; 234 what the port found; 235 zero; 236-239 CRC-32 of 0-235: 240 B, a multiple of
 * 16, the RRAM's word. 17 copies a page of 4 kB, two pages. */
#define COPY 240u
#define PER_PAGE (4096u / COPY)
#define COPIES (2u * PER_PAGE)

static uint32_t number;  /* the next copy's */
static unsigned at;      /* the next place */
static uint8_t b[COPY];  /* a copy read or to be written: too large for the stack */

static uint32_t place(unsigned i) { return i / PER_PAGE * 4096u + i % PER_PAGE * COPY; }

static uint32_t g32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void p32(uint8_t *p, uint32_t v)
{
    for (unsigned k = 0; k < 4; k++)
        p[k] = (uint8_t)(v >> 8 * k);
}

bool settings_from_flash(uint8_t s[SETTINGS_SIZE], uint8_t key[32], uint8_t salt[16],
                         uint8_t *found)
{
    bool any = false;
    unsigned newest = 0;

    number = 1;
    memset(key, 0, 32);
    memset(salt, 0, 16);
    *found = 0;
    for (unsigned i = 0; i < COPIES; i++)
        if (port_flash_read(REGION_SETTINGS, place(i), b, COPY)
            && crc32(0, b, COPY - 4) == g32(b + COPY - 4) && (!any || g32(b) >= number)) {
            any = true;
            number = g32(b) + 1;
            newest = i;
            memcpy(s, b + 4, SETTINGS_SIZE);
            memcpy(key, b + 4 + SETTINGS_SIZE, 32);
            memcpy(salt, b + 4 + SETTINGS_SIZE + 32, 16);
            *found = b[4 + SETTINGS_SIZE + 48];
        }
    at = any ? (newest + 1) % COPIES : 0;
    return any;
}

static bool erased(unsigned i)
{
    uint8_t part[16];

    for (unsigned k = 0; k < COPY; k += sizeof part) {
        if (!port_flash_read(REGION_SETTINGS, place(i) + k, part, sizeof part))
            return false;
        for (unsigned j = 0; j < sizeof part; j++)
            if (part[j] != 0xFFu)
                return false;
    }
    return true;
}

void settings_to_flash(const uint8_t s[SETTINGS_SIZE], const uint8_t key[32],
                       const uint8_t salt[16], uint8_t found)
{
    memset(b, 0, sizeof b);
    p32(b, number);
    memcpy(b + 4, s, SETTINGS_SIZE);
    memcpy(b + 4 + SETTINGS_SIZE, key, 32);
    memcpy(b + 4 + SETTINGS_SIZE + 32, salt, 16);
    b[4 + SETTINGS_SIZE + 48] = found;
    p32(b + COPY - 4, crc32(0, b, COPY - 4));
    for (unsigned tries = 0; tries < COPIES && !erased(at); tries++) {
        if (at % PER_PAGE == 0) {  /* the other page, erased; the newest copy stays in this one */
            port_flash_erase(REGION_SETTINGS, at / PER_PAGE);
            break;
        }
        at = (at + 1) % COPIES;     /* a cut copy's remains */
    }
    port_flash_write(REGION_SETTINGS, place(at), b, COPY);
    at = (at + 1) % COPIES;
    number++;
}
