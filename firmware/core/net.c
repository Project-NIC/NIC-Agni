/* The network's items (PRINCIPLE.md, The settings, The network): what the gateway writes, held
 * to the column "from the gateway" and to each setting's range, a temperature taken to its
 * setting's step; what the unit reports, handed to the port whenever it changes, so that the
 * stack reports it Zigbee's own way; and Z, kept in RAM, written to its page where it changed when
 * the day closes, the cells' cover comes off or the cells turn weak. */
#include "net.h"

#include <string.h>

#include "agni.h"
#include "cells.h"
#include "clock.h"
#include "crc32.h"
#include "events.h"
#include "regulate.h"
#include "settings.h"
#include "ui.h"
#include "../port/port.h"

/* Z's copy: the program, whether it runs, zeros to a multiple of 16 B (the least the WBA5MMG's
 * flash writes) with the CRC-32 of what goes before it at the end. */
#define COPY_SIZE ((sizeof(program_t) + 8u + 15u) & ~15u)

static program_t z;
static bool runs, changed;
static uint32_t day;  /* the local day of the last reading, to see it close */
static int32_t last[NET_ITEMS];
static bool sent[NET_ITEMS];
static uint8_t on;    /* the network the events' log has the unit on (enum network), none off */

/* A Bluetooth listener's advertisement: the last one sent, when, the packet's number, and what
 * goes at once where it changes: the set temperature, the output and the cells low. */
#define AD_MAX 26u
static uint8_t ad_last[AD_MAX], ad_n, packet, ad_bits;
static uint32_t ad_ms;
static int32_t ad_set;
static bool ad_any;

static void p32(uint8_t *p, uint32_t v)
{
    for (unsigned k = 0; k < 4; k++)
        p[k] = (uint8_t)(v >> 8 * k);
}

static uint32_t g32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void save(void)
{
    static uint8_t b[COPY_SIZE];
    memset(b, 0, sizeof b);
    memcpy(b, &z, sizeof z);
    b[sizeof z] = runs;
    p32(b + COPY_SIZE - 4, crc32(0, b, COPY_SIZE - 4));
    port_flash_erase(REGION_GATEWAY, 0);
    port_flash_write(REGION_GATEWAY, 0, b, COPY_SIZE);
    changed = false;
}

void net_keep(void)
{
    port_network_keep();
    if (changed)
        save();
}

void net_start(void)
{
    static uint8_t b[COPY_SIZE];
    programs_clear(&z);
    runs = changed = false;
    day = 0;
    on = events_network();
    memset(sent, 0, sizeof sent);
    ad_any = false;
    packet = 0;
    if (port_flash_read(REGION_GATEWAY, 0, b, COPY_SIZE)
        && crc32(0, b, COPY_SIZE - 4) == g32(b + COPY_SIZE - 4)) {
        memcpy(&z, b, sizeof z);
        runs = b[sizeof z] != 0;
    }
}

void net_clear(void)
{
    programs_clear(&z);
    runs = changed = false;
    port_flash_erase(REGION_GATEWAY, 0);
}

/* The network joined or left, into the events: a joining after the unit was off one, and each
 * leaving; a kept network found again after a start or a lost parent writes nothing. */
static void joined(void)
{
    const uint8_t net = agni_settings()[S_NETWORK];
    if (on == NETWORK_NONE && (net == NETWORK_ZIGBEE || net == NETWORK_THREAD)
        && port_network_joined()) {
        on = net;
        events_add_value(EVENT_NETWORK, net);
    }
}

void net_left(void)
{
    if (on != NETWORK_NONE) {
        on = NETWORK_NONE;
        events_add_value(EVENT_NETWORK, NETWORK_NONE);
    }
}

void net_leave(void)
{
    port_network_leave();
    net_left();
    net_clear();
}

uint8_t net_program(void)
{
    return agni_settings()[S_NETWORK] == NETWORK_THREAD ? RUNS_T : RUNS_Z;
}

const program_t *net_z(void) { return &z; }
bool net_z_runs(void) { return runs; }

static bool in_z(void)  /* the gateway's program running: Z, or T on Thread */
{
    const uint8_t *s = agni_settings();
    return s[S_MODE] == MODE_PROGRAM && s[S_PROGRAM] == net_program();
}

/* What an item holds now. */
static int32_t value(net_item_t item)
{
    const uint8_t *s = agni_settings();
    int16_t c;
    switch (item) {
    case NET_ROOM: return agni_room(&c) ? c : NET_NONE;
    case NET_HUMIDITY: return agni_room(&c) ? agni_rh_centi() : NET_NONE;
    case NET_HEATING: return regulate_heating() && s[S_OUTPUT] != OUTPUT_THERMOMETER;
    case NET_CELLS: return (int32_t)cells_state();
    case NET_CELLS_MV: return cells_rest_mv();
    case NET_CELLS_PCT: {
        const enum cells_state c = cells_state();
        return c == CELLS_STRONG ? 100 : c == CELLS_MEDIUM ? 50 : c == CELLS_WEAK ? 10 : 0;
    }
    case NET_OCCUPIED: return s[S_MODE] != MODE_SNOWFLAKE;
    case NET_SET: return agni_set();
    case NET_SCHEDULE: return in_z() && runs;
    case NET_HOLD: return agni_raised();
    case NET_HOLD_MIN: return s[S_RAISE_HOURS] * 60;
    case NET_PROGRAM: return s[S_PROGRAM];
    case NET_SNOWFLAKE: return s[S_SNOW] * 50;
    case NET_LOWEST: return s[S_LOWEST] * 50;
    case NET_HIGHEST: return s[S_HIGHEST] * 50;
    case NET_RIGHTS: return s[S_RIGHTS];
    case NET_UNITS: return s[S_UNITS];
    case NET_ZONE: return (int8_t)s[S_ZONE];
    case NET_OUTPUT: return s[S_OUTPUT];
    default: return NET_NONE;
    }
}

/* --- a Bluetooth listener: BTHome v2 in an advertisement (PRINCIPLE.md, The network) -------- */

#define AD_PACKET 9u       /* where the packet's number lies */
#define LISTENER_MS 60000u /* the advertisement once a minute */

static uint8_t *two(uint8_t *p, uint8_t number, int32_t v)
{
    *p++ = number;
    *p++ = (uint8_t)v;
    *p++ = (uint8_t)((uint32_t)v >> 8);
    return p;
}

/* The flags; service data under BTHome's identifier 0xFCD2 with the device byte 0x40: version 2,
 * not encrypted, sent regularly; then the values, each after its number, in the rising order of
 * the numbers as BTHome asks (bthome.io): 0x00 the packet's number, 0x02 the room's and then the
 * set temperature by 0.01 C, 0x03 the humidity by 0.01 %, 0x0C the cells' voltage at rest in mV,
 * 0x10 the output, 0x15 the cells low: weak, empty or bad. BTHome has no value for no reading:
 * the two temperatures and the humidity are left out while the sensor gives none. */
static unsigned advertisement(uint8_t *ad)
{
    uint8_t *p = ad;
    const int32_t room = value(NET_ROOM);
    *p++ = 2;
    *p++ = 0x01;
    *p++ = 0x06;
    uint8_t *const len = p++;
    *p++ = 0x16;
    *p++ = 0xD2;
    *p++ = 0xFC;
    *p++ = 0x40;
    *p++ = 0x00;
    *p++ = packet;
    if (room != NET_NONE) {
        p = two(p, 0x02, room);
        p = two(p, 0x02, value(NET_SET));
        p = two(p, 0x03, value(NET_HUMIDITY));
    }
    p = two(p, 0x0C, value(NET_CELLS_MV));
    *p++ = 0x10;
    *p++ = value(NET_HEATING) != 0;
    *p++ = 0x15;
    *p++ = value(NET_CELLS) >= (int32_t)CELLS_WEAK;
    *len = (uint8_t)(p - len - 1);
    return (unsigned)(p - ad);
}

/* Once a minute, and at once where the set temperature, the output or the cells' low changed, or
 * now. The readings change by a digit at almost every reading and go with the minute's. The
 * packet's number is one more wherever the advertisement differs from the last one sent. */
static void listener(bool now)
{
    uint8_t ad[AD_MAX];
    if (agni_settings()[S_NETWORK] != NETWORK_LISTENER) {
        ad_any = false;
        return;
    }
    const unsigned n = advertisement(ad);
    const int32_t set = value(NET_SET);
    const uint8_t bits = (uint8_t)(ad[n - 3u] << 1 | ad[n - 1u]);  /* the output, the cells low */
    if (ad_any && set == ad_set && bits == ad_bits && !now
        && port_ms() - ad_ms + AGNI_TICK_S * 500u < LISTENER_MS)
        return;
    if (!ad_any || n != ad_n || memcmp(ad, ad_last, n) != 0)
        ad[AD_PACKET] = ++packet;
    memcpy(ad_last, ad, n);
    ad_n = (uint8_t)n;
    ad_set = set;
    ad_bits = bits;
    ad_any = true;
    ad_ms = port_ms();
    port_advertise(ad, n);
}

void net_last(void)
{
    port_report(NET_CELLS, (int32_t)cells_state());
    port_report(NET_CELLS_PCT, value(NET_CELLS_PCT));
    listener(true);
}

void net_tick(void)
{
    joined();
    for (unsigned i = 0; i < NET_TIME; i++) {
        const int32_t v = value((net_item_t)i);
        if (!sent[i] || v != last[i]) {
            last[i] = v;
            sent[i] = true;
            port_report((net_item_t)i, v);
        }
    }
    listener(false);
    if (!clock_known())
        return;
    const uint8_t *s = agni_settings();
    const uint32_t today = clock_local_s(port_clock(), (int8_t)s[S_ZONE], s[S_SUMMER]) / 86400u;
    if (day && today != day && changed)  /* the day closed */
        save();
    day = today;
}

/* A setting from the gateway, through the same check as the menu's and the phone's. */
static bool set(unsigned at, int32_t v)
{
    static uint8_t s[SETTINGS_SIZE];  /* too large for the stack */
    if (v < 0 || v > 255)
        return false;
    memcpy(s, agni_settings(), SETTINGS_SIZE);
    if (at == S_PROGRAM && v == net_program())
        s[S_MODE] = MODE_PROGRAM;  /* the gateway chooses its program to run it */
    s[at] = (uint8_t)v;
    return agni_settings_write(s);
}

static int32_t step(int32_t centi, int32_t by) { return centi < 0 ? -1 : (centi + by / 2) / by; }

bool net_write(net_item_t item, int32_t v)
{
    bool ok;
    switch (item) {
    case NET_SET:
        ok = in_z() && v >= 500 && v <= 3000;
        if (ok)
            agni_set_by_gateway((int16_t)v);
        break;
    case NET_SCHEDULE:  /* the gateway chooses its program: 1 with its schedule, 0 held */
        if (v != 0 && v != 1)
            return false;
        ok = set(S_PROGRAM, net_program());
        if (ok && runs != (v == 1)) {
            runs = v == 1;
            changed = true;
        }
        break;
    case NET_HOLD:
        ok = v == 0 || v == 1;
        if (ok)
            agni_hold(v == 1);
        break;
    case NET_HOLD_MIN:
        ok = v >= 60 && v <= 1440 && v % 60 == 0 && set(S_RAISE_HOURS, v / 60);
        break;
    case NET_PROGRAM: ok = set(S_PROGRAM, v); break;
    case NET_SNOWFLAKE: ok = set(S_SNOW, step(v, 50)); break;
    case NET_LOWEST: ok = set(S_LOWEST, step(v, 50)); break;
    case NET_HIGHEST: ok = set(S_HIGHEST, step(v, 50)); break;
    case NET_RIGHTS: ok = set(S_RIGHTS, v); break;
    case NET_UNITS: ok = set(S_UNITS, v); break;
    case NET_ZONE: ok = v >= -12 && v <= 14 && set(S_ZONE, (uint8_t)(int8_t)v); break;
    case NET_OUTPUT: ok = set(S_OUTPUT, v); break;
    case NET_TIME:
        ok = v > 0;
        if (ok)
            clock_set((uint32_t)v);
        break;
    case NET_IDENTIFY:
        ok = v >= 0 && v <= UINT16_MAX;
        if (ok)
            ui_identify((uint16_t)v);
        break;
    default: return false;  /* the readings are only reported */
    }
    return ok;  /* reported again at the next reading */
}

bool net_schedule(uint8_t days, uint8_t n, const change_t *changes)
{
    if (n > PER_DAY || !(days & 0x7F))
        return false;
    for (unsigned i = 0; i < n; i++)
        if (changes[i].minute >= 1440u || changes[i].value < 500 || changes[i].value > 3000
            || (i && changes[i].minute <= changes[i - 1].minute))
            return false;
    for (unsigned d = 0; d < 7; d++) {
        if (!(days >> d & 1))
            continue;
        for (unsigned i = 0; i < PER_DAY; i++)
            if (i < n)
                z.day[d][i] = changes[i];
            else {
                z.day[d][i].minute = CHANGE_NONE;
                z.day[d][i].value = 0;
            }
    }
    changed = true;
    return true;
}

void net_schedule_clear(void)
{
    programs_clear(&z);
    changed = true;
}
