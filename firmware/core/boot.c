/* The boot log (boot.h). REGION_BOOTLOG is a ring of 256 places of 64 B in four pages of 4 kB. A
 * start's record is written when the start begins, when it is whole, and when its run ends in
 * order, or by the next start where the run fell; each copy takes the next place and the newest
 * copy counts, so that each place is written once until its page is erased (PRINCIPLE.md, The
 * flash). A full page has the next one, the oldest, erased at once: the ring always keeps an
 * erased place, the one after the newest copy, from which it is read in the order it was written.
 * The copies of one start lie together, as a start closes the run before it before it writes its
 * own. A copy cut by a power loss fails its check and is passed over. */
#include "boot.h"

#include <string.h>

#include "agni.h"
#include "cells.h"
#include "clock.h"
#include "crc32.h"
#include "../port/port.h"

#define SLOTS (16384u / BOOTLOG_BYTES)
#define PER_PAGE (4096u / BOOTLOG_BYTES)
#define UNIX_2000 946684800u  /* 2000-01-01 00:00 UTC in seconds since 1970 */
#define KEPT_MARK 0x41474E31u

static struct bootlog b;  /* this start's record */
static boot_kept_t *kept;
static bool begun, done, head_known;
static unsigned head;     /* the next place, erased */
static uint32_t began_ms, mark_ms;
static uint8_t off_end = BOOTLOG_END_SWITCH;

static bool read_slot(unsigned i, uint8_t raw[BOOTLOG_BYTES], struct bootlog *r)
{
    return port_flash_read(REGION_BOOTLOG, i * BOOTLOG_BYTES, raw, BOOTLOG_BYTES)
        && bootlog_unpack(raw, r) == 0;
}

static bool erased(unsigned i)
{
    uint8_t raw[BOOTLOG_BYTES];

    if (!port_flash_read(REGION_BOOTLOG, i * BOOTLOG_BYTES, raw, sizeof raw))
        return false;
    for (unsigned k = 0; k < sizeof raw; k++)
        if (raw[k] != 0xFFu)
            return false;
    return true;
}

/* The next place: the first erased one after a written one; 0 where all are erased, or none. */
static void find_head(void)
{
    head = 0;
    for (unsigned i = 0; i < SLOTS; i++)
        if (!erased(i) && erased((i + 1u) % SLOTS)) {
            head = (i + 1u) % SLOTS;
            break;
        }
    head_known = true;
}

static void put(const struct bootlog *r)
{
    uint8_t raw[BOOTLOG_BYTES];

    bootlog_pack(r, raw);
    if (!erased(head)) {  /* the ring as it came, with no erased place: its page goes */
        head -= head % PER_PAGE;
        port_flash_erase(REGION_BOOTLOG, head / PER_PAGE);
    }
    port_flash_write(REGION_BOOTLOG, head * BOOTLOG_BYTES, raw, sizeof raw);
    head = (head + 1u) % SLOTS;
    if (head % PER_PAGE == 0)  /* a page full: the oldest goes */
        port_flash_erase(REGION_BOOTLOG, head / PER_PAGE);
}

/* The newest copy: the first one whose check holds back from the next place. */
static bool newest(struct bootlog *r)
{
    uint8_t raw[BOOTLOG_BYTES];

    for (unsigned k = 1; k <= SLOTS; k++) {
        const unsigned i = (head + SLOTS - k) % SLOTS;
        if (erased(i))
            return false;
        if (read_slot(i, raw, r))
            return true;
    }
    return false;
}

static uint32_t kept_check(void)
{
    return crc32(0, kept, (unsigned)((const uint8_t *)&kept->check - (const uint8_t *)kept));
}

static void keep(uint8_t step)
{
    if (!kept)
        return;
    kept->mark = KEPT_MARK;
    bootlog_pack(&b, kept->record);
    kept->step = step;
    kept->check = kept_check();
}

/* The time of the start, where the clock is known now. */
static void when(void)
{
    if (!b.utc && clock_known())
        b.utc = port_clock() + UNIX_2000 - (port_ms() - began_ms) / 1000u;
}

void boot_begin(uint16_t reset, uint8_t fell, boot_kept_t *k, uint8_t program, bool confirmed,
                int8_t temp_c)
{
    static const uint8_t fw[3] = AGNI_FIRMWARE;
    struct bootlog prev, last;

    kept = k;
    find_head();
    const bool any = newest(&prev);
    const bool held = kept && any && kept->mark == KEPT_MARK && kept->check == kept_check()
                   && bootlog_unpack(kept->record, &last) == 0 && last.number == prev.number;
    if (any && prev.end == BOOTLOG_END_UNKNOWN && fell != BOOT_FELL_NONE) {
        if (held) {  /* the run's record as it stood, its steps with it */
            if (kept->step < BOOT_STEPS
                && last.step[kept->step] >> 13 == BOOTLOG_NOT_REACHED)
                last.step[kept->step] = bootlog_step(BOOTLOG_TIMEOUT, 0);
            last.ran_s = kept->ran_s;
            if (kept->fatal != 0xFFu) {
                fell = BOOTLOG_END_FAULT;
                last.fatal = kept->fatal;
                last.pc = kept->pc;
            }
        } else
            last = prev;
        last.end = fell;
        put(&last);
    }
    bootlog_new(&b, any ? prev.number + 1u : 1u, reset);
    memcpy(b.fw, fw, sizeof b.fw);
    b.confirmed = confirmed;
    b.first_run = !any || memcmp(prev.fw, fw, sizeof fw) != 0 || prev.own[0] != program;
    b.temp_c = temp_c;
    b.own[0] = program;
    began_ms = mark_ms = port_ms();
    begun = true;
    done = false;
    off_end = BOOTLOG_END_SWITCH;
    if (kept) {
        kept->fatal = 0xFFu;
        kept->pc = 0;
        kept->ran_s = 0;
    }
    keep(BOOT_CLOCK);
    put(&b);
}

void boot_step(enum boot_step step, unsigned result, uint8_t err)
{
    if (!begun || step >= BOOT_STEPS)
        return;
    const uint32_t now = port_ms();
    b.step[step] = bootlog_step(result, now - mark_ms);
    mark_ms = now;
    if (result == BOOTLOG_ERROR && !b.err)
        b.err = err;
    keep((uint8_t)(step + 1));
}

void boot_done(void)
{
    if (!begun || done)
        return;
    const uint32_t t = (port_ms() - began_ms) / 10u;
    b.took_10ms = (uint16_t)(t == 0 ? 1u : t > 0xFFFFu ? 0xFFFFu : t);
    b.cell_mv = cells_rest_mv();
    when();
    done = true;
    keep(BOOT_STEPS);
    put(&b);
}

void boot_off(uint8_t end) { off_end = end; }

void boot_end(uint8_t end)
{
    if (!begun)
        return;
    b.end = end ? end : off_end;
    b.ran_s = (port_ms() - began_ms) / 1000u;
    when();
    begun = false;
    if (kept)
        kept->mark = 0;
    put(&b);
}

void boot_ran(uint32_t s)
{
    if (!kept || kept->mark != KEPT_MARK || kept->ran_s == s)
        return;
    kept->ran_s = s;
    kept->check = kept_check();
}

void boot_fault(uint8_t reason, uint32_t pc)
{
    if (!kept || kept->mark != KEPT_MARK)
        return;
    kept->fatal = reason;
    kept->pc = pc;
    kept->check = kept_check();
}

bool boot_next(unsigned *at, uint8_t out[BOOTLOG_BYTES])
{
    uint8_t raw[BOOTLOG_BYTES];
    struct bootlog r, n;

    if (!head_known)
        find_head();
    while (*at < SLOTS) {
        if (!read_slot((head + (*at)++) % SLOTS, out, &r))
            continue;
        bool again = false;  /* a later copy of the same start */
        for (unsigned j = *at; j < SLOTS; j++)
            if (read_slot((head + j) % SLOTS, raw, &n)) {
                again = n.number == r.number;
                break;
            }
        if (!again)
            return true;
    }
    return false;
}
