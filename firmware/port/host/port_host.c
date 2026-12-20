/* The computer's port: a simulated unit for the tests, no hardware and no radio stack. The tests
 * set the room, the time and the buttons through host.h and read what the unit did. */
#include <string.h>

#include "../port.h"
#include "host.h"

struct host host;

static uint8_t flash[5][16384];
static bool fresh = true;  /* the flash as it comes: erased */

static void as_it_comes(void)
{
    if (fresh)
        memset(flash, 0xFF, sizeof flash);
    fresh = false;
}

uint32_t port_clock(void) { return host.utc; }
bool port_clock_kept(void) { return host.clock_kept; }
void port_clock_set(uint32_t utc) { host.utc = utc; }
void port_alarm(uint32_t utc) { host.alarm = utc; }

bool port_sht45(int16_t *centi_c, uint16_t *centi_rh)
{
    *centi_c = host.room_centi;
    *centi_rh = host.room_rh;
    return !host.sensor_fails;
}
bool port_opt3001(uint16_t *lux) { *lux = host.lux; return true; }
uint16_t port_cells_mv(void) { return host.cells_mv; }
uint16_t port_cells_radio_mv(void) { return host.radio_mv; }
bool port_relay(bool on)
{
    host.pulses++;
    if (host.cut)
        return false;
    host.relay = on;
    return true;
}
uint16_t port_pulse_mv(void) { return host.pulse_mv; }
void port_sleep_lid(void) { host.asleep = true; }
uint8_t port_buttons(void) { return host.buttons; }
bool port_lid(void) { return host.lid; }
bool port_cable(void) { return host.cable; }
uint8_t port_fitted(void) { return host.fitted; }
void port_dcf77(bool on) { host.dcf77 = on; }
void port_lcd(uint16_t first, uint16_t count, const uint8_t *lines)
{
    for (unsigned i = 0; i < count && first + i < 240; i++)
        memcpy(host.lcd[first + i], lines + 38 * i, 38);
    host.lcd_writes++;
    host.lcd_lines += count;
}
static uint8_t light_own;  /* port_light's; the ring's light in its place, a blink shown lit */
static void light_now(void)
{
    const uint8_t capped = light_own < PORT_RING_LIGHT ? light_own : PORT_RING_LIGHT;
    host.light = !host.volume ? light_own : host.ring_light == PORT_LIGHT_CAPPED ? capped
               : host.ring_light ? PORT_RING_LIGHT : 0;
}
void port_light(uint8_t percent)
{
    light_own = percent;
    light_now();
}
void port_piezo(uint8_t sound, uint8_t volume, uint8_t light)
{
    host.sound = sound;
    host.volume = volume;
    host.ring_light = volume ? light : 0;
    light_now();
}

bool port_flash_read(port_region_t r, uint32_t at, void *buf, uint32_t len)
{
    as_it_comes();
    if (at + len > sizeof flash[r])
        return false;
    memcpy(buf, &flash[r][at], len);
    return true;
}
bool port_flash_write(port_region_t r, uint32_t at, const void *buf, uint32_t len)
{
    as_it_comes();
    if (at % 16u || len % 16u || at + len > sizeof flash[r])  /* the RRAM's word */
        return false;
    for (uint32_t k = 0; k < len; k++)  /* each 16 B once until its page is erased */
        if (flash[r][at + k] != 0xFFu)
            return false;
    memcpy(&flash[r][at], buf, len);
    return true;
}
bool port_flash_erase(port_region_t r, uint32_t page)
{
    as_it_comes();
    if ((page + 1u) * 4096u > sizeof flash[r])
        return false;
    memset(&flash[r][page * 4096u], 0xFF, 4096u);
    return true;
}

void port_window(bool open) { host.window = open; }
bool port_frame(const uint8_t *frame, unsigned n)
{
    if (host.refuse) {
        host.refuse--;
        return false;
    }
    if (host.frames < HOST_FRAMES) {
        memcpy(host.sent[host.frames], frame, n);
        host.sent_n[host.frames] = (uint8_t)n;
    }
    host.frames++;
    return true;
}
bool port_network_joined(void) { return host.joined; }
void port_network_join(void) { host.joining = true; }
void port_network_leave(void)
{
    host.joined = host.joining = false;
    host.left++;
}
bool port_network_code(const char **qr, const char **manual)
{
    *qr = host.qr;
    *manual = host.manual;
    return host.qr && host.manual;
}
void port_network_keep(void) {}
uint32_t port_ms(void) { return host.ms; }
void port_wake_in(uint32_t ms) { host.wake_in = ms; }
void port_random(uint8_t *out, unsigned n)
{
    static uint32_t x = 12345u;
    while (n--) {
        x = x * 1103515245u + 12345u;
        *out++ = (uint8_t)(x >> 16);
    }
}
void port_loader(void) { host.loader = true; }
void port_advertise(const uint8_t *ad, unsigned n)
{
    host.ad_n = (uint8_t)(n < sizeof host.ad ? n : sizeof host.ad);
    memcpy(host.ad, ad, host.ad_n);
    host.ads++;
}
void port_report(net_item_t item, int32_t value)
{
    if ((unsigned)item < sizeof host.report / sizeof host.report[0])
        host.report[item] = value;
    host.reports++;
}
