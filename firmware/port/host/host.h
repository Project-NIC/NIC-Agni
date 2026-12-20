/* The simulated unit's state, for the tests. */
#ifndef HOST_H
#define HOST_H

#include <stdbool.h>
#include <stdint.h>

#define HOST_FRAMES 2048u

struct host {
    uint32_t utc, alarm;
    bool clock_kept, lid, relay, window, cut, asleep;  /* cut: the next pulses are cut */
    bool cable;                      /* the USB cable in */
    int16_t room_centi;
    uint16_t room_rh, lux, cells_mv, radio_mv, pulse_mv;
    uint8_t buttons, fitted, light, volume, sound, ring_light;  /* light: as it shines */
    unsigned pulses, lcd_writes, lcd_lines, frames, reports;
    unsigned left;                   /* the network's leavings */
    int32_t report[24];              /* the last value reported of each network item */
    uint8_t ad[31], ad_n;            /* the last advertisement to a Bluetooth listener */
    unsigned ads;                    /* how many went */
    bool joined, joining, loader, sensor_fails, dcf77;  /* dcf77: the receiver woken */
    const char *qr, *manual;         /* the network's setup code, NULL where it has none */
    uint32_t ms, wake_in;            /* the milliseconds; the ui's next wake, 0 none */
    uint8_t lcd[240][38];            /* the panel's picture, 1 black */
    unsigned refuse;                 /* the next frames refused, the queue full */
    uint8_t sent[HOST_FRAMES][20];   /* the frames notified, the first HOST_FRAMES */
    uint8_t sent_n[HOST_FRAMES];
};
extern struct host host;

#endif
