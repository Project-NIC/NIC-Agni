/* The core on the computer, with the simulated port: what the skeleton already holds. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/agni.h"
#include "../core/boot.h"
#include "../core/cells.h"
#include "../core/clock.h"
#include "../core/crc32.h"
#include "../core/dcf77.h"
#include "../core/events.h"
#include "../core/frames.h"
#include "../core/net.h"
#include "../core/programs.h"
#include "../core/qr.h"
#include "../core/regulate.h"
#include "../core/settings.h"
#include "../core/sha256.h"
#include "../core/ui.h"
#include "../port/port.h"
#include "../port/host/host.h"

static int failed;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
                                  failed++; } } while (0)

/* The phone's side: a frame sent to the unit, and an item gathered from the frames it notified
 * from the frame `from` on; the end's length and CRC checked. */
static void to_unit(uint8_t op, uint8_t item, uint8_t part, const void *data, unsigned n)
{
    uint8_t f[FRAME_SIZE] = {op, item, part};
    if (n)
        memcpy(f + 3, data, n);
    frames_received(f, 3 + n);
}

static int gathered(unsigned from, uint8_t item, uint8_t *out, unsigned room)
{
    unsigned n = 0;
    for (unsigned i = from; i < host.frames && i < HOST_FRAMES; i++) {
        const uint8_t *f = host.sent[i];
        if (f[1] != item)
            return -1;
        if (f[0] == 2) {
            if (n + host.sent_n[i] - 3u > room)
                return -1;
            memcpy(out + n, f + 3, host.sent_n[i] - 3u);
            n += host.sent_n[i] - 3u;
        } else if (f[0] == 3) {
            const uint32_t len = f[3] | f[4] << 8 | f[5] << 16 | (uint32_t)f[6] << 24;
            const uint32_t crc = f[7] | f[8] << 8 | f[9] << 16 | (uint32_t)f[10] << 24;
            return len == n && crc == crc32(0, out, n) ? (int)n : -1;
        } else
            return -1;
    }
    return -1;
}

/* The unit's end to a write: the length and the CRC of what it took. */
static bool taken(unsigned from, uint8_t item, const uint8_t *data, uint32_t n)
{
    const uint8_t *f = host.sent[from];
    return host.frames == from + 1 && f[0] == 3 && f[1] == item
           && (f[3] | f[4] << 8 | f[5] << 16 | (uint32_t)f[6] << 24) == n
           && (f[7] | f[8] << 8 | f[9] << 16 | (uint32_t)f[10] << 24) == crc32(0, data, n);
}

/* A write signed as the page signs it. */
static void signed_write(uint8_t item, const uint8_t *data, unsigned n, const uint8_t key[32],
                         const uint8_t challenge[16], uint32_t counter)
{
    uint8_t head[9] = {(uint8_t)counter, (uint8_t)(counter >> 8), (uint8_t)(counter >> 16),
                       (uint8_t)(counter >> 24), item, (uint8_t)n, (uint8_t)(n >> 8), 0, 0};
    uint8_t mac[32];
    hmac_t m;
    unsigned part = 0;
    for (unsigned at = 0; at < n; at += 17)
        to_unit(2, item, (uint8_t)part++, data + at, n - at < 17 ? n - at : 17);
    hmac_start(&m, key, 32);
    hmac_add(&m, challenge, 16);
    hmac_add(&m, head, sizeof head);
    hmac_add(&m, data, n);
    hmac_end(&m, mac);
    to_unit(3, item, (uint8_t)part, mac, 16);
}

/* New cells: the cover off, the cells changed, a start. */
static void new_cells(void)
{
    events_add(EVENT_LID);
    cells_start(0);
}

/* Good cells put in through the whole unit: the cover off and back on. */
static void good_cells(void)
{
    host.cells_mv = 3200;
    host.radio_mv = 3190;
    host.pulse_mv = 3100;
    host.lid = true;
    agni_wake(AGNI_LID);
    host.lid = host.asleep = false;
    agni_wake(AGNI_LID);
}

/* The time goes on by s seconds: the clock and the unit's own running time together. */
static void go(uint32_t s)
{
    host.utc += s;
    host.ms += s * 1000u;
}

/* The unit's running time set to t s, for what calls the regulation alone: the durations run by
 * it, the dips' times by the clock given. A start takes it first, the count going back. */
static uint32_t at(uint32_t t)
{
    host.ms = t * 1000u;
    return t;
}

/* The time goes on by ms, the ui's wakes taken as they fall due. */
static void run_ms(uint32_t ms)
{
    while (ms) {
        const uint32_t d = host.wake_in && host.wake_in <= ms ? host.wake_in : ms;
        const bool wake = d == host.wake_in;
        host.ms += d;
        ms -= d;
        if (wake) {
            host.wake_in = 0;
            agni_wake(AGNI_BUTTON);
        }
    }
}

static void press(uint8_t b, uint32_t ms)
{
    host.buttons |= b;
    agni_wake(AGNI_BUTTON);
    run_ms(ms);
    host.buttons &= (uint8_t)~b;
    agni_wake(AGNI_BUTTON);
    run_ms(100);
}

static void tap(uint8_t b, unsigned times)
{
    while (times--)
        press(b, 100);
}

/* DCF77's minute that ends as the minute of utc begins: its 59 marks, CEST or CET, the parities
 * even; and the drops sent, 0.1 s for a 0, 0.2 s for a 1, the 59th missing. */
static void dcf77_bits(uint8_t b[59], uint32_t utc, bool cest)
{
    const uint32_t l = utc + 3600u + (cest ? 3600u : 0u);
    uint16_t y, minute;
    uint8_t mo, d, wd;
    clock_date(l, &y, &mo, &d);
    clock_local(l, 0, false, &wd, &minute);
    memset(b, 0, 59);
    b[17] = cest;
    b[18] = !cest;
    b[20] = 1;
    const unsigned v[] = {minute % 60u, minute / 60u, d, wd + 1u, mo, y % 100u};
    const unsigned at[] = {21, 29, 36, 42, 45, 50}, len[] = {7, 6, 6, 3, 5, 8};
    for (unsigned k = 0; k < 6; k++)
        for (unsigned j = 0; j < len[k]; j++)
            b[at[k] + j] = (uint8_t)((v[k] / 10u * 16u + v[k] % 10u) >> j & 1u);
    const unsigned parity[][2] = {{21, 28}, {29, 35}, {36, 58}};
    for (unsigned k = 0; k < 3; k++)
        for (unsigned j = parity[k][0]; j < parity[k][1]; j++)
            b[parity[k][1]] ^= b[j];
}

static void dcf77_send(uint32_t utc, bool cest, unsigned wrong)  /* wrong: a mark turned, 0 none */
{
    uint8_t b[59];
    dcf77_bits(b, utc, cest);
    if (wrong)
        b[wrong] ^= 1;
    for (unsigned k = 0; k < 59; k++) {
        dcf77_edge(true, host.ms);
        dcf77_edge(false, host.ms + (b[k] ? 200u : 100u));
        host.ms += 1000;
    }
    host.ms += 1000;
}

/* The panel's picture as a PBM in the folder SCREENS names, to look at the layout. */
static void dump(const char *name)
{
    const char *dir = getenv("SCREENS");
    char path[256];
    if (!dir)
        return;
    snprintf(path, sizeof path, "%s/%s.pbm", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f)
        return;
    fprintf(f, "P4\n300 240\n");
    fwrite(host.lcd, 1, sizeof host.lcd, f);
    fclose(f);
}

static bool black(int x, int y) { return host.lcd[y][x / 8] >> (7 - x % 8) & 1; }

int main(void)
{
    uint8_t s[SETTINGS_SIZE];
    static const uint8_t as_comes[OWN_BYTES] = {  /* the sun from 6:00, the moon from 22:00 */
        0x68, 0x01, 0xFE, 0x7F, 0x28, 0x05, 0xFF, 0x7F, 0xFF, 0xFF, 0, 0, 0xFF, 0xFF, 0, 0,
        0xFF, 0xFF, 0, 0, 0xFF, 0xFF, 0, 0, 0xFF, 0xFF, 0, 0, 0xFF, 0xFF, 0, 0
    };
    change_t day8[OWN_PER_DAY];
    static program_t gw, table;
    cells_dip_t d[CELLS_DIPS];

    host.cells_mv = 3200;                 /* two fresh cells */
    host.radio_mv = 3190;
    host.pulse_mv = 3100;

    /* the settings as they come hold their own ranges */
    settings_defaults(s);
    CHECK(settings_check(s) == -1);
    CHECK(S_RAISE + 1 == S_P5 && S_P5 + 4 * OWN_BYTES == S_RING_LIGHT);
    CHECK(S_SNOOZE + 1 == SETTINGS_SIZE);
    CHECK(OWN_BYTES == OWN_PER_DAY * sizeof(change_t));
    CHECK(s[S_PROGRAM] == RUNS_WEEK && s[S_WEEK] == PROGRAM_P5 && s[S_WEEK + 6] == PROGRAM_P5);
    CHECK(s[S_HOLIDAY_TEMP] == 24 && s[S_RAISE] == 4 && s[S_RAISE_HOURS] == 2);
    CHECK(memcmp(&s[S_P5 + 3 * OWN_BYTES], as_comes, OWN_BYTES) == 0);
    s[S_PROGRAM] = RUNS_T + 1;
    CHECK(settings_check(s) == S_PROGRAM);
    settings_defaults(s);
    s[S_WEEK + 6] = PROGRAMS;
    CHECK(settings_check(s) == S_WEEK + 6);
    settings_defaults(s);
    s[S_RAISE_HOURS] = 25;
    CHECK(settings_check(s) == S_RAISE_HOURS);
    s[S_RAISE_HOURS] = 24;
    s[S_HOLIDAY_DAYS] = 100;
    CHECK(settings_check(s) == S_HOLIDAY_DAYS);

    /* P5 to P8 held to their form: half hours, each later than the one before, the sun or the
     * moon, the unused places last */
    settings_defaults(s);
    s[S_P5] = 0x69;                                   /* 6:01 */
    CHECK(settings_check(s) == S_P5);
    s[S_P5] = 0x68;
    s[S_P5 + 2] = 0x34; s[S_P5 + 3] = 0x08;           /* 21 C in place of the sun */
    CHECK(settings_check(s) == S_P5);
    s[S_P5 + 2] = 0xFE; s[S_P5 + 3] = 0x7F;
    s[S_P5 + 4] = 0x68; s[S_P5 + 5] = 0x01;           /* the second at the first one's time */
    CHECK(settings_check(s) == S_P5 + 4);
    s[S_P5 + 4] = 0xFF; s[S_P5 + 5] = 0xFF;           /* unused, and a change after it */
    s[S_P5 + 8] = 0x28; s[S_P5 + 9] = 0x05; s[S_P5 + 10] = 0xFF; s[S_P5 + 11] = 0x7F;
    CHECK(settings_check(s) == S_P5 + 8);
    settings_defaults(s);

    /* a program's table: 1344 B, empty when cleared */
    CHECK(sizeof(program_t) == 1344);
    programs_clear(&gw);
    CHECK(programs_empty(&gw));

    /* the clock: weekdays, and summer time by the EU's rule (2026: 29 March, 25 October) */
    uint8_t wd;
    uint16_t min;
    clock_local(0, 0, false, &wd, &min);
    CHECK(wd == 5 && min == 0);                       /* 2000-01-01, a Saturday */
    clock_local(850543200u, 1, true, &wd, &min);      /* 2026-12-14 06:00 UTC, a Monday */
    CHECK(wd == 0 && min == 7 * 60);
    CHECK(!clock_summer(828061199u) && clock_summer(828061200u));
    CHECK(clock_summer(846205199u) && !clock_summer(846205200u));
    clock_local(828061200u, 1, true, &wd, &min);
    CHECK(wd == 6 && min == 3 * 60);                  /* 01:00 UTC: 03:00 summer time */

    /* the fixed days, of Watts 760's programs; a week of them: Monday to Friday P1, Saturday P3,
     * Sunday P4; and the week as it comes, P5 every day, the sun 6:00 to 22:00 */
    programs_day(s, PROGRAM_P1, day8);
    CHECK(day8[0].minute == 7 * 60 && day8[0].value == VALUE_SUN && day8[3].minute == 23 * 60);
    CHECK(day8[3].value == VALUE_MOON && day8[4].minute == CHANGE_NONE);
    programs_day(s, PROGRAM_P2, day8);
    CHECK(day8[2].minute == 12 * 60 && day8[5].minute == 23 * 60);
    CHECK(day8[6].minute == CHANGE_NONE);
    memset(&s[S_WEEK], PROGRAM_P1, 5);
    s[S_WEEK + 5] = PROGRAM_P3;
    s[S_WEEK + 6] = PROGRAM_P4;
    CHECK(settings_check(s) == -1);
    programs_week(s, &table);
    CHECK(programs_sun(&table, 0, 16) && !programs_sun(&table, 0, 20));
    CHECK(programs_sun(&table, 5, 16) && !programs_sun(&table, 5, 15));
    CHECK(programs_sun(&table, 6, 37) && !programs_sun(&table, 6, 38));
    CHECK(!programs_sun(&table, 0, 13));              /* Monday 6:30: Sunday's moon still */
    program_now_t now = programs_now(s, &gw, false, 5, 600);
    CHECK(now.centi == 2100 && now.since == 5 * 1440 + 8 * 60);  /* Saturday, the sun since 8:00 */
    settings_defaults(s);
    programs_week(s, &table);
    CHECK(programs_sun(&table, 3, 12) && !programs_sun(&table, 3, 11));
    CHECK(!programs_sun(&table, 3, 44));
    now = programs_now(s, &gw, false, 0, 600);
    CHECK(now.centi == 2100 && now.since == 6 * 60);  /* Monday 10:00, the sun since 6:00 */

    /* P6 put from its places: in time order, of two at one time the later place, the rest
     * unused; a day whose program has no change holds the last one before it; a week without a
     * change, the moon */
    for (unsigned i = 0; i < OWN_PER_DAY; i++)
        day8[i] = (change_t){CHANGE_NONE, 0};
    programs_own_put(s, PROGRAM_P7, day8);
    day8[0] = (change_t){22 * 60, VALUE_MOON};
    day8[3] = (change_t){5 * 60 + 30, VALUE_SUN};
    day8[5] = (change_t){22 * 60, VALUE_SUN};
    programs_own_put(s, PROGRAM_P6, day8);
    CHECK(settings_check(s) == -1);
    programs_day(s, PROGRAM_P6, day8);
    CHECK(day8[0].minute == 330 && day8[1].minute == 1320);
    CHECK(day8[1].value == VALUE_SUN && day8[2].minute == CHANGE_NONE);
    memset(&s[S_WEEK], PROGRAM_P7, 7);
    s[S_WEEK + 2] = PROGRAM_P6;
    now = programs_now(s, &gw, false, 2, 5 * 60);     /* Wednesday 5:00: last week's 22:00 */
    CHECK(now.centi == 2100 && now.since == 2 * 1440 + 1320);
    now = programs_now(s, &gw, false, 4, 600);        /* Friday: Wednesday's still */
    CHECK(now.centi == 2100 && now.since == 2 * 1440 + 1320);
    s[S_WEEK + 2] = PROGRAM_P7;
    now = programs_now(s, &gw, false, 2, 5 * 60);
    CHECK(now.centi == 1700 && now.since == 0xFFFF);
    settings_defaults(s);

    /* the gateway's program: the last change before now, back through the week */
    s[S_PROGRAM] = RUNS_Z;
    CHECK(programs_now(s, &gw, true, 2, 600).centi == SET_HOLD);  /* empty: holds */
    gw.day[0][0].minute = 6 * 60 + 30; gw.day[0][0].value = 2150;
    gw.day[0][1].minute = 22 * 60;     gw.day[0][1].value = 1800;
    now = programs_now(s, &gw, true, 0, 7 * 60);
    CHECK(now.centi == 2150 && now.since == 390);
    now = programs_now(s, &gw, true, 1, 3 * 60);       /* Tuesday: Monday's last */
    CHECK(now.centi == 1800 && now.since == 1320);
    now = programs_now(s, &gw, true, 0, 5 * 60);       /* Monday early: last week's */
    CHECK(now.centi == 1800);
    CHECK(programs_now(s, &gw, false, 0, 7 * 60).centi == SET_HOLD);  /* stopped: holds */

    /* the hysteresis, even about the set temperature: 21 C at +-0.2 C */
    regulate_start(at(0));
    CHECK(!host.relay && !regulate_heating());
    regulate_tick(2081, 2100, NO_FROST, 2, true, false, at(0));
    CHECK(!regulate_heating());
    regulate_tick(2080, 2100, NO_FROST, 2, true, false, at(0));
    CHECK(regulate_heating() && host.relay);
    regulate_tick(2119, 2100, NO_FROST, 2, true, false, at(0));
    CHECK(regulate_heating());
    regulate_tick(2120, 2100, NO_FROST, 2, true, false, at(0));
    CHECK(!regulate_heating() && !host.relay);
    regulate_tick(2000, 2100, NO_FROST, 10, true, false, at(0));  /* at +-1 C it starts at 20 C */
    CHECK(regulate_heating());
    regulate_tick(2000, 2100, NO_FROST, 10, false, false, at(0)); /* a thermometer: off */
    CHECK(!regulate_heating());
    regulate_tick(2000, 2100, NO_FROST, 10, true, false, at(0));
    regulate_off(true);                   /* the output off by hand */
    regulate_tick(2000, 2100, NO_FROST, 10, true, false, at(0));
    CHECK(!regulate_heating() && !host.relay);
    regulate_off(false);
    regulate_tick(2000, 2100, NO_FROST, 10, true, false, at(0));
    CHECK(regulate_heating());

    /* the open window: 2 C in a minute stops it for 20 min, or until the room is back */
    regulate_start(at(1000));
    for (uint32_t t = 1000; t <= 1060; t += 10)
        regulate_tick(t < 1060 ? 2000 : 1800, 2100, NO_FROST, 2, true, true, at(t));
    CHECK(regulate_window() && !regulate_heating());
    regulate_tick(1800, 2100, NO_FROST, 2, true, true, at(1000 + 60 + 20 * 60 - 10));
    CHECK(regulate_window());
    regulate_tick(1800, 2100, NO_FROST, 2, true, true, at(1000 + 60 + 20 * 60));
    CHECK(!regulate_window() && regulate_heating());

    /* the test pulse: only where the relay has not switched for 24 hours */
    regulate_start(at(5000));
    unsigned pulses = host.pulses;
    regulate_test(at(5000 + 86399));
    CHECK(host.pulses == pulses);
    regulate_test(at(5000 + 86400));
    CHECK(host.pulses == pulses + 1 && !host.relay);
    regulate_test(at(5000 + 86400 + 10));
    CHECK(host.pulses == pulses + 1);
    regulate_test(at(5000 + 2 * 86400));
    CHECK(host.pulses == pulses + 2);

    /* cooling, the heating turned over: 21 C at +-0.2 C cools from 21.2 C to 20.8 C */
    settings_defaults(s);
    s[S_OUTPUT] = OUTPUT_COOLING;
    CHECK(settings_check(s) == -1);
    s[S_MODE] = MODE_SNOWFLAKE;
    CHECK(settings_check(s) == S_MODE);
    regulate_start(at(0));
    regulate_tick(-2119, -2100, NO_FROST, 2, true, false, at(0));
    CHECK(!regulate_heating());
    regulate_tick(-2120, -2100, NO_FROST, 2, true, false, at(0));
    CHECK(regulate_heating() && host.relay);
    regulate_tick(-2080, -2100, NO_FROST, 2, true, false, at(0));
    CHECK(!regulate_heating() && !host.relay);
    settings_defaults(s);

    s[S_HYST] = 0;                        /* +-0.1 to +-5 C: 1 to 50 */
    CHECK(settings_check(s) == S_HYST);
    s[S_HYST] = 51;
    CHECK(settings_check(s) == S_HYST);
    s[S_HYST] = 50;
    CHECK(settings_check(s) == -1);
    settings_defaults(s);

    /* the cells: fresh ones pass the start's test, strong; their own values taken */
    CHECK(!cells_start(0));
    regulate_start(at(0));
    CHECK(cells_state() == CELLS_STRONG && !host.relay);
    CHECK(cells_own().rest_mv == 3200 && cells_own().coil_mv == 3100);
    CHECK(cells_own().mohm > 300 && cells_own().mohm < 2000);
    host.radio_mv = 2100;                 /* bad under the radio's load: the reset alone follows */
    pulses = host.pulses;
    new_cells();
    regulate_start(at(0));
    CHECK(cells_state() == CELLS_BAD && cells_spent() && host.pulses == pulses + 1);
    host.radio_mv = 3190;                 /* 3.2 V falling to 2.5 V under the coil: bad */
    host.pulse_mv = 2500;
    new_cells();
    regulate_start(at(0));
    CHECK(cells_state() == CELLS_BAD);

    /* the headroom as a share of their own, 1 V when put in */
    host.pulse_mv = 3100;
    new_cells();
    regulate_start(at(0));
    cells_pulse(true, 2550, 100);         /* 45 %: medium */
    CHECK(cells_state() == CELLS_MEDIUM);
    cells_pulse(true, 2700, 200);         /* 60 %: strong again */
    CHECK(cells_state() == CELLS_STRONG);
    cells_pulse(true, 2290, 300);         /* 19 %: weak, and it holds */
    CHECK(cells_state() == CELLS_WEAK);
    cells_pulse(true, 3000, 400);
    CHECK(cells_state() == CELLS_WEAK);
    cells_lid(true, 450);                 /* until the cover is opened */
    host.pulse_mv = 3000;
    cells_lid(false, 500);                /* back: the cells' own values taken anew */
    regulate_start(at(500));
    CHECK(cells_state() == CELLS_STRONG && cells_own().coil_mv == 3000);
    host.cells_mv = 2650;                 /* NiMH, 0.45 V of headroom when put in: strong */
    host.radio_mv = 2640;
    host.pulse_mv = 2550;
    new_cells();
    regulate_start(at(0));
    CHECK(cells_state() == CELLS_STRONG);
    cells_pulse(true, 2290, 100);         /* 190 mV: below the least headroom */
    CHECK(cells_state() == CELLS_WEAK);
    host.cells_mv = 2400;                 /* cells put in used: weak at once */
    host.radio_mv = 2390;
    host.pulse_mv = 2280;
    new_cells();
    regulate_start(at(0));
    CHECK(cells_state() == CELLS_WEAK);

    /* empty under the coil as it switches on: the relay reset at once */
    host.cells_mv = 3200;
    host.radio_mv = 3190;
    host.pulse_mv = 3100;
    new_cells();
    regulate_start(at(0));
    host.pulse_mv = 2050;
    regulate_tick(2000, 2100, NO_FROST, 2, true, false, at(10));
    CHECK(cells_state() == CELLS_EMPTY && cells_spent() && !host.relay && !regulate_heating());
    host.pulse_mv = 3100;                 /* a cut switching: a reset once a minute */
    new_cells();
    regulate_start(at(0));
    host.cut = true;
    regulate_tick(2000, 2100, NO_FROST, 2, true, false, at(10));
    CHECK(cells_state() == CELLS_EMPTY && !cells_spent());
    pulses = host.pulses;
    regulate_tick(2000, 2100, NO_FROST, 2, true, false, at(60));
    CHECK(host.pulses == pulses);
    regulate_tick(2000, 2100, NO_FROST, 2, true, false, at(70));
    CHECK(host.pulses == pulses + 1 && !cells_spent());
    host.cut = false;
    regulate_tick(2000, 2100, NO_FROST, 2, true, false, at(130));
    CHECK(host.pulses == pulses + 2 && !host.relay && cells_spent());
    new_cells();                          /* a cut test pulse finds it reset already */
    regulate_start(at(0));
    host.cut = true;
    pulses = host.pulses;
    regulate_test(at(86400));
    CHECK(host.pulses == pulses + 1 && cells_spent());
    host.cut = false;

    /* every pulse leaves a dip: its bottom and what the cells recovered to */
    new_cells();
    regulate_start(at(0));
    host.pulse_mv = 2900;
    regulate_tick(2000, 2100, NO_FROST, 2, true, false, at(10));
    cells_room(2000);
    cells_tick();
    cells_tick();
    CHECK(cells_dips(d) == 2 && d[0].bottom_mv == 3100 && d[1].bottom_mv == 2900);
    CHECK(d[1].peak_mv == 3200 && d[1].time == 10);
    host.pulse_mv = 3100;

    /* a start: the clock lost, the moon; set, P5's sun at Monday 7:00 */
    host.room_centi = 2000;
    agni_wake(AGNI_START);
    agni_wake(AGNI_TICK);
    CHECK(agni_set() == 1700);
    CHECK(!host.relay);                   /* 20 C under the moon's 17 C */
    clock_set(850543200u);
    agni_wake(AGNI_TICK);
    CHECK(agni_set() == 2100 && host.relay);  /* 20 C under the sun's 21 C less 0.2 C */
    for (unsigned i = 0; i < 86400 / AGNI_TICK_S; i++) {  /* a day of wakes runs through */
        go(AGNI_TICK_S);
        agni_wake(AGNI_TICK);
    }

    /* the cover off: the relay reset, the unit asleep with the display off; back on: the test
     * again, then heating */
    host.room_centi = 1000;
    agni_wake(AGNI_TICK);
    CHECK(host.relay);
    host.lid = true;
    agni_wake(AGNI_LID);
    CHECK(!host.relay && host.asleep);
    host.lid = false;
    host.asleep = false;                  /* the port wakes on the lid */
    agni_wake(AGNI_LID);
    agni_wake(AGNI_TICK);
    CHECK(host.relay && !host.asleep);
    /* empty under the coil as it switches off: the last report, state and per cent, then asleep */
    const unsigned reports = host.reports;
    host.pulse_mv = 2050;
    host.room_centi = 3000;
    agni_wake(AGNI_TICK);
    CHECK(!host.relay && host.asleep && host.reports == reports + 2);
    CHECK(host.report[NET_CELLS] == CELLS_EMPTY && host.report[NET_CELLS_PCT] == 0);
    host.clock_kept = true;               /* the clock runs through what follows */
    pulses = host.pulses;                 /* a restart takes empty back: no pulse, asleep */
    host.asleep = false;
    agni_wake(AGNI_START);
    CHECK(cells_state() == CELLS_EMPTY && host.pulses == pulses && host.asleep);
    host.pulse_mv = 3100;                 /* new cells: the cover off and on, then a start */
    host.lid = true;
    agni_wake(AGNI_LID);
    host.lid = false;
    agni_wake(AGNI_START);
    CHECK(cells_state() == CELLS_STRONG && cells_own().coil_mv == 3100);
    regulate_off(true);                   /* the output off by hand holds through a restart */
    agni_wake(AGNI_START);
    CHECK(regulate_is_off());
    regulate_off(false);
    agni_wake(AGNI_START);
    CHECK(!regulate_is_off());

    /* the events' log: its lines, the ring, a record cut by a power loss */
    char text[128];
    const cells_own_t own = {3200, 3100, 789, 2125};
    const cells_dip_t dip = {0, 2290, 3000, -450};
    cells_own_t back;
    host.utc = 850629600u;                /* 2026-12-15 06:00 UTC */
    for (uint32_t page = 0; page < 4; page++)
        port_flash_erase(REGION_EVENTS, page);
    events_start();
    CHECK(events_count() == 0 && events_line(0, text, sizeof text) == -1);
    events_add(EVENT_LID);
    events_cells_own(&own);
    events_cells_dip(EVENT_CELLS_WEAK, &dip);
    events_add_value(EVENT_NETWORK, 1);
    CHECK(events_count() == 4);
    events_line(0, text, sizeof text);
    CHECK(strcmp(text, "n=1 utc=2026-12-15T06:00:00Z event=lid") == 0);
    events_line(1, text, sizeof text);
    CHECK(strcmp(text, "n=2 utc=2026-12-15T06:00:00Z event=cells rest=3200mV coil=3100mV "
                       "r=789mohm temp=21.25C") == 0);
    events_line(2, text, sizeof text);
    CHECK(strcmp(text, "n=3 utc=2026-12-15T06:00:00Z event=cells_weak bottom=2290mV "
                       "peak=3000mV temp=-4.50C") == 0);
    events_line(3, text, sizeof text);
    CHECK(strcmp(text, "n=4 utc=2026-12-15T06:00:00Z event=network network=zigbee") == 0);
    CHECK(events_cells_back(&back) == CELLS_WEAK && back.coil_mv == 3100 && back.centi == 2125);
    events_add(EVENT_LID);                /* the lid opened since: nothing held */
    CHECK(events_cells_back(&back) == CELLS_STRONG && back.rest_mv == 0);
    static const uint8_t cut[32] = {0};   /* a record cut at its half, then a restart */
    port_flash_write(REGION_EVENTS, 5 * EVENTS_BYTES, cut, sizeof cut);
    events_start();
    events_add(EVENT_CLOCK_LOST);
    CHECK(events_count() == 6 && events_line(5, text, sizeof text) > 0);
    CHECK(strcmp(text, "n=6 utc=2026-12-15T06:00:00Z event=clock_lost") == 0);
    for (unsigned i = 0; i < 300; i++)    /* the ring full: its oldest page erased */
        events_add(EVENT_FUNCTION_BUTTON);
    CHECK(events_count() == 3 * 64 + (6 + 1 + 300 - 256));
    events_line(0, text, sizeof text);
    CHECK(strncmp(text, "n=", 2) == 0);
    unsigned first = 0;
    for (const char *c = text + 2; *c >= '0' && *c <= '9'; c++)
        first = first * 10 + (unsigned)(*c - '0');
    events_line(events_count() - 1, text, sizeof text);
    CHECK(strncmp(text, "n=306 ", 6) == 0 && first == 306 - events_count() + 1);

    /* SHA-256 and HMAC-SHA-256 against their published examples (FIPS 180-4 "abc"; RFC 4231,
     * test case 2) */
    uint8_t h[32];
    static const uint8_t abc[32] = {
        0xba, 0x78, 0x16, 0xbf, 0x8f, 0x01, 0xcf, 0xea, 0x41, 0x41, 0x40, 0xde, 0x5d, 0xae, 0x22,
        0x23, 0xb0, 0x03, 0x61, 0xa3, 0x96, 0x17, 0x7a, 0x9c, 0xb4, 0x10, 0xff, 0x61, 0xf2, 0x00,
        0x15, 0xad};
    static const uint8_t jefe[32] = {
        0x5b, 0xdc, 0xc1, 0x46, 0xbf, 0x60, 0x75, 0x4e, 0x6a, 0x04, 0x24, 0x26, 0x08, 0x95, 0x75,
        0xc7, 0x5a, 0x00, 0x3f, 0x08, 0x9d, 0x27, 0x39, 0x83, 0x9d, 0xec, 0x58, 0xb9, 0x64, 0xec,
        0x38, 0x43};
    sha256_t sh;
    hmac_t hm;
    sha256_start(&sh);
    sha256_add(&sh, "abc", 3);
    sha256_end(&sh, h);
    CHECK(memcmp(h, abc, 32) == 0);
    hmac_start(&hm, (const uint8_t *)"Jefe", 4);
    hmac_add(&hm, "what do ya want for nothing?", 28);
    hmac_end(&hm, h);
    CHECK(memcmp(h, jefe, 32) == 0);

    /* the settings' copies: the newest whole one counts, through the pages' turns */
    uint8_t s2[SETTINGS_SIZE], k2[32], salt2[16], f2;
    static const uint8_t k1[32] = {1, 2, 3}, salt1[16] = {9};
    settings_defaults(s);
    for (unsigned i = 0; i < 40; i++) {
        s[S_SUN] = (uint8_t)(20 + i % 30);
        settings_to_flash(s, k1, salt1, 5);
    }
    CHECK(settings_from_flash(s2, k2, salt2, &f2) && memcmp(s, s2, SETTINGS_SIZE) == 0 && f2 == 5);
    CHECK(memcmp(k1, k2, 32) == 0 && memcmp(salt1, salt2, 16) == 0);

    /* the phone's frames: the window, the greeting, a read, signed writes */
    static const uint8_t zero[32] = {0};
    uint8_t item[1024], challenge[16];
    agni_factory_reset();                 /* no password: a key of zeros */
    unsigned from = host.frames;
    to_unit(1, 8, 0, NULL, 0);
    CHECK(host.frames == from);           /* no window, no answer */
    frames_open();
    CHECK(host.window);
    to_unit(1, 8, 0, NULL, 0);            /* the greeting */
    CHECK(gathered(from, 8, item, sizeof item) == 37 && item[0] == 1 && item[4] == SETTINGS_LAYOUT);
    memcpy(challenge, item + 21, 16);
    from = host.frames;
    to_unit(1, 1, 0, NULL, 0);            /* the settings, in 11 parts */
    CHECK(gathered(from, 1, item, sizeof item) == SETTINGS_SIZE);
    CHECK(memcmp(item, agni_settings(), SETTINGS_SIZE) == 0 && host.frames == from + 12);
    from = host.frames;
    const uint8_t when[4] = {0x80, 0xf3, 0x20, 0x6b};  /* 2026-12-15 08:00 UTC since 1970 */
    signed_write(6, when, 4, zero, challenge, 0);
    CHECK(taken(from, 6, when, 4) && host.utc == 0x6b20f380u - 946684800u);
    frames_tick();
    CHECK(host.window);                   /* the window runs by the unit's time, not the clock */
    memcpy(s, agni_settings(), SETTINGS_SIZE);
    s[S_SUN] = 44;                        /* 22 C */
    from = host.frames;
    signed_write(1, s, SETTINGS_SIZE, zero, challenge, 1);
    CHECK(taken(from, 1, s, SETTINGS_SIZE) && agni_settings()[S_SUN] == 44);
    CHECK(settings_from_flash(s2, k2, salt2, &f2) && s2[S_SUN] == 44);
    s[S_SUN] = 61;                        /* out of its range */
    from = host.frames;
    signed_write(1, s, SETTINGS_SIZE, zero, challenge, 2);
    CHECK(host.sent[from][0] == 4 && host.sent[from][3] == 4 && agni_settings()[S_SUN] == 44);
    from = host.frames;
    to_unit(1, 2, 0, NULL, 0);            /* the password is not read */
    CHECK(host.sent[from][0] == 4 && host.sent[from][3] == 1);
    to_unit(1, 20, 0, NULL, 0);
    CHECK(host.sent[from + 1][0] == 4 && host.sent[from + 1][3] == 5);
    to_unit(2, 20, 0, s, 17);             /* nor is a part of an item not known */
    CHECK(host.sent[from + 2][0] == 4 && host.sent[from + 2][3] == 5);

    /* a new password, then the old key is a wrong try; three lock the window for 10 min */
    uint8_t password[48];
    for (unsigned i = 0; i < 48; i++)
        password[i] = (uint8_t)(i * 7 + 1);
    from = host.frames;
    signed_write(2, password, 48, zero, challenge, 2);
    CHECK(taken(from, 2, password, 48) && memcmp(agni_key(), password, 32) == 0);
    for (unsigned i = 0; i < 3; i++) {
        from = host.frames;
        signed_write(6, when, 4, zero, challenge, 3);
        CHECK(host.sent[from][0] == 4 && host.sent[from][3] == 2);
    }
    from = host.frames;
    to_unit(1, 0, 0, NULL, 0);
    CHECK(host.sent[from][0] == 4 && host.sent[from][3] == 3 && host.sent[from][4] == 0x58);
    go(600);                      /* the lock over; frames keep the window */
    from = host.frames;
    s[S_SUN] = 40;
    signed_write(1, s, SETTINGS_SIZE, password, challenge, 3);
    CHECK(taken(from, 1, s, SETTINGS_SIZE) && agni_settings()[S_SUN] == 40);

    /* the output off by hand shows in the state, and command 3 puts it back on */
    regulate_off(true);
    from = host.frames;
    to_unit(1, 0, 0, NULL, 0);
    CHECK(gathered(from, 0, item, sizeof item) == AGNI_STATE_SIZE && (item[6] & 2));
    from = host.frames;
    const uint8_t back_on = 3;
    signed_write(7, &back_on, 1, password, challenge, 4);
    CHECK(taken(from, 7, &back_on, 1) && !regulate_is_off());

    /* the events' log read while the port's queue fills and empties */
    char line[128];
    unsigned total = 0, lines = events_count();
    static uint8_t log_text[24000], all[24000];
    for (unsigned i = 0; i < lines; i++) {
        const int n = events_line(i, line, sizeof line);
        memcpy(log_text + total, line, (unsigned)n);
        total += (unsigned)n;
        log_text[total++] = '\n';
    }
    from = host.frames;
    host.refuse = 1;
    to_unit(1, 3, 0, NULL, 0);
    CHECK(host.frames == from);
    frames_ready();
    CHECK(gathered(from, 3, all, sizeof all) == (int)total && memcmp(all, log_text, total) == 0);
    from = host.frames;
    to_unit(1, 5, 0, NULL, 0);            /* the dips, 10 B each */
    CHECK(gathered(from, 5, item, sizeof item) == (int)(10 * cells_dips(d)));

    /* the window ends 10 min after it opened at most, and 2 min after the last frame */
    frames_tick();
    CHECK(!host.window);
    frames_open();
    for (unsigned i = 0; i < 5; i++) {
        go(100);
        to_unit(1, 0, 0, NULL, 0);
        frames_tick();
    }
    CHECK(host.window);
    go(100);
    frames_tick();
    CHECK(!host.window);
    frames_open();
    go(119);
    frames_tick();
    CHECK(host.window);
    go(1);
    frames_tick();
    CHECK(!host.window);

    /* command 1 while it heats: the loader waits as long as an update broken off leaves it, so
     * the relay is reset first and nothing switches it on again */
    const int16_t room_was = host.room_centi;
    host.room_centi = 400;
    frames_open();
    agni_wake(AGNI_TICK);
    CHECK(host.relay);
    from = host.frames;
    to_unit(1, 8, 0, NULL, 0);
    CHECK(gathered(from, 8, item, sizeof item) == 37);
    from = host.frames;
    const uint8_t to_loader = 1;
    signed_write(7, &to_loader, 1, password, item + 21, 0);
    CHECK(taken(from, 7, &to_loader, 1) && host.loader && !host.relay);
    agni_wake(AGNI_TICK);
    CHECK(!host.relay);
    frames_closed();
    host.room_centi = room_was;

    /* the display: the whole screen at the start, then only the written that change */
    agni_factory_reset();
    host.utc = 850636800u;                /* 2026-12-15 08:00 UTC, 09:00 in Prague, Tuesday */
    host.room_centi = 2147;
    host.fitted = FITTED_LIGHT | FITTED_LIGHT_SENSOR | FITTED_FUNCTION;
    host.lcd_lines = 0;
    host.room_rh = 4520;
    agni_wake(AGNI_START);
    CHECK(host.lcd_lines == 240);
    go(10);
    agni_wake(AGNI_TICK);                 /* P5's sun, 21 C */
    CHECK(agni_set() == 2100);
    unsigned written = host.lcd_lines;
    go(10);
    agni_wake(AGNI_TICK);
    CHECK(host.lcd_lines == written);       /* nothing changed, nothing written */
    dump("main");

    /* a first press of an arrow shows the set temperature, the next ones change it within the
     * rights, until 5 s after the last */
    tap(BUTTON_UP, 1);
    CHECK(agni_set() == 2100);
    dump("set");
    tap(BUTTON_UP, 1);
    CHECK(agni_set() == 2150);
    run_ms(5000);
    tap(BUTTON_DOWN, 1);
    CHECK(agni_set() == 2150);
    press(BUTTON_DOWN, 1600);             /* held: 0.5 s, then 5 a second */
    CHECK(agni_set() < 2100 && agni_set() >= 1800);
    memcpy(s, agni_settings(), SETTINGS_SIZE);
    s[S_RIGHTS] = RIGHTS_LOCKED;
    agni_settings_write(s);
    const int16_t before = agni_set();
    tap(BUTTON_UP, 1);
    CHECK(agni_set() == before);
    tap(BUTTON_MENU, 1);                  /* no menu while locked */
    written = host.lcd_lines;
    dump("locked");
    s[S_RIGHTS] = RIGHTS_LIMITS;
    s[S_HIGHEST] = 44;                    /* 22 C */
    agni_settings_write(s);
    tap(BUTTON_UP, 20);
    CHECK(agni_set() == 2200);
    s[S_RIGHTS] = RIGHTS_FREE;
    agni_settings_write(s);

    /* the menu: Temperatures, the sun's raised by 0.5 C and kept */
    tap(BUTTON_MENU, 1);
    dump("menu");
    tap(BUTTON_DOWN, 3);
    tap(BUTTON_OK, 2);                    /* open, then change the sun's */
    tap(BUTTON_UP, 1);
    dump("edit");
    tap(BUTTON_OK, 1);
    CHECK(agni_settings()[S_SUN] == 43);
    tap(BUTTON_UP, 1);
    tap(BUTTON_OK, 1);
    tap(BUTTON_ESC, 1);                   /* not kept */
    CHECK(agni_settings()[S_SUN] == 43);

    /* 30 s without a press: the main screen, the value being changed not kept */
    tap(BUTTON_OK, 1);
    tap(BUTTON_UP, 1);
    run_ms(30000);
    tap(BUTTON_OK, 1);
    CHECK(agni_settings()[S_SUN] == 43);
    CHECK(!black(150, 33));               /* no menu's line: the main screen */

    /* the clock from the menu: 10:30 local, the date kept */
    tap(BUTTON_MENU, 1);
    tap(BUTTON_DOWN, 4);
    tap(BUTTON_OK, 2);
    tap(BUTTON_UP, 1);
    tap(BUTTON_OK, 1);
    tap(BUTTON_DOWN, 30);
    dump("clock");
    tap(BUTTON_OK, 1);
    CHECK(host.utc == 850636800u + 5400);  /* 09:30 UTC */
    tap(BUTTON_MENU, 1);

    /* the week's screen: Monday to Friday put on P6, and P6's first change put to 6:30, a third
     * added at 12:00 with the moon, a fourth at 22:00 with the sun; kept by Esc in time order, of
     * the two at 22:00 the later; the weekend's P5 as it was */
    tap(BUTTON_MENU, 1);
    tap(BUTTON_DOWN, 2);
    tap(BUTTON_OK, 1);                    /* Program */
    tap(BUTTON_DOWN, 1);
    tap(BUTTON_OK, 1);                    /* Week */
    dump("day");
    tap(BUTTON_UP, 7);                    /* Monday to Friday */
    tap(BUTTON_OK, 1);
    tap(BUTTON_UP, 1);                    /* P6 */
    dump("day-program");
    tap(BUTTON_OK, 3);                    /* past the change and the hour */
    tap(BUTTON_UP, 1);                    /* 6:30 */
    dump("day-minute");
    tap(BUTTON_OK, 4);                    /* past the mark, the days and the program: the change */
    tap(BUTTON_UP, 2);                    /* the third, unused */
    dump("day-unused");
    tap(BUTTON_OK, 1);
    tap(BUTTON_UP, 13);                   /* 0:00 with the sun, then 12:00 */
    tap(BUTTON_OK, 2);
    tap(BUTTON_UP, 1);                    /* the moon */
    tap(BUTTON_OK, 3);
    tap(BUTTON_UP, 1);                    /* the fourth */
    tap(BUTTON_OK, 1);
    tap(BUTTON_DOWN, 3);                  /* 0:00 with the sun, then 22:00 */
    dump("day-added");
    tap(BUTTON_ESC, 1);
    CHECK(agni_settings()[S_WEEK] == PROGRAM_P6 && agni_settings()[S_WEEK + 4] == PROGRAM_P6);
    CHECK(agni_settings()[S_WEEK + 5] == PROGRAM_P5);
    programs_day(agni_settings(), PROGRAM_P6, day8);
    CHECK(day8[0].minute == 390 && day8[1].minute == 720);
    CHECK(day8[1].value == VALUE_MOON && day8[2].minute == 1320);
    CHECK(day8[2].value == VALUE_SUN && day8[3].minute == CHANGE_NONE);
    programs_week(agni_settings(), &table);
    CHECK(!programs_sun(&table, 0, 12) && programs_sun(&table, 0, 13));
    CHECK(!programs_sun(&table, 0, 24) && programs_sun(&table, 0, 44));
    programs_day(agni_settings(), PROGRAM_P5, day8);
    CHECK(day8[0].minute == 360 && day8[1].value == VALUE_MOON);
    tap(BUTTON_OK, 1);                    /* Week again: the changes not kept without Esc */
    tap(BUTTON_OK, 5);
    tap(BUTTON_UP, 1);
    run_ms(30000);
    programs_day(agni_settings(), PROGRAM_P6, day8);
    CHECK(day8[0].value == VALUE_SUN && day8[0].minute == 390);
    /* Sunday put on P1: a fixed program's changes are only shown */
    tap(BUTTON_MENU, 1);
    tap(BUTTON_DOWN, 2);
    tap(BUTTON_OK, 1);
    tap(BUTTON_DOWN, 1);
    tap(BUTTON_OK, 1);
    tap(BUTTON_DOWN, 4);                  /* Sunday */
    tap(BUTTON_OK, 1);
    tap(BUTTON_UP, 4);                    /* P1 */
    tap(BUTTON_OK, 1);
    tap(BUTTON_UP, 1);                    /* its second change */
    dump("day-p1");
    tap(BUTTON_OK, 1);                    /* the day again: no part of a change is set */
    tap(BUTTON_ESC, 1);
    CHECK(agni_settings()[S_WEEK + 6] == PROGRAM_P1);
    tap(BUTTON_MENU, 1);
    /* the clock by 12 hours: the same screen with AM and PM */
    memcpy(s, agni_settings(), SETTINGS_SIZE);
    s[S_HOURS] = 1;
    agni_settings_write(s);
    tap(BUTTON_MENU, 1);
    tap(BUTTON_DOWN, 2);
    tap(BUTTON_OK, 1);
    tap(BUTTON_DOWN, 1);
    tap(BUTTON_OK, 1);
    tap(BUTTON_OK, 2);
    tap(BUTTON_UP, 2);                    /* the third change: 10:00 PM */
    dump("day-12h");
    tap(BUTTON_MENU, 1);
    s[S_HOURS] = 0;
    agni_settings_write(s);

    /* the information: the events, the newest first */
    tap(BUTTON_MENU, 1);
    tap(BUTTON_UP, 2);
    tap(BUTTON_OK, 1);
    tap(BUTTON_DOWN, 2);
    tap(BUTTON_OK, 1);
    dump("events");
    tap(BUTTON_MENU, 1);
    tap(BUTTON_MENU, 1);
    tap(BUTTON_DOWN, 5);
    tap(BUTTON_OK, 1);
    dump("display");
    tap(BUTTON_MENU, 1);

    /* Matter's setup code as a QR code, module for module as Nayuki's qrcodegen makes it (version
     * 2, level M, its mask 6); a small letter and a text too long refused */
    static const char *const qr_ref[QR_SIZE] = {
        "#######.###.####..#######",
        "#.....#.###.####..#.....#",
        "#.###.#.#....##...#.###.#",
        "#.###.#..#....###.#.###.#",
        "#.###.#.##.#.#.#..#.###.#",
        "#.....#..##.###.#.#.....#",
        "#######.#.#.#.#.#.#######",
        ".........#..#.#..........",
        "#..#######...#####..#.###",
        "#..#.#.##.###.#.#####....",
        "#.#..##..##.#.##.##.##.#.",
        "##..##...###..#.###...#..",
        "..#...#.#..#.####..##....",
        "#.#.#..####.#......#...#.",
        "##.#..####....###.#.###..",
        "#..##....#..###.###.#.##.",
        "#...#.##.####..########..",
        "........####...##...#....",
        "#######.##..###.#.#.#####",
        "#.....#.####.#.##...####.",
        "#.###.#.#.##.#..######...",
        "#.###.#.###.##....#.#.#.#",
        "#.###.#..#.#.#.#..####.##",
        "#.....#..#####...##.#..#.",
        "#######.##.###.##.#.#..##",
    };
    uint8_t q[QR_SIZE][QR_ROW];
    unsigned qr_wrong = 0;
    CHECK(qr_make("MT:O4CT342C00KA0648G00", q));
    for (int y = 0; y < QR_SIZE; y++)
        for (int x = 0; x < QR_SIZE; x++)
            qr_wrong += (q[y][x / 8] >> x % 8 & 1) != (qr_ref[y][x] == '#');
    CHECK(qr_wrong == 0);
    CHECK(!qr_make("MT:o4", q) && !qr_make("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ $%", q));

    /* Join where a network is chosen alone; on Thread it shows the setup code, its QR code's
     * corner at 20, 58, which stays past the menu's half minute until Esc: the menu again */
    tap(BUTTON_MENU, 1);
    tap(BUTTON_UP, 3);
    tap(BUTTON_OK, 1);                    /* Network */
    tap(BUTTON_DOWN, 1);
    tap(BUTTON_OK, 1);                    /* Join, no network chosen */
    CHECK(!host.joining);
    tap(BUTTON_MENU, 1);
    host.fitted |= FITTED_THREAD;
    memcpy(s, agni_settings(), SETTINGS_SIZE);
    s[S_NETWORK] = NETWORK_THREAD;
    CHECK(agni_settings_write(s));
    host.qr = "MT:O4CT342C00KA0648G00";
    host.manual = "34970112332";
    tap(BUTTON_MENU, 1);
    tap(BUTTON_UP, 3);
    tap(BUTTON_OK, 1);
    tap(BUTTON_DOWN, 1);
    tap(BUTTON_OK, 1);
    CHECK(host.joining);
    dump("code");
    CHECK(black(20, 58) && !black(19, 58) && !black(20, 57) && !black(299, 80));
    run_ms(40000);
    agni_wake(AGNI_TICK);
    CHECK(black(20, 58) && !black(299, 80));
    tap(BUTTON_ESC, 1);
    CHECK(black(299, 80));               /* the menu, Join chosen */
    tap(BUTTON_MENU, 1);

    /* joined: the network into the events, once; the setting to none: the network left, and that
     * written too */
    const unsigned left = host.left;
    CHECK(events_network() == NETWORK_NONE);
    host.joined = true;
    agni_wake(AGNI_TICK);
    agni_wake(AGNI_TICK);
    CHECK(events_network() == NETWORK_THREAD);
    uint32_t ev_utc;
    uint8_t ev = 0, ev_before = 0;
    CHECK(events_get(events_count() - 1, &ev_utc, &ev) && ev == EVENT_NETWORK);
    CHECK(events_get(events_count() - 2, &ev_utc, &ev_before) && ev_before != EVENT_NETWORK);
    s[S_NETWORK] = NETWORK_NONE;
    CHECK(agni_settings_write(s));
    CHECK(host.left == left + 1 && !host.joined && !host.joining);
    CHECK(events_network() == NETWORK_NONE);
    host.fitted &= (uint8_t)~FITTED_THREAD;

    /* the gateway's Identify: the picture turned over every half second, for 2 s */
    const uint8_t shown = host.lcd[120][10];
    CHECK(net_write(NET_IDENTIFY, 2));
    run_ms(1);
    CHECK(host.lcd[120][10] == (uint8_t)~shown);
    run_ms(500);
    CHECK(host.lcd[120][10] == shown);
    run_ms(500);
    CHECK(host.lcd[120][10] == (uint8_t)~shown);
    run_ms(1500);
    CHECK(host.lcd[120][10] == shown);
    run_ms(1000);
    CHECK(host.lcd[120][10] == shown);
    CHECK(!net_write(NET_IDENTIFY, -1));

    /* Menu held: 5 s opens the phone's window, 10 s the output off and back */
    press(BUTTON_MENU, 6000);
    CHECK(host.window);
    frames_closed();
    press(BUTTON_MENU, 10500);
    CHECK(regulate_is_off() && events_output_off());
    agni_wake(AGNI_TICK);
    dump("off");
    press(BUTTON_MENU, 10500);
    CHECK(!regulate_is_off());

    /* the function button, let go after 2 s: 2 C for 2 hours as it comes, a press during it adds
     * nothing, each kept */
    memcpy(s, agni_settings(), SETTINGS_SIZE);
    s[S_FUNCTION] = 1;
    s[S_MODE] = MODE_SUN;                 /* a temperature no program changes meanwhile */
    agni_settings_write(s);
    agni_wake(AGNI_TICK);
    const unsigned n_events = events_count();
    const int16_t base = agni_set();
    press(BUTTON_FUNCTION, 1000);
    CHECK(agni_set() == base);
    press(BUTTON_FUNCTION, 2100);
    CHECK(agni_set() == base + 200);
    press(BUTTON_FUNCTION, 2100);
    /* (the count falls by a page's 64 where the ring turns) */
    CHECK(agni_set() == base + 200 && (events_count() - n_events + 64u) % 64u == 2u);
    go(7200);
    agni_wake(AGNI_TICK);
    CHECK(agni_set() == base);
    /* its values set, 1.5 C for an hour: with the buttons locked it still raises, the highest
     * limit its ceiling; held 5 s with the buttons free it opens its values and raises nothing */
    memcpy(s, agni_settings(), SETTINGS_SIZE);
    s[S_RAISE] = 3;
    s[S_RAISE_HOURS] = 1;
    s[S_RIGHTS] = RIGHTS_LOCKED;
    s[S_HIGHEST] = (uint8_t)((base + 100) / 50);
    agni_settings_write(s);
    press(BUTTON_FUNCTION, 5100);
    CHECK(agni_set() == base + 100 && agni_raised());
    go(3500);
    agni_wake(AGNI_TICK);
    CHECK(agni_raised());
    go(200);
    agni_wake(AGNI_TICK);
    CHECK(!agni_raised() && agni_set() == base);
    s[S_RIGHTS] = RIGHTS_FREE;
    s[S_HIGHEST] = 60;
    agni_settings_write(s);
    press(BUTTON_FUNCTION, 5100);
    CHECK(!agni_raised());
    dump("function");
    tap(BUTTON_MENU, 1);
    s[S_RAISE] = 4;
    s[S_RAISE_HOURS] = 2;
    s[S_MODE] = MODE_PROGRAM;
    agni_settings_write(s);

    /* the front light at a press, off after its time */
    memcpy(s, agni_settings(), SETTINGS_SIZE);
    s[S_LIGHT] = 1;
    s[S_BRIGHT] = 8;
    agni_settings_write(s);
    tap(BUTTON_ESC, 1);
    CHECK(host.light == 80);
    run_ms(5000);
    CHECK(host.light == 0);

    /* the blink: once a minute, the whole picture turned over for half a second */
    memcpy(s, agni_settings(), SETTINGS_SIZE);
    s[S_BLINK] = 1;
    agni_settings_write(s);
    go(60);
    written = host.lcd_lines;
    agni_wake(AGNI_TICK);
    CHECK(host.lcd_lines == written + 240 && host.wake_in == 500);
    run_ms(500);
    CHECK(host.lcd_lines == written + 480);

    /* the output off by hand heats below the snowflake's 7 C, as When off is set as it comes */
    tap(BUTTON_MENU, 1);
    if (!regulate_is_off())
        press(BUTTON_MENU, 10500);
    CHECK(regulate_is_off());
    memcpy(s, agni_settings(), SETTINGS_SIZE);
    s[S_BLINK] = 0;
    agni_settings_write(s);
    host.room_centi = 670;
    agni_wake(AGNI_TICK);
    CHECK(regulate_heating());
    host.room_centi = 730;
    agni_wake(AGNI_TICK);
    CHECK(!regulate_heating());
    s[S_WHEN_OFF] = 0;
    agni_settings_write(s);
    host.room_centi = 500;
    agni_wake(AGNI_TICK);
    CHECK(!regulate_heating());
    s[S_WHEN_OFF] = 1;
    s[S_OUTPUT] = OUTPUT_COOLING;
    agni_settings_write(s);
    agni_wake(AGNI_TICK);
    CHECK(!regulate_heating());               /* cooling: nothing against frost */
    s[S_OUTPUT] = OUTPUT_HEATING;
    agni_settings_write(s);

    /* the main screen: nothing touches, with the longest values; the set temperature shown, or
     * the signs that hold */
    static const int16_t rooms[] = {-1025, -975, 2147, 4000};
    static const uint32_t times[] = {851986740u, 851947140u};  /* 30.12.2026 23:59, 12:59 */
    int16_t box[16][4];
    unsigned fits = 0, cases = 0;
    for (unsigned k = 0; k < 2 * 2 * 2 * 2 * 2 * 6 * 3; k++) {
        const unsigned what = (k >> 5) % 6;  /* four rooms, then the fault, then off */
        const unsigned more = k / (32 * 6);  /* 1 the signs that hold, 2 the set temperature */
        run_ms(6000);
        s[S_UNITS] = k & 1;
        s[S_HOURS] = k >> 1 & 1;
        s[S_SHOWN] = k >> 2 & 1;
        s[S_MODE] = MODE_SUN;
        s[S_SUN] = k >> 3 & 1 ? 60 : 10;
        s[S_RIGHTS] = more == 1 ? RIGHTS_LOCKED : RIGHTS_FREE;
        s[S_NETWORK] = more == 1 ? NETWORK_LISTENER : NETWORK_NONE;
        s[S_ALARM1] = more == 1;
        agni_settings_write(s);
        host.utc = times[k >> 4 & 1];
        host.room_centi = rooms[what < 4 ? what : 2];
        host.room_rh = more == 1 ? 10000 : 4520;
        host.sensor_fails = what == 4;
        if ((what == 5) != regulate_is_off())
            regulate_off(what == 5);
        if (more == 2)
            tap(BUTTON_UP, 1);                 /* shown, not changed */
        agni_wake(AGNI_TICK);
        const unsigned n = ui_boxes(box, 16);
        bool ok = n >= 3;
        for (unsigned i = 0; i < n; i++) {
            ok = ok && box[i][0] >= 0 && box[i][1] >= 0 && box[i][0] + box[i][2] <= 300
                 && box[i][1] + box[i][3] <= 240;
            for (unsigned j = i + 1; j < n; j++)
                ok = ok && (box[i][0] + box[i][2] + 2 <= box[j][0]
                            || box[j][0] + box[j][2] + 2 <= box[i][0]
                            || box[i][1] + box[i][3] + 2 <= box[j][1]
                            || box[j][1] + box[j][3] + 2 <= box[i][1]);
        }
        if (!ok)
            printf("touches: case %u\n", k);
        fits += ok;
        cases++;
        static const struct { unsigned k; const char *name; } dumps[] = {
            {80, "main24"}, {82, "main12"}, {4, "wide"}, {144, "fault"}, {176, "off"},
            {192 + 80, "signs"}, {384 + 88, "set"}};
        for (unsigned d = 0; d < sizeof dumps / sizeof dumps[0]; d++)
            if (k == dumps[d].k)
                dump(dumps[d].name);
    }
    CHECK(fits == cases);
    host.sensor_fails = false;
    regulate_off(false);
    s[S_RIGHTS] = RIGHTS_FREE;
    s[S_NETWORK] = NETWORK_NONE;
    s[S_ALARM1] = 0;
    agni_settings_write(s);

    /* the alarms: Monday to Friday at 6:00, Saturday and Sunday at 8:00, Prague's time; the clock's
     * one wake at the nearer; the front light blinks at 10 %; a press snoozes the ring for 10
     * minutes and does nothing else, a press held 2 s stops it; with the snooze off a press stops
     * it; 10 minutes at most */
    const uint32_t mon6 = 850539600u;              /* 2026-12-14, a Monday, 06:00 local */
    s[S_ZONE] = 1;
    s[S_SUMMER] = 1;
    s[S_ALARM1] = 1;
    s[S_ALARM1_DAYS] = 0x1F;
    s[S_ALARM1_HOUR] = 6;
    s[S_ALARM1_MIN] = 0;
    s[S_ALARM2] = 1;
    s[S_ALARM2_DAYS] = 0x60;
    s[S_ALARM2_HOUR] = 8;
    s[S_ALARM2_MIN] = 0;
    s[S_SOUND] = 2;
    s[S_VOLUME] = 3;
    s[S_RING_LIGHT] = RING_LIGHT_BLINKS;
    s[S_SNOOZE] = 10;
    agni_settings_write(s);
    host.utc = mon6 - 30;
    agni_wake(AGNI_TICK);
    CHECK(host.alarm == mon6 && host.volume == 0);
    host.utc = mon6;
    agni_wake(AGNI_ALARM);
    CHECK(host.volume == 3 && host.sound == 2 && host.alarm == mon6 + 86400);
    CHECK(host.ring_light == RING_LIGHT_BLINKS && host.light == PORT_RING_LIGHT);
    tap(BUTTON_MENU, 1);
    CHECK(host.volume == 0 && !black(150, 33));     /* silent, and no menu */
    CHECK(host.alarm == mon6 + 600);                 /* snoozed */
    host.utc = mon6 + 600;
    agni_wake(AGNI_ALARM);
    CHECK(host.volume == 3 && host.alarm == mon6 + 86400);
    host.buttons = BUTTON_ESC;                        /* held: snoozed, then 2 s on stopped */
    agni_wake(AGNI_BUTTON);
    CHECK(host.volume == 0 && host.alarm == mon6 + 1200);
    run_ms(2000);
    CHECK(host.alarm == mon6 + 86400);
    host.buttons = 0;
    agni_wake(AGNI_BUTTON);
    run_ms(100);
    CHECK(!black(150, 33));
    s[S_SNOOZE] = 0;
    s[S_VOLUME] = VOLUME_RISING;
    s[S_RING_LIGHT] = RING_LIGHT_OFF;
    agni_settings_write(s);
    host.utc = mon6 + 86400;                         /* Tuesday: no snooze, a press stops it */
    agni_wake(AGNI_ALARM);
    CHECK(host.volume == VOLUME_RISING && host.light == 0);
    tap(BUTTON_MENU, 1);
    CHECK(host.volume == 0 && host.alarm == mon6 + 2 * 86400);
    host.utc = mon6 + 2 * 86400;                     /* Wednesday: 10 minutes, then silent */
    agni_wake(AGNI_ALARM);
    CHECK(host.volume == VOLUME_RISING);
    for (unsigned k = 0; k < 59; k++) {
        go(10);
        agni_wake(AGNI_TICK);
    }
    CHECK(host.volume == VOLUME_RISING);
    go(20);
    agni_wake(AGNI_TICK);
    CHECK(host.volume == 0 && host.ring_light == RING_LIGHT_OFF && host.light == 0);

    /* the sound chosen in the menu plays for 2 s, the light 10 % at most meanwhile */
    tap(BUTTON_MENU, 1);
    tap(BUTTON_DOWN, 5);
    tap(BUTTON_OK, 1);                               /* Alarms */
    tap(BUTTON_DOWN, 2);
    tap(BUTTON_OK, 1);                               /* the sound */
    CHECK(host.volume == VOLUME_RISING && host.sound == 2 && host.ring_light == PORT_LIGHT_CAPPED);
    CHECK(host.light <= PORT_RING_LIGHT);
    tap(BUTTON_UP, 1);
    CHECK(host.sound == 3);
    run_ms(2000);
    CHECK(host.volume == 0);
    tap(BUTTON_OK, 1);
    CHECK(agni_settings()[S_SOUND] == 3);
    tap(BUTTON_MENU, 1);
    CHECK(!black(150, 33));
    host.utc = mon6 + 4 * 86400 + 3600;              /* Friday 07:00: Saturday's 8:00 next */
    agni_wake(AGNI_TICK);
    CHECK(host.alarm == mon6 + 5 * 86400 + 7200);
    host.utc = 828014400u;                           /* 2026-03-28: Sunday's 8:00 in summer time */
    agni_wake(AGNI_TICK);
    CHECK(host.alarm == 828061200u + 5 * 3600);
    s[S_ALARM1] = s[S_ALARM2] = 0;
    agni_settings_write(s);
    agni_wake(AGNI_TICK);
    CHECK(host.alarm == 0);
    host.utc = mon6 + 6 * 3600;

    /* a Bluetooth listener: BTHome v2 in an advertisement once a minute, the packet's number one
     * more where it differs; at once where the set temperature changed; no reading, no
     * temperatures */
    {
        uint8_t keep[SETTINGS_SIZE];
        memcpy(keep, s, SETTINGS_SIZE);
        unsigned ads = host.ads;
        agni_wake(AGNI_TICK);
        CHECK(host.ads == ads);                               /* no listener, nothing sent */
        s[S_NETWORK] = NETWORK_LISTENER;
        agni_settings_write(s);
        host.ms += 10000;
        agni_wake(AGNI_TICK);
        const int32_t room = host.report[NET_ROOM], set = host.report[NET_SET];
        const int32_t rh = host.report[NET_HUMIDITY], mv = host.report[NET_CELLS_MV];
        const uint8_t packet = host.ad[9];
        const uint8_t want[26] = {
            0x02, 0x01, 0x06, 0x16, 0x16, 0xD2, 0xFC, 0x40, 0x00, packet,
            0x02, (uint8_t)room, (uint8_t)(room >> 8), 0x02, (uint8_t)set, (uint8_t)(set >> 8),
            0x03, (uint8_t)rh, (uint8_t)(rh >> 8), 0x0C, (uint8_t)mv, (uint8_t)(mv >> 8),
            0x10, host.report[NET_HEATING] != 0, 0x15, host.report[NET_CELLS] >= CELLS_WEAK};
        CHECK(room != NET_NONE && mv == host.cells_mv);
        CHECK(host.ads == ads + 1 && host.ad_n == 26 && memcmp(host.ad, want, 26) == 0);
        host.room_rh += 100;                                  /* a reading waits for the minute */
        for (unsigned k = 0; k < 5; k++) {
            host.ms += 10000;
            agni_wake(AGNI_TICK);
        }
        CHECK(host.ads == ads + 1);
        host.ms += 10000;
        agni_wake(AGNI_TICK);
        CHECK(host.ads == ads + 2 && host.ad[9] == (uint8_t)(packet + 1));
        CHECK(host.ad[17] == (uint8_t)host.room_rh && host.ad[18] == (uint8_t)(host.room_rh >> 8));
        for (unsigned k = 0; k < 6; k++) {
            host.ms += 10000;
            agni_wake(AGNI_TICK);
        }
        CHECK(host.ads == ads + 3 && host.ad[9] == (uint8_t)(packet + 1));  /* the same again */
        s[S_MODE] = MODE_SUN;                                 /* the set temperature: at once */
        s[S_SUN] = s[S_SUN] == 44 ? 46 : 44;
        agni_settings_write(s);
        host.ms += 10000;
        agni_wake(AGNI_TICK);
        CHECK(host.ads == ads + 4 && host.ad[9] == (uint8_t)(packet + 2));
        const int32_t sun = s[S_SUN] * 50;
        CHECK(host.report[NET_SET] == sun);
        CHECK(host.ad[14] == (uint8_t)sun && host.ad[15] == (uint8_t)(sun >> 8));
        host.sensor_fails = true;
        for (unsigned k = 0; k < 10; k++) {
            host.ms += 10000;
            agni_wake(AGNI_TICK);
        }
        CHECK(host.ad_n == 17 && host.ad[3] == 13 && host.ad[10] == 0x0C);  /* no reading */
        host.sensor_fails = false;
        host.room_rh -= 100;
        for (unsigned k = 0; k < 7; k++) {
            host.ms += 10000;
            agni_wake(AGNI_TICK);
        }
        CHECK(host.ad_n == 26 && host.ad[10] == 0x02);
        ads = host.ads;
        memcpy(s, keep, SETTINGS_SIZE);
        agni_settings_write(s);
        host.ms += 60000;
        agni_wake(AGNI_TICK);
        CHECK(host.ads == ads);
    }

    /* the network's items: the gateway's writes held to its column and to the ranges; the values
     * reported as they change; Z stored, chosen, run, and kept through a restart by its copy */
    agni_wake(AGNI_TICK);
    unsigned before_reports = host.reports;
    agni_wake(AGNI_TICK);
    CHECK(host.reports == before_reports);                    /* nothing changed, nothing sent */
    CHECK(host.report[NET_HUMIDITY] == host.room_rh && host.report[NET_SCHEDULE] == 0);
    CHECK(!net_write(NET_ROOM, 2000) && !net_write(NET_SET, 2200));  /* a reading; not in Z */
    CHECK(net_write(NET_SNOWFLAKE, 820) && agni_settings()[S_SNOW] == 16);  /* 8 C, its step */
    CHECK(!net_write(NET_SNOWFLAKE, 1800) && agni_settings()[S_SNOW] == 16);
    CHECK(host.report[NET_OCCUPIED] == 1 && host.report[NET_CELLS_PCT] == 100);
    CHECK(!net_write(NET_ZONE, 15) && net_write(NET_ZONE, 1));
    CHECK(!net_write(NET_PROGRAM, RUNS_T));
    const change_t week[] = {{6 * 60 + 30, 2150}, {22 * 60, 1800}};
    const change_t wrong[] = {{22 * 60, 1800}, {6 * 60, 2150}};
    CHECK(net_schedule(0x03, 2, week) && !net_schedule(0x01, 2, wrong));
    CHECK(agni_settings()[S_PROGRAM] != RUNS_Z);              /* only stored */
    CHECK(net_write(NET_SCHEDULE, 1) && agni_settings()[S_PROGRAM] == RUNS_Z);
    agni_wake(AGNI_TICK);                                      /* Monday 12:00: 21.5 C since 6:30 */
    CHECK(agni_set() == 2150 && host.report[NET_SCHEDULE] == 1 && host.report[NET_SET] == 2150);
    CHECK(net_write(NET_SET, 2300));
    agni_wake(AGNI_TICK);
    CHECK(agni_set() == 2300 && host.report[NET_SET] == 2300);
    CHECK(net_write(NET_SCHEDULE, 0));
    agni_wake(AGNI_TICK);
    CHECK(agni_set() == 2300 && host.report[NET_SCHEDULE] == 0);
    host.utc = mon6 + 18 * 3600 + 5;                           /* the day closes: Z's copy */
    agni_wake(AGNI_TICK);
    agni_wake(AGNI_START);
    CHECK(agni_gateway()->day[1][0].value == 2150);
    CHECK(agni_gateway()->day[2][0].minute == CHANGE_NONE);
    CHECK(net_write(NET_TIME, (int32_t)host.utc + 60) && clock_known());
    agni_factory_reset();
    agni_wake(AGNI_START);
    CHECK(programs_empty(agni_gateway()));
    CHECK(net_schedule(0x03, 2, week));                       /* the cover off: Z's copy */
    host.lid = true;
    agni_wake(AGNI_LID);
    host.lid = false;
    agni_wake(AGNI_START);
    CHECK(agni_gateway()->day[1][0].value == 2150);
    agni_factory_reset();
    agni_wake(AGNI_START);

    /* Thread only where the version carries it; a change of network empties Z */
    uint8_t net[SETTINGS_SIZE];
    memcpy(net, agni_settings(), SETTINGS_SIZE);
    const uint8_t was = net[S_NETWORK];
    net[S_NETWORK] = NETWORK_THREAD;
    CHECK(!agni_settings_write(net));                          /* not carried */
    host.fitted |= FITTED_THREAD;
    CHECK(net_schedule(0x03, 2, week) && !programs_empty(agni_gateway()));
    CHECK(agni_settings_write(net) && programs_empty(agni_gateway()));
    net[S_NETWORK] = was;
    CHECK(agni_settings_write(net));
    host.fitted &= (uint8_t)~FITTED_THREAD;

    /* what the port found, kept with the settings, through a restart and a factory reset */
    agni_find(FITTED_FUNCTION | FITTED_DCF77 | FOUND_DROP_HIGH);
    agni_wake(AGNI_START);
    CHECK(agni_found() == (FITTED_FUNCTION | FITTED_DCF77 | FOUND_DROP_HIGH));
    agni_factory_reset();
    agni_wake(AGNI_START);
    CHECK(agni_found() == (FITTED_FUNCTION | FITTED_DCF77 | FOUND_DROP_HIGH));
    agni_find(0);

    /* the reset button behind the cells' cover: held 5 s, a factory reset */
    memcpy(s, agni_settings(), SETTINGS_SIZE);
    s[S_ZONE] = 3;
    agni_settings_write(s);
    press(BUTTON_RESET, 4800);
    CHECK(agni_settings()[S_ZONE] == 3);
    press(BUTTON_RESET, 5100);
    CHECK(agni_settings()[S_ZONE] == 1);
    s[S_ZONE] = 3;                        /* the front off, the unit asleep: that button alone */
    agni_settings_write(s);
    host.lid = true;
    agni_wake(AGNI_LID);
    press(BUTTON_MENU, 6000);
    CHECK(!host.window && agni_settings()[S_ZONE] == 3);
    press(BUTTON_RESET, 4800);
    CHECK(agni_settings()[S_ZONE] == 3);
    press(BUTTON_RESET, 5100);
    CHECK(agni_settings()[S_ZONE] == 1 && host.wake_in == 0);
    s[S_ZONE] = 3;                        /* a port that sleeps without the core calls this */
    agni_settings_write(s);
    agni_reset_asleep();
    CHECK(agni_settings()[S_ZONE] == 1);
    host.lid = false;
    host.asleep = false;
    agni_wake(AGNI_LID);

    /* the room's sensor: a reading that fails keeps the last one and shows the fault; three in a
     * row, or none since the start, and the output is off until one comes */
    int16_t room;
    host.cells_mv = 3200;
    host.radio_mv = 3190;
    host.pulse_mv = 3100;
    host.room_centi = 500;
    host.sensor_fails = true;
    host.lid = true;
    agni_wake(AGNI_LID);
    host.lid = false;
    agni_wake(AGNI_START);
    agni_wake(AGNI_TICK);
    CHECK(!host.relay && !agni_room(&room));          /* none since the start */
    host.sensor_fails = false;
    go(10);
    agni_wake(AGNI_TICK);
    CHECK(host.relay && agni_room(&room) && room == 500);
    host.sensor_fails = true;
    for (unsigned i = 0; i < 2; i++) {
        go(10);
        agni_wake(AGNI_TICK);
        CHECK(host.relay && !agni_room(&room) && room == 500);  /* the last one holds */
    }
    go(10);
    agni_wake(AGNI_TICK);
    CHECK(!host.relay);                               /* the third: off */
    host.sensor_fails = false;
    go(10);
    agni_wake(AGNI_TICK);
    CHECK(host.relay);
    host.room_centi = 2147;

    /* the cells' own values keep the room's temperature, from the first ones on, and are taken
     * anew after every opening of the cover */
    host.lid = true;
    agni_wake(AGNI_LID);
    host.pulse_mv = 3050;
    host.lid = false;
    agni_wake(AGNI_LID);
    CHECK(cells_own().coil_mv == 3050 && cells_own().centi == 2147);
    host.pulse_mv = 3100;

    /* the raise and the open window run by the unit's time: the clock set back or on changes
     * neither */
    go(10);
    agni_wake(AGNI_TICK);
    agni_raise();
    CHECK(agni_raised());
    clock_set(port_clock() + 3 * 3600u);
    agni_wake(AGNI_TICK);
    CHECK(agni_raised());
    go(7200);
    agni_wake(AGNI_TICK);
    CHECK(!agni_raised());

    /* the gateway's hold: its time in whole hours, the set temperature kept as it is and no
     * higher, ended by the gateway or by its time */
    const int16_t held = agni_set();
    CHECK(!net_write(NET_HOLD_MIN, 90) && !net_write(NET_HOLD_MIN, 1500));
    CHECK(net_write(NET_HOLD_MIN, 180) && agni_settings()[S_RAISE_HOURS] == 3);
    CHECK(net_write(NET_HOLD, 1) && agni_raised() && agni_set() == held);
    agni_wake(AGNI_TICK);
    CHECK(host.report[NET_HOLD] == 1 && host.report[NET_HOLD_MIN] == 180);
    CHECK(net_write(NET_HOLD, 0) && !agni_raised());
    CHECK(net_write(NET_HOLD_MIN, 120));

    /* a holiday of 3 days at 12 C: the day it ends kept, its temperature held, the arrows
     * changing it; the program again from the start of that day */
    {
        uint16_t y;
        uint8_t m, dd;
        const uint8_t *now_s = agni_settings();
        const uint32_t l = clock_local_s(port_clock(), (int8_t)now_s[S_ZONE], now_s[S_SUMMER]);
        clock_date((l / 86400u + 3u) * 86400u, &y, &m, &dd);
        tap(BUTTON_MENU, 1);
        tap(BUTTON_DOWN, 1);
        tap(BUTTON_OK, 1);                /* Holiday: its days, 7 as they come */
        tap(BUTTON_DOWN, 4);
        dump("holiday-row");
        tap(BUTTON_OK, 2);                /* its temperature as it comes, and the start */
        CHECK(agni_settings()[S_MODE] == MODE_HOLIDAY && !black(150, 33));
        CHECK(agni_settings()[S_HOLIDAY_DAY] == dd && agni_settings()[S_HOLIDAY_MONTH] == m);
        CHECK(agni_settings()[S_HOLIDAY_YEAR] == y - 2000 && agni_settings()[S_HOLIDAY_DAYS] == 3);
        agni_wake(AGNI_TICK);
        CHECK(agni_set() == 1200);
        dump("holiday");
        tap(BUTTON_UP, 2);
        CHECK(agni_set() == 1250);
        go(86400u * 3u - l % 86400u - 60u);   /* a minute before that day */
        agni_wake(AGNI_TICK);
        CHECK(agni_settings()[S_MODE] == MODE_HOLIDAY && agni_set() == 1250);
        go(120);
        agni_wake(AGNI_TICK);
        CHECK(agni_settings()[S_MODE] == MODE_PROGRAM && agni_set() != 1250);
    }

    /* the zone: -12 to +14 hours */
    memcpy(s, agni_settings(), SETTINGS_SIZE);
    s[S_ZONE] = 14;
    CHECK(settings_check(s) == -1);
    s[S_ZONE] = 15;
    CHECK(settings_check(s) == S_ZONE);
    s[S_ZONE] = (uint8_t)-12;
    CHECK(settings_check(s) == -1);
    s[S_ZONE] = (uint8_t)-13;
    CHECK(settings_check(s) == S_ZONE);

    /* the gateway's program: Z, and T on Thread, the one going over to the other with the
     * network; the other network's refused; T's set temperature written while T runs */
    memcpy(s, agni_settings(), SETTINGS_SIZE);
    s[S_PROGRAM] = RUNS_T;
    CHECK(!agni_settings_write(s));
    s[S_PROGRAM] = RUNS_Z;
    CHECK(agni_settings_write(s) && net_program() == RUNS_Z);
    host.fitted |= FITTED_THREAD;
    s[S_NETWORK] = NETWORK_THREAD;
    CHECK(agni_settings_write(s));
    CHECK(agni_settings()[S_PROGRAM] == RUNS_T && net_program() == RUNS_T);
    CHECK(!net_write(NET_PROGRAM, RUNS_Z) && net_write(NET_PROGRAM, RUNS_WEEK));
    CHECK(!net_write(NET_SET, 2250));
    CHECK(net_write(NET_SCHEDULE, 1) && agni_settings()[S_PROGRAM] == RUNS_T);
    CHECK(net_write(NET_SET, 2250));
    agni_wake(AGNI_TICK);
    CHECK(agni_set() == 2250);
    memcpy(s, agni_settings(), SETTINGS_SIZE);
    s[S_NETWORK] = NETWORK_NONE;
    CHECK(agni_settings_write(s) && agni_settings()[S_PROGRAM] == RUNS_Z);
    host.fitted &= (uint8_t)~FITTED_THREAD;
    agni_factory_reset();

    /* cooling chosen in the snowflake's mode, which cooling has not: the moon takes its place */
    memcpy(s, agni_settings(), SETTINGS_SIZE);
    s[S_MODE] = MODE_SNOWFLAKE;
    CHECK(agni_settings_write(s));
    agni_wake(AGNI_TICK);
    CHECK(host.report[NET_OCCUPIED] == 0);  /* the snowflake's mode: not occupied */
    tap(BUTTON_MENU, 1);
    tap(BUTTON_UP, 5);
    tap(BUTTON_OK, 1);                    /* Use */
    tap(BUTTON_UP, 2);
    tap(BUTTON_OK, 1);
    CHECK(agni_settings()[S_OUTPUT] == OUTPUT_COOLING && agni_settings()[S_MODE] == MODE_MOON);
    tap(BUTTON_MENU, 1);
    agni_factory_reset();

    /* weak cells save the front light */
    memcpy(s, agni_settings(), SETTINGS_SIZE);
    s[S_LIGHT] = 1;
    s[S_BRIGHT] = 8;
    agni_settings_write(s);
    run_ms(20000);
    tap(BUTTON_ESC, 1);
    CHECK(host.light == 80);
    run_ms(20000);
    cells_pulse(true, 2290, port_clock());
    CHECK(cells_state() == CELLS_WEAK && host.light == 0);
    tap(BUTTON_ESC, 1);
    CHECK(host.light == 0);
    host.lid = true;
    agni_wake(AGNI_LID);
    host.lid = false;
    host.asleep = false;
    agni_wake(AGNI_LID);
    CHECK(cells_state() == CELLS_STRONG);
    agni_factory_reset();

    /* the clock lost: the time set from the menu leads on to the date, which confirms it; the
     * time runs on meanwhile, and the year starts at 2020 */
    host.clock_kept = false;
    host.utc = 0;
    agni_wake(AGNI_START);
    CHECK(!clock_known());
    tap(BUTTON_MENU, 1);
    tap(BUTTON_DOWN, 4);
    tap(BUTTON_OK, 2);                    /* Clock, Time: 01:00 where the zone is +1 */
    tap(BUTTON_UP, 6);
    tap(BUTTON_OK, 1);
    tap(BUTTON_UP, 5);
    tap(BUTTON_OK, 1);                    /* 07:05: the date follows */
    CHECK(!clock_known() && host.utc == 0);
    tap(BUTTON_UP, 15);
    tap(BUTTON_OK, 1);
    tap(BUTTON_DOWN, 1);
    tap(BUTTON_OK, 1);
    tap(BUTTON_UP, 6);
    tap(BUTTON_OK, 1);                    /* 16.12.2026 */
    const uint32_t set_to = clock_utc(2026, 12, 16, 7, 5, 1, true);
    CHECK(clock_known() && host.utc >= set_to + 4 && host.utc <= set_to + 6);
    tap(BUTTON_MENU, 1);
    host.clock_kept = true;

    /* DCF77, where fitted and switched on: at 3:00 each day; with the clock lost at the start and
     * each hour after; 5 minutes at most; the clock set when two minutes in a row agree */
    memcpy(s, agni_settings(), SETTINGS_SIZE);
    s[S_DCF77] = 1;
    agni_settings_write(s);
    const uint8_t fitted = host.fitted;
    host.fitted = 0;
    host.utc = clock_utc(2026, 12, 16, 3, 0, 1, true);
    agni_wake(AGNI_TICK);
    CHECK(!host.dcf77);                                        /* not fitted */
    host.fitted = FITTED_DCF77;
    host.utc -= 60;
    agni_wake(AGNI_TICK);
    CHECK(!host.dcf77);
    go(60);
    agni_wake(AGNI_TICK);
    CHECK(host.dcf77);                                         /* 3:00 */
    const uint32_t t = clock_utc(2026, 12, 16, 3, 3, 1, true);
    host.utc = t + 1234;                                       /* the clock off by 20 minutes */
    dcf77_send(t - 120, false, 0);                             /* begun within a minute: unused */
    dcf77_send(t - 60, false, 28);                             /* the minute's parity wrong */
    dcf77_send(t, false, 0);
    CHECK(host.dcf77 && host.utc == t + 1234);                 /* one good minute is not enough */
    dcf77_send(t + 60, false, 0);
    dcf77_edge(true, host.ms);
    CHECK(!host.dcf77 && host.utc == t + 60 && clock_known());
    host.utc = clock_utc(2026, 12, 16, 3, 4, 1, true);
    agni_wake(AGNI_TICK);
    CHECK(!host.dcf77);                                        /* once a day */
    go(86400);
    agni_wake(AGNI_TICK);
    CHECK(host.dcf77);
    for (unsigned k = 0; k < 30; k++) {                        /* nothing heard: 5 minutes */
        go(10);
        agni_wake(AGNI_TICK);
    }
    CHECK(!host.dcf77);
    host.clock_kept = false;                                   /* the clock lost: at once */
    host.utc = 0;
    agni_wake(AGNI_START);
    agni_wake(AGNI_TICK);
    CHECK(!clock_known() && host.dcf77);
    go(300);
    agni_wake(AGNI_TICK);
    CHECK(!host.dcf77);
    go(3290);
    agni_wake(AGNI_TICK);
    CHECK(!host.dcf77);
    go(10);
    agni_wake(AGNI_TICK);
    CHECK(host.dcf77);                                         /* an hour after */
    const uint32_t summer = clock_utc(2026, 7, 1, 0, 1, 1, true);
    dcf77_send(summer - 120, true, 0);
    dcf77_send(summer - 60, true, 0);
    dcf77_send(summer, true, 0);
    dcf77_edge(true, host.ms);
    CHECK(!host.dcf77 && host.utc == summer && clock_known());  /* CEST, a day back in UTC */
    host.clock_kept = true;
    host.fitted = fitted;
    s[S_DCF77] = 0;
    agni_settings_write(s);

    /* the USB cable: the window on it while it is in, no time limit, Bluetooth's ended and none
     * opened meanwhile; the cells not judged; out, the window ends and the cells are tested again,
     * here found bad */
    frames_open();
    CHECK(host.window);
    host.cable = true;
    agni_wake(AGNI_CABLE);
    CHECK(!host.window && frames_window());
    frames_open();
    CHECK(!host.window);
    go(700);
    agni_wake(AGNI_TICK);
    frames_closed();                      /* a late disconnect from Bluetooth */
    CHECK(frames_window());
    from = host.frames;
    to_unit(1, 8, 0, NULL, 0);
    CHECK(gathered(from, 8, item, sizeof item) == 37);
    const uint16_t rest = cells_rest_mv(), cells_mv = host.cells_mv, radio_mv = host.radio_mv;
    host.cells_mv = host.radio_mv = 1500;
    go(AGNI_TICK_S);
    agni_wake(AGNI_TICK);
    CHECK(cells_rest_mv() == rest && !cells_spent() && !host.asleep);
    host.cable = false;
    agni_wake(AGNI_CABLE);
    CHECK(!frames_window() && cells_state() == CELLS_BAD && host.asleep);
    host.cells_mv = cells_mv;             /* new cells: the cover off and on */
    host.radio_mv = radio_mv;
    host.lid = true;
    agni_wake(AGNI_LID);
    host.lid = false;
    host.asleep = false;
    agni_wake(AGNI_LID);
    CHECK(!cells_spent() && !host.asleep);

    /* never asleep with the relay switched on. Heating on the cable, its cells run down, the cable
     * out: the relay reset first, once a minute while the pulses are cut, and only then asleep */
    const int16_t warm = host.room_centi;
    host.room_centi = 400;
    agni_wake(AGNI_TICK);
    host.cable = true;
    agni_wake(AGNI_CABLE);
    agni_wake(AGNI_TICK);
    CHECK(host.relay);
    host.radio_mv = 1900;
    host.cut = true;
    host.cable = false;
    agni_wake(AGNI_CABLE);
    CHECK(cells_state() == CELLS_BAD && host.relay && !host.asleep);
    pulses = host.pulses;
    go(50);
    agni_wake(AGNI_TICK);
    CHECK(host.pulses == pulses);
    host.cut = false;
    go(10);
    agni_wake(AGNI_TICK);
    CHECK(host.pulses == pulses + 1 && !host.relay && host.asleep);
    host.asleep = false;                  /* a restart takes bad back: no pulse, asleep */
    agni_wake(AGNI_START);
    CHECK(cells_state() == CELLS_BAD && host.pulses == pulses + 1 && host.asleep);

    /* the cable out with the relay reset: the cells pass the radio's load, and the first switching
     * on finds them bad */
    good_cells();
    host.room_centi = 3000;
    agni_wake(AGNI_TICK);
    host.cable = true;
    agni_wake(AGNI_CABLE);
    host.cable = false;
    agni_wake(AGNI_CABLE);
    CHECK(!host.relay && !cells_spent());
    host.pulse_mv = 2500;
    host.room_centi = 400;
    agni_wake(AGNI_TICK);
    CHECK(cells_state() == CELLS_BAD && !host.relay && host.asleep);

    /* a restart while it heats, the cells failing under the radio's load */
    good_cells();
    agni_wake(AGNI_TICK);
    CHECK(host.relay);
    host.radio_mv = 2050;
    agni_wake(AGNI_START);
    CHECK(cells_state() == CELLS_BAD && !host.relay && host.asleep);
    good_cells();

    /* the cover off while it heats: the reset's dip is the old cells', and new ones do not start
     * as weak for it */
    agni_wake(AGNI_TICK);
    CHECK(host.relay && cells_state() == CELLS_STRONG);
    host.pulse_mv = 2200;
    host.lid = true;
    agni_wake(AGNI_LID);
    CHECK(!host.relay && host.asleep);
    host.pulse_mv = 3100;
    host.lid = host.asleep = false;
    agni_wake(AGNI_START);
    CHECK(cells_state() == CELLS_STRONG && !host.asleep);

    /* that reset cut: awake and tried again at each tick, asleep only once one is whole */
    agni_wake(AGNI_TICK);
    CHECK(host.relay);
    host.cut = true;
    host.lid = true;
    agni_wake(AGNI_LID);
    CHECK(host.relay && !host.asleep);
    go(10);
    agni_wake(AGNI_TICK);
    CHECK(host.relay && !host.asleep);
    host.cut = false;
    go(10);
    agni_wake(AGNI_TICK);
    CHECK(!host.relay && host.asleep);
    good_cells();
    host.room_centi = warm;

    /* a start with the front off, made with the cable in alone: the relay reset, the core asleep,
     * the window on the cable, the cells not tested; the cable out, the window ends */
    host.lid = host.cable = true;
    host.radio_mv = 1500;
    agni_wake(AGNI_START);
    CHECK(host.asleep && !host.relay && frames_window() && !host.window);
    CHECK(cells_state() == CELLS_STRONG);
    host.cable = false;
    agni_wake(AGNI_CABLE);
    CHECK(!frames_window() && !cells_spent());
    host.radio_mv = radio_mv;
    host.lid = false;
    host.asleep = false;
    agni_wake(AGNI_LID);
    CHECK(!cells_spent() && !host.asleep);

    /* asleep with the cells spent: the screen cleared, no wakes */
    ui_sleep();
    unsigned ink = 0;
    for (unsigned y = 0; y < 240; y++)
        for (unsigned x = 0; x < 38; x++)
            ink += host.lcd[y][x] != 0;
    CHECK(ink == 0 && host.wake_in == 0);

    /* the boot log: a start's copies, the newest counting; a fall closed by the next start, from
     * what the RAM kept or from the flash alone; the ring keeping the last 64 starts at least */
    {
        static boot_kept_t kept;
        uint8_t raw[BOOTLOG_BYTES];
        struct bootlog r[5];
        unsigned at = 0, n = 0;

        host.ms = 1000;
        boot_begin(0, BOOT_FELL_NONE, &kept, BOOT_ZIGBEE, true, 20);   /* start 1, a power-on */
        host.ms += 5;
        boot_step(BOOT_CLOCK, BOOTLOG_GOOD, 0);
        host.ms += 3;
        boot_step(BOOT_USB, BOOTLOG_ERROR, 5);
        boot_done();
        while (boot_next(&at, raw))
            n++;
        CHECK(n == 1 && bootlog_unpack(raw, &r[0]) == 0);
        CHECK(r[0].number == 1 && r[0].first_run && r[0].confirmed && r[0].fw[1] == 9);
        CHECK((r[0].step[BOOT_CLOCK] & 8191u) == 5 && r[0].step[BOOT_USB] >> 13 == BOOTLOG_ERROR);
        CHECK(r[0].err == 5 && r[0].step[BOOT_RADIO] >> 13 == BOOTLOG_NOT_REACHED);
        CHECK(r[0].took_10ms == 1 && r[0].temp_c == 20 && r[0].own[0] == BOOT_ZIGBEE);
        boot_ran(42);
        boot_fault(3, 0x1234u);
        boot_begin(1u << 6, BOOTLOG_END_RESTART, &kept, BOOT_ZIGBEE, true, 21);  /* a soft reset */
        boot_step(BOOT_CLOCK, BOOTLOG_GOOD, 0);  /* start 2 falls in its second step */
        boot_begin(1u << 6, BOOTLOG_END_RESTART, &kept, BOOT_ZIGBEE, true, 21);  /* start 3 */
        boot_off(BOOTLOG_END_CELL);
        host.ms += 7000;
        boot_end(0);
        boot_begin(0, BOOT_FELL_NONE, &kept, BOOT_ZIGBEE, true, 21);   /* start 4, a power-on */
        memset(&kept, 0, sizeof kept);                                 /* the watchdog's reset */
        boot_begin(1u << 1, BOOTLOG_END_WATCHDOG, &kept, BOOT_THREAD, true, 22);  /* start 5 */
        at = n = 0;
        while (boot_next(&at, raw) && n < 5)
            n += bootlog_unpack(raw, &r[n]) == 0;
        CHECK(n == 5 && r[3].number == 4 && r[3].end == BOOTLOG_END_WATCHDOG);
        CHECK(r[4].number == 5 && r[4].first_run && r[4].end == BOOTLOG_END_UNKNOWN);
        CHECK(r[0].end == BOOTLOG_END_FAULT && r[0].fatal == 3 && r[0].pc == 0x1234u);
        CHECK(r[0].ran_s == 42 && r[0].took_10ms == 1);
        CHECK(r[1].number == 2 && r[1].end == BOOTLOG_END_RESTART && !r[1].first_run);
        CHECK(r[1].step[BOOT_USB] >> 13 == BOOTLOG_TIMEOUT && r[1].took_10ms == 0);
        CHECK(r[2].number == 3 && r[2].end == BOOTLOG_END_CELL && r[2].ran_s == 7);
        uint32_t last = 0;
        for (unsigned k = 0; k < 100; k++) {  /* 100 starts more, each written three times */
            boot_begin(0, BOOT_FELL_NONE, &kept, BOOT_THREAD, true, 22);
            boot_done();
            boot_end(BOOTLOG_END_SWITCH);
        }
        at = n = 0;
        bool order = true;
        while (boot_next(&at, raw)) {
            order = order && bootlog_unpack(raw, &r[0]) == 0 && (!n || r[0].number == last + 1);
            last = r[0].number;
            n++;
        }
        CHECK(order && n >= 64 && last == 105 && r[0].end == BOOTLOG_END_SWITCH);
    }

    printf(failed ? "test_core: %d failed\n" : "test_core: OK\n", failed);
    return failed != 0;
}
