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
#define COPY_SIZE ((sizeof(gw_program_t) + 8u + 15u) & ~15u)

static gw_program_t z;
static bool runs, changed;
static uint32_t day;  /* the local day of the last reading, to see it close */
static int32_t last[NET_ITEMS];
static bool sent[NET_ITEMS];
static uint8_t on;    /* the network the events' log has the unit on (enum network), none off */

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
    return agni_settings()[S_NETWORK] == NETWORK_THREAD ? PROGRAM_T : PROGRAM_Z;
}

const gw_program_t *net_z(void) { return &z; }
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
    case NET_SET: return agni_set();
    case NET_SCHEDULE: return in_z() && runs;
    case NET_MODE: return s[S_MODE];
    case NET_PROGRAM: return s[S_PROGRAM];
    case NET_SNOWFLAKE: return s[S_SNOW] * 50;
    case NET_HYSTERESIS: return s[S_HYST] * 5;
    case NET_LOWEST: return s[S_LOWEST] * 50;
    case NET_HIGHEST: return s[S_HIGHEST] * 50;
    case NET_RIGHTS: return s[S_RIGHTS];
    case NET_UNITS: return s[S_UNITS];
    case NET_ZONE: return (int8_t)s[S_ZONE];
    case NET_SUMMER: return s[S_SUMMER];
    case NET_OPEN_WINDOW: return s[S_WINDOW];
    case NET_OUTPUT: return s[S_OUTPUT];
    default: return NET_NONE;
    }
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
    uint8_t s[SETTINGS_SIZE];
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
    case NET_MODE: ok = set(S_MODE, v); break;
    case NET_PROGRAM: ok = set(S_PROGRAM, v); break;
    case NET_SNOWFLAKE: ok = set(S_SNOW, step(v, 50)); break;
    case NET_HYSTERESIS: ok = set(S_HYST, step(v, 5)); break;
    case NET_LOWEST: ok = set(S_LOWEST, step(v, 50)); break;
    case NET_HIGHEST: ok = set(S_HIGHEST, step(v, 50)); break;
    case NET_RIGHTS: ok = set(S_RIGHTS, v); break;
    case NET_UNITS: ok = set(S_UNITS, v); break;
    case NET_ZONE: ok = v >= -12 && v <= 14 && set(S_ZONE, (uint8_t)(int8_t)v); break;
    case NET_SUMMER: ok = set(S_SUMMER, v); break;
    case NET_OPEN_WINDOW: ok = set(S_WINDOW, v); break;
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

bool net_schedule(uint8_t days, uint8_t n, const gw_change_t *changes)
{
    if (n > GW_PER_DAY || !(days & 0x7F))
        return false;
    for (unsigned i = 0; i < n; i++)
        if (changes[i].minute >= 1440u || changes[i].centi < 500 || changes[i].centi > 3000
            || (i && changes[i].minute <= changes[i - 1].minute))
            return false;
    for (unsigned d = 0; d < 7; d++) {
        if (!(days >> d & 1))
            continue;
        for (unsigned i = 0; i < GW_PER_DAY; i++)
            if (i < n)
                z.day[d][i] = changes[i];
            else {
                z.day[d][i].minute = GW_NONE;
                z.day[d][i].centi = 0;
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
