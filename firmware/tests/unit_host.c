/* A simulated unit for the page's tests: the core on the host's port, its phone's frames over
 * standard input and output. A line in is a frame in hex or a word: `open`, the hold at the unit
 * that opens the window; `close`, the page gone; `go <s>`, seconds passing; `room <0.01 C>`, the
 * room's temperature; `raise`, the function button; `off`, the output off by hand; `event`, the
 * lid opened; `cable` and `uncable`, the USB cable in and out. After each line the frames the unit
 * sent come back, a line each in hex, and then a line with a full stop alone. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/agni.h"
#include "../core/boot.h"
#include "../core/events.h"
#include "../core/frames.h"
#include "../core/regulate.h"
#include "../port/host/host.h"

static void answer(void)
{
    for (unsigned i = 0; i < host.frames && i < HOST_FRAMES; i++) {
        for (unsigned k = 0; k < host.sent_n[i]; k++)
            printf("%02x", host.sent[i][k]);
        putchar('\n');
    }
    host.frames = 0;
    puts(".");
    fflush(stdout);
}

static void go(uint32_t s)
{
    for (; s >= AGNI_TICK_S; s -= AGNI_TICK_S) {
        host.utc += AGNI_TICK_S;
        host.ms += AGNI_TICK_S * 1000u;
        agni_wake(AGNI_TICK);
    }
    host.utc += s;
    host.ms += s * 1000u;
}

int main(void)
{
    char line[128];

    host.cells_mv = 3200;  /* two fresh cells */
    host.radio_mv = 3190;
    host.pulse_mv = 3100;
    host.room_centi = 2050;
    host.room_rh = 4500;
    static boot_kept_t kept;  /* a power-on: its start as the BM20E's port takes it (port.c) */
    boot_begin(0, BOOT_FELL_NONE, &kept, BOOT_ZIGBEE, true, 21);
    for (unsigned k = BOOT_CLOCK; k <= BOOT_RADIO; k++)
        boot_step((enum boot_step)k, BOOTLOG_GOOD, 0);
    agni_wake(AGNI_START);  /* the clock lost: the page sets it */
    boot_done();
    agni_wake(AGNI_TICK);
    host.frames = 0;
    while (fgets(line, sizeof line, stdin)) {
        uint8_t f[FRAME_SIZE];
        unsigned n = 0, v;

        line[strcspn(line, "\r\n")] = 0;
        if (!strcmp(line, "open"))
            frames_open();
        else if (!strcmp(line, "close"))
            frames_closed();
        else if (!strncmp(line, "go ", 3))
            go((uint32_t)strtoul(line + 3, NULL, 10));
        else if (!strncmp(line, "room ", 5)) {
            host.room_centi = (int16_t)strtol(line + 5, NULL, 10);
            agni_wake(AGNI_TICK);
        } else if (!strcmp(line, "raise"))
            agni_raise();
        else if (!strcmp(line, "off"))
            regulate_off(true);
        else if (!strcmp(line, "event"))
            events_add(EVENT_LID);
        else if (!strcmp(line, "cable") || !strcmp(line, "uncable")) {
            host.cable = line[0] == 'c';
            agni_wake(AGNI_CABLE);
        }
        else {
            while (n < FRAME_SIZE && sscanf(line + 2 * n, "%2x", &v) == 1)
                f[n++] = (uint8_t)v;
            frames_received(f, n);
        }
        answer();
    }
    return 0;
}
