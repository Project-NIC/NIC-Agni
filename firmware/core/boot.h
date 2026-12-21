/* The boot log: each start's record of 64 B as NIC-SDK's BOOTLOG.md has every unit keep it, packed
 * by NIC-SDK's bootlog/, in the flash's REGION_BOOTLOG (PRINCIPLE.md, The flash). The unit's names
 * for its steps, its reset's bits and its own byte are in BM20E.md, The port. */
#ifndef BOOT_H
#define BOOT_H

#include <stdbool.h>
#include <stdint.h>

#include "bootlog.h"

/* The start's steps, in the order it takes them: the port's, then the core's. */
enum boot_step {
    BOOT_CLOCK, BOOT_USB, BOOT_PARTS, BOOT_RADIO,          /* the port's */
    BOOT_SETTINGS, BOOT_SENSOR, BOOT_CELLS, BOOT_DISPLAY,  /* the core's */
    BOOT_STEPS
};

/* The unit's own first byte: the program running. */
enum { BOOT_ZIGBEE = 1, BOOT_THREAD = 2 };

/* The run's end the port reads from the reset, for a run that fell: none where the reset tells
 * nothing, a power-on, or a wake from System OFF, whose run was closed as it went to sleep. */
#define BOOT_FELL_NONE 0xFFu

/* What a run leaves for the next start, in RAM that a soft reset and a lockup keep and no image
 * uses: the port's. Its record as it stands, the step it is in, a fault's reason and address and
 * the run's length, under one check. */
typedef struct {
    uint32_t mark;
    uint8_t record[BOOTLOG_BYTES];
    uint8_t step, fatal, unused[2];
    uint32_t pc, ran_s;
    uint32_t check;
} boot_kept_t;

/* The start begins: the run before closed where it fell and the reset tells how, its record
 * taken from kept where kept holds it; this start's record written. reset: the processor's reset
 * flags as read; temp_c: the processor's, BOOTLOG_NO_TEMP not read. */
void boot_begin(uint16_t reset, uint8_t fell, boot_kept_t *kept, uint8_t program, bool confirmed,
                int8_t temp_c);
/* A step done, its time from the step before; err: the errno where the result is an error. */
void boot_step(enum boot_step step, unsigned result, uint8_t err);
/* The start whole: the record written again, with the cells and the time where known. */
void boot_done(void);
/* Why the unit goes to sleep next, the core's: BOOTLOG_END_SWITCH or BOOTLOG_END_CELL. */
void boot_off(uint8_t end);
/* The run ends in order, the processor going to System OFF: the record written closed. end: a
 * bootlog_end, or 0 for the core's reason. */
void boot_end(uint8_t end);
/* The run's length and a fault, into kept, for the next start. */
void boot_ran(uint32_t s);
void boot_fault(uint8_t reason, uint32_t pc);
/* The records for the phone, the oldest start first, the newest copy of each: at counts the places
 * read, from 0. False when none is left. */
bool boot_next(unsigned *at, uint8_t out[BOOTLOG_BYTES]);

#endif
