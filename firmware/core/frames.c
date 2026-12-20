/* The phone's frames (FRAMES.md). A frame: 0 the operation, 1 the item, 2 the part, 3-19 the
 * data. A read is sent as parts while the port's queue takes them, then the end with the length
 * and the CRC-32; a write is gathered part after part and taken whole at its end, once its
 * signature holds. The window is over Bluetooth, opened at the unit for some minutes, or on the
 * USB cable while it is in. */
#include "frames.h"

#include <stdbool.h>
#include <string.h>

#include "agni.h"
#include "cells.h"
#include "clock.h"
#include "crc32.h"
#include "events.h"
#include "regulate.h"
#include "settings.h"
#include "sha256.h"
#include "../port/port.h"

enum { OP_READ = 1, OP_PART = 2, OP_END = 3, OP_ERROR = 4 };
enum { E_WAY = 1, E_SIGNATURE = 2, E_LOCKED = 3, E_CONTENTS = 4, E_UNKNOWN = 5 };
enum {
    I_STATE, I_SETTINGS, I_PASSWORD, I_EVENTS, I_BOOTLOG, I_DIPS, I_CLOCK, I_COMMAND, I_GREETING,
    I_COUNT
};

#define PROTOCOL 1u
#define DATA (FRAME_SIZE - 3u)
#define IDLE_S 120u         /* Bluetooth's window ends 2 min after the last frame */
#define MOST_S 600u         /* and 10 min after it opened at most */
#define LOCK_S 600u         /* three wrong signatures lock it for 10 min */
#define TRIES 3u
#define UNIX_2000 946684800u
#define BOOTLOG_RECORDS (16384u / 64u)

static const uint16_t readable = 1u << I_STATE | 1u << I_SETTINGS | 1u << I_EVENTS
                              | 1u << I_BOOTLOG | 1u << I_DIPS | 1u << I_GREETING;
static const unsigned written[I_COUNT] = {  /* a written item's length; 0 not written */
    [I_SETTINGS] = SETTINGS_SIZE, [I_PASSWORD] = 48, [I_CLOCK] = 4, [I_COMMAND] = 1
};

static bool is_open, on_cable;  /* on_cable: the cable in, the window its own */
static uint32_t opened, last, locked_until;
static unsigned wrong;
static uint8_t challenge[16];
static uint32_t counter;

static bool w_on;               /* a write being gathered */
static uint8_t w_item, w_part;
static unsigned w_len;
static uint8_t w_buf[SETTINGS_SIZE];

static bool r_on;               /* a read being sent */
static uint8_t r_item, r_part;
static uint32_t r_len, r_crc;
/* a whole small item, the settings or the dips the largest, or a line, or a record */
static uint8_t r_buf[CELLS_DIPS * 10u > SETTINGS_SIZE ? CELLS_DIPS * 10u : SETTINGS_SIZE];
static unsigned r_n, r_at, r_next;       /* its bytes, those sent, the next line or record */
static uint8_t pending[FRAME_SIZE];      /* a frame the port's queue did not take yet */
static unsigned pending_n;

static void p16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void p32(uint8_t *p, uint32_t v)
{
    for (unsigned k = 0; k < 4; k++)
        p[k] = (uint8_t)(v >> 8 * k);
}

static uint32_t g32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void send(void);

static void error(uint8_t item, uint8_t code)  /* a read being sent ends here */
{
    uint8_t f[6] = {OP_ERROR, item, 0, code, 0, 0};

    p16(f + 4, frames_locked());
    r_on = false;
    pending_n = code == E_LOCKED ? 6u : 4u;
    memcpy(pending, f, pending_n);
    send();
}

static void end(uint8_t item, uint8_t part, uint32_t len, uint32_t crc)
{
    uint8_t f[11] = {OP_END, item, part};

    p32(f + 3, len);
    p32(f + 7, crc);
    pending_n = sizeof f;
    memcpy(pending, f, sizeof f);
}

/* The item's next bytes: from the buffer, then line after line, or record after record. */
static unsigned fill(uint8_t *out, unsigned room)
{
    unsigned n = 0;

    while (n < room) {
        if (r_at == r_n) {
            if (r_item == I_EVENTS) {
                const int len = events_line(r_next++, (char *)r_buf, sizeof r_buf - 1);
                if (len < 0)
                    break;
                r_n = (unsigned)len < sizeof r_buf - 1 ? (unsigned)len : sizeof r_buf - 2;
                r_buf[r_n++] = '\n';
            } else if (r_item == I_BOOTLOG) {  /* its records whose check holds */
                bool found = false;
                while (!found && r_next < BOOTLOG_RECORDS)
                    found = port_flash_read(REGION_BOOTLOG, 64u * r_next++, r_buf, 64)
                            && crc32(0, r_buf, 60) == g32(r_buf + 60);
                if (!found)
                    break;
                r_n = 64;
            } else
                break;
            r_at = 0;
        }
        out[n++] = r_buf[r_at++];
    }
    return n;
}

/* Frames while the port's queue takes them. */
static void send(void)
{
    while (pending_n) {
        if (!port_frame(pending, pending_n))
            return;
        pending_n = 0;
        if (!r_on)
            return;
        pending[0] = OP_PART;
        pending[1] = r_item;
        pending[2] = r_part;
        const unsigned n = fill(pending + 3, DATA);
        if (n) {
            r_crc = crc32(r_crc, pending + 3, n);
            r_len += n;
            r_part++;
            pending_n = 3 + n;
        } else {
            r_on = false;
            end(r_item, r_part, r_len, r_crc);
        }
    }
}

static void read_item(uint8_t item)
{
    r_on = true;
    r_item = item;
    r_part = 0;
    r_len = r_crc = 0;
    r_n = r_at = r_next = 0;
    switch (item) {
    case I_STATE:
        agni_state(r_buf);
        r_n = AGNI_STATE_SIZE;
        break;
    case I_SETTINGS:
        memcpy(r_buf, agni_settings(), SETTINGS_SIZE);
        r_n = SETTINGS_SIZE;
        break;
    case I_DIPS: {
        cells_dip_t d[CELLS_DIPS];
        const unsigned kept = cells_dips(d);
        for (unsigned i = 0; i < kept; i++, r_n += 10) {
            p32(r_buf + r_n, d[i].time + UNIX_2000);
            p16(r_buf + r_n + 4, d[i].bottom_mv);
            p16(r_buf + r_n + 6, d[i].peak_mv);
            p16(r_buf + r_n + 8, (uint16_t)d[i].centi);
        }
        break;
    }
    case I_GREETING: {  /* a new challenge, and the counter from 0 */
        static const uint8_t firmware[3] = AGNI_FIRMWARE;
        port_random(challenge, sizeof challenge);
        counter = 0;
        r_buf[0] = PROTOCOL;
        memcpy(r_buf + 1, firmware, 3);
        r_buf[4] = SETTINGS_LAYOUT;
        memcpy(r_buf + 5, agni_salt(), 16);
        memcpy(r_buf + 21, challenge, 16);
        r_n = 37;
        break;
    }
    default:  /* the events' log and the boot log come as they are sent */
        break;
    }
    pending[0] = OP_PART;  /* a placeholder sent at once below */
    pending_n = 0;
    const unsigned n = fill(pending + 3, DATA);
    pending[1] = item;
    pending[2] = 0;
    if (n) {
        r_crc = crc32(0, pending + 3, n);
        r_len = n;
        r_part = 1;
        pending_n = 3 + n;
    } else {
        r_on = false;
        end(item, 0, 0, 0);
    }
    send();
}

/* The first 16 B of HMAC-SHA-256 over the challenge, the counter, the item, its length and its
 * bytes. A unit without a password has a key of zeros: how the first password is set is open. */
static bool signed_well(const uint8_t signature[16])
{
    uint8_t head[9], mac[32], diff = 0;
    hmac_t m;

    p32(head, counter);
    head[4] = w_item;
    p32(head + 5, w_len);
    hmac_start(&m, agni_key(), 32);
    hmac_add(&m, challenge, sizeof challenge);
    hmac_add(&m, head, sizeof head);
    hmac_add(&m, w_buf, w_len);
    hmac_end(&m, mac);
    for (unsigned k = 0; k < 16; k++)
        diff |= (uint8_t)(mac[k] ^ signature[k]);
    return diff == 0;
}

/* The item taken; false where its contents are wrong. */
static bool take(void)
{
    switch (w_item) {
    case I_SETTINGS:
        return agni_settings_write(w_buf);
    case I_PASSWORD:
        agni_password(w_buf, w_buf + 32);
        return true;
    case I_CLOCK:
        if (g32(w_buf) < UNIX_2000)
            return false;
        clock_set(g32(w_buf) - UNIX_2000);
        return true;
    case I_COMMAND:
        return w_buf[0] >= 1 && w_buf[0] <= 3;
    default:
        return false;
    }
}

static void write_end(uint8_t item, const uint8_t *data, unsigned n)
{
    if (item >= I_COUNT)
        return error(item, E_UNKNOWN);
    if (!written[item])
        return error(item, E_WAY);
    if (!w_on || w_item != item || w_len != written[item] || n < 16) {
        w_on = false;
        return error(item, E_CONTENTS);
    }
    w_on = false;
    if (!signed_well(data)) {
        if (++wrong >= TRIES) {
            wrong = 0;
            locked_until = clock_run_s() + LOCK_S;
        }
        return error(item, E_SIGNATURE);
    }
    if (!take())
        return error(item, E_CONTENTS);
    counter++;
    end(item, w_part, w_len, crc32(0, w_buf, w_len));
    send();
    if (item == I_COMMAND && w_buf[0] == 3)
        regulate_off(false);  /* the output switched off by hand, back on */
    else if (item == I_COMMAND && w_buf[0] == 2)
        agni_factory_reset();
    else if (item == I_COMMAND)
        port_loader();
}

static void write_part(uint8_t item, uint8_t part, const uint8_t *data, unsigned n)
{
    if (part == 0) {
        w_on = true;
        w_item = item;
        w_part = 0;
        w_len = 0;
    }
    if (!w_on || item != w_item || part != w_part || item >= I_COUNT
        || w_len + n > written[item]) {
        w_on = false;
        return error(item, item < I_COUNT && !written[item] ? E_WAY : E_CONTENTS);
    }
    memcpy(w_buf + w_len, data, n);
    w_len += n;
    w_part++;
}

void frames_received(const uint8_t *f, unsigned n)
{
    if (!is_open || n < 3 || n > FRAME_SIZE)
        return;
    last = clock_run_s();
    if (frames_locked())
        return error(f[1], E_LOCKED);
    switch (f[0]) {
    case OP_READ:
        if (f[1] >= I_COUNT)
            return error(f[1], E_UNKNOWN);
        if (!(readable >> f[1] & 1u))
            return error(f[1], E_WAY);
        return read_item(f[1]);
    case OP_PART:  /* a write ends a read being sent */
        r_on = false;
        pending_n = 0;
        return write_part(f[1], f[2], f + 3, n - 3);
    case OP_END:
        r_on = false;
        pending_n = 0;
        return write_end(f[1], f + 3, n - 3);
    default:
        return error(f[1], E_UNKNOWN);
    }
}

static void close_window(void)
{
    if (is_open && !on_cable)
        port_window(false);
    is_open = r_on = w_on = false;
    pending_n = 0;
}

static void open_window(void)
{
    is_open = true;
    opened = last = clock_run_s();
    wrong = 0;
    r_on = w_on = false;
    pending_n = 0;
}

void frames_open(void)
{
    if (on_cable)
        return;  /* the cable's window while it is in */
    open_window();
    port_window(true);
}

void frames_cable(bool in)
{
    if (in == on_cable)
        return;
    close_window();
    on_cable = in;
    if (in)
        open_window();
}

void frames_ready(void) { send(); }

void frames_closed(void)
{
    if (!on_cable)
        close_window();
}

void frames_tick(void)
{
    const uint32_t now = clock_run_s();
    if (is_open && !on_cable && (now - last >= IDLE_S || now - opened >= MOST_S))
        close_window();
}

bool frames_window(void) { return is_open; }

uint16_t frames_locked(void)
{
    const uint32_t now = clock_run_s();
    return now < locked_until ? (uint16_t)(locked_until - now) : 0;
}
