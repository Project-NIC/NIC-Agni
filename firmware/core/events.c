/* The events' log (events.h). A record, little-endian: 0-3 its number, from 1; 4-7 UTC, seconds
 * since 1970, 0 not known; 8 the event; 9-11 zero; 12-27 four values, i32, by the event; 28-59
 * zero; 60-63 CRC-32 of 0-59, IEEE's, as zlib's crc32 and NIC-SDK's boot log. The ring is
 * written a record after another; a full ring erases its oldest page of 4 kB; a record cut by a
 * power loss fails its check and is passed over. */
#include "events.h"

#include <string.h>

#include "clock.h"
#include "crc32.h"
#include "../port/port.h"

#define SLOTS (EVENTS_SIZE / EVENTS_BYTES)
#define PER_PAGE (4096u / EVENTS_BYTES)
#define UNIX_2000 946684800u  /* 2000-01-01 00:00 UTC in seconds since 1970 */

typedef struct {
    uint32_t number, utc;
    uint8_t event;
    int32_t v[4];
} record_t;

static uint32_t number;  /* the next record's */
static unsigned at;      /* the next place */

static uint32_t g32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void p32(uint8_t *p, uint32_t v)
{
    for (unsigned k = 0; k < 4; k++)
        p[k] = (uint8_t)(v >> 8 * k);
}

static bool read_slot(unsigned i, record_t *r)
{
    uint8_t b[EVENTS_BYTES];

    if (!port_flash_read(REGION_EVENTS, i * EVENTS_BYTES, b, sizeof b)
        || crc32(0, b, 60) != g32(b + 60) || b[8] >= EVENT_COUNT)
        return false;
    r->number = g32(b);
    r->utc = g32(b + 4);
    r->event = b[8];
    for (unsigned k = 0; k < 4; k++)
        r->v[k] = (int32_t)g32(b + 12 + 4 * k);
    return true;
}

static bool erased(unsigned i)
{
    uint8_t b[EVENTS_BYTES];

    if (!port_flash_read(REGION_EVENTS, i * EVENTS_BYTES, b, sizeof b))
        return false;
    for (unsigned k = 0; k < sizeof b; k++)
        if (b[k] != 0xFFu)
            return false;
    return true;
}

void events_start(void)
{
    record_t r;
    bool any = false;
    unsigned newest = 0;

    number = 1;
    for (unsigned i = 0; i < SLOTS; i++)
        if (read_slot(i, &r) && (!any || r.number >= number)) {
            any = true;
            number = r.number + 1;
            newest = i;
        }
    at = any ? (newest + 1) % SLOTS : 0;
}

static void put(enum event e, const int32_t v[4])
{
    uint8_t b[EVENTS_BYTES];

    memset(b, 0, sizeof b);
    p32(b, number);
    p32(b + 4, clock_known() ? port_clock() + UNIX_2000 : 0);
    b[8] = (uint8_t)e;
    for (unsigned k = 0; k < 4; k++)
        p32(b + 12 + 4 * k, (uint32_t)v[k]);
    p32(b + 60, crc32(0, b, 60));
    for (unsigned tries = 0; tries < SLOTS && !erased(at); tries++) {
        if (at % PER_PAGE == 0) {  /* the oldest page goes */
            port_flash_erase(REGION_EVENTS, at / PER_PAGE);
            break;
        }
        at = (at + 1) % SLOTS;      /* a cut record's remains */
    }
    port_flash_write(REGION_EVENTS, at * EVENTS_BYTES, b, sizeof b);
    at = (at + 1) % SLOTS;
    number++;
}

void events_add(enum event e)
{
    static const int32_t none[4] = {0, 0, 0, 0};
    put(e, none);
}

void events_add_value(enum event e, int32_t value)
{
    const int32_t v[4] = {value, 0, 0, 0};
    put(e, v);
}

void events_cells_own(const cells_own_t *own)
{
    const int32_t v[4] = {own->rest_mv, own->coil_mv, own->mohm, own->centi};
    put(EVENT_CELLS_OWN, v);
}

void events_cells_dip(enum event e, const cells_dip_t *dip)
{
    const int32_t v[4] = {dip->bottom_mv, dip->peak_mv, dip->centi, 0};
    put(e, v);
}

/* The newest record of the events in a mask of bits. */
static bool newest(uint32_t mask, record_t *out)
{
    record_t r;
    bool any = false;

    for (unsigned i = 0; i < SLOTS; i++)
        if (read_slot(i, &r) && (mask >> r.event & 1u) && (!any || r.number > out->number)) {
            *out = r;
            any = true;
        }
    return any;
}

#define BIT(e) (1u << (e))

bool events_output_off(void)
{
    record_t r;
    return newest(BIT(EVENT_OUTPUT_OFF) | BIT(EVENT_OUTPUT_ON) | BIT(EVENT_RESET), &r)
           && r.event == EVENT_OUTPUT_OFF;
}

uint8_t events_network(void)
{
    record_t r;
    return newest(BIT(EVENT_NETWORK) | BIT(EVENT_RESET), &r) && r.event == EVENT_NETWORK
           && (uint32_t)r.v[0] < 4u ? (uint8_t)r.v[0] : 0;
}

enum cells_state events_cells_back(cells_own_t *own)
{
    record_t lid, r;
    const bool opened = newest(BIT(EVENT_LID), &lid);

    *own = (cells_own_t){0, 0, 0, 0};
    if (newest(BIT(EVENT_CELLS_OWN), &r) && (!opened || r.number > lid.number))
        *own = (cells_own_t){(uint16_t)r.v[0], (uint16_t)r.v[1], (uint16_t)r.v[2], (int16_t)r.v[3]};
    if (!newest(BIT(EVENT_CELLS_WEAK) | BIT(EVENT_CELLS_EMPTY) | BIT(EVENT_CELLS_BAD), &r)
        || (opened && r.number < lid.number))
        return CELLS_STRONG;
    return r.event == EVENT_CELLS_WEAK ? CELLS_WEAK
         : r.event == EVENT_CELLS_EMPTY ? CELLS_EMPTY : CELLS_BAD;
}

/* The text: a line's keys always in their order, those not known left out. */
typedef struct {
    char *p;
    unsigned n, room;
} text_t;

static void c_(text_t *t, char c)
{
    if (t->n + 1 < t->room)
        t->p[t->n] = c;
    t->n++;
}

static void s_(text_t *t, const char *s)
{
    while (*s)
        c_(t, *s++);
}

static void u_(text_t *t, uint32_t v, unsigned width)
{
    char b[10];
    unsigned k = 0;

    do {
        b[k++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v || k < width);
    while (k)
        c_(t, b[--k]);
}

static void mv_(text_t *t, const char *key, int32_t mv)
{
    s_(t, key);
    u_(t, (uint32_t)mv, 1);
    s_(t, "mV");
}

static void centi_(text_t *t, int32_t c)
{
    s_(t, " temp=");
    if (c < 0) {
        c_(t, '-');
        c = -c;
    }
    u_(t, (uint32_t)c / 100u, 1);
    c_(t, '.');
    u_(t, (uint32_t)c % 100u, 2);
    c_(t, 'C');
}

static const char *const words[EVENT_COUNT] = {
    "lid", "output_off", "output_on", "function_button", "rights", "network", "cells",
    "cells_weak", "cells_empty", "cells_bad", "pulse_cut", "clock_lost", "factory_reset"
};
static const char *const rights[] = {"free", "limits", "locked"};
static const char *const networks[] = {"none", "zigbee", "listener", "thread"};

static int line(const record_t *r, char *out, unsigned room)
{
    text_t t = {out, 0, room};

    s_(&t, "n=");
    u_(&t, r->number, 1);
    if (r->utc >= UNIX_2000) {
        const uint32_t s = r->utc - UNIX_2000, d = s % 86400u;
        uint16_t y;
        uint8_t m, day;
        clock_date(s, &y, &m, &day);
        s_(&t, " utc=");
        u_(&t, y, 4);
        c_(&t, '-');
        u_(&t, m, 2);
        c_(&t, '-');
        u_(&t, day, 2);
        c_(&t, 'T');
        u_(&t, d / 3600u, 2);
        c_(&t, ':');
        u_(&t, d / 60u % 60u, 2);
        c_(&t, ':');
        u_(&t, d % 60u, 2);
        c_(&t, 'Z');
    }
    s_(&t, " event=");
    s_(&t, words[r->event]);
    switch (r->event) {
    case EVENT_RIGHTS:
        if ((uint32_t)r->v[0] < 3u) {
            s_(&t, " rights=");
            s_(&t, rights[r->v[0]]);
        }
        break;
    case EVENT_NETWORK:
        if ((uint32_t)r->v[0] < 4u) {
            s_(&t, " network=");
            s_(&t, networks[r->v[0]]);
        }
        break;
    case EVENT_CELLS_OWN:
        mv_(&t, " rest=", r->v[0]);
        mv_(&t, " coil=", r->v[1]);
        s_(&t, " r=");
        u_(&t, (uint32_t)r->v[2], 1);
        s_(&t, "mohm");
        centi_(&t, r->v[3]);
        break;
    case EVENT_CELLS_WEAK: case EVENT_CELLS_EMPTY: case EVENT_CELLS_BAD: case EVENT_PULSE_CUT:
        mv_(&t, " bottom=", r->v[0]);
        mv_(&t, " peak=", r->v[1]);
        centi_(&t, r->v[2]);
        break;
    default:
        break;
    }
    if (room)
        out[t.n < room ? t.n : room - 1] = '\0';
    return (int)t.n;
}

unsigned events_count(void)
{
    record_t r;
    unsigned n = 0;

    for (unsigned i = 0; i < SLOTS; i++)
        n += read_slot(i, &r);
    return n;
}

int events_line(unsigned index, char *out, unsigned room)
{
    record_t r;

    for (unsigned k = 0; k < SLOTS; k++)  /* from the next place on, the oldest first */
        if (read_slot((at + k) % SLOTS, &r) && index-- == 0)
            return line(&r, out, room);
    return -1;
}

bool events_get(unsigned index, uint32_t *utc, uint8_t *event)
{
    record_t r;

    for (unsigned k = 0; k < SLOTS; k++)
        if (read_slot((at + k) % SLOTS, &r) && index-- == 0) {
            *utc = r.utc;
            *event = r.event;
            return true;
        }
    return false;
}

const char *events_word(uint8_t event) { return event < EVENT_COUNT ? words[event] : "?"; }
