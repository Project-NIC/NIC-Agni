/* The port for Fanstel BM20E, Nordic nRF54LM20A, on the nRF Connect SDK v3.4.2: the processor's
 * side, its main loop and its sleep (BM20E.md; the unit as PRINCIPLE.md describes it). The radio is
 * in radio.c.
 *
 * Written against Zephyr's kernel and its flash, watchdog and PWM drivers, and against nrfx 4.3.2
 * (hal_nordic): its HAL for the pins, TWIM, SPIM, the reset, the retained registers and the USB
 * regulator, its GPIOTE, SAADC and GPPI drivers, and Zephyr's interface to MCUboot; MPSL's for the
 * die's temperature. The USB cable is in usb.c. Built by west on the nRF54LM20
 * DK's board files with this folder's overlays and configurations (CMakeLists.txt), with the
 * radio, as two programs: Zigbee's and Thread's with Matter (radio_matter.cpp). Each figure
 * that is not a sheet's is marked. The sheet is Nordic's nRF54LM20A/B
 * Datasheet v1.0 (4539_001); its sections are given alone. */

#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/irq.h>
#include <zephyr/drivers/flash.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/drivers/timer/nrf_grtc_timer.h>
#include <zephyr/drivers/watchdog.h>
#include <zephyr/dfu/mcuboot.h>
#include <zephyr/random/random.h>
#include <zephyr/storage/flash_map.h>
#include <zephyr/sys/poweroff.h>
#include <zephyr/sys/reboot.h>
#include <zephyr/fatal.h>
#include <mpsl/mpsl_work.h>
#include <mpsl_temp.h>

#include <hal/nrf_gpio.h>
#include <hal/nrf_nfct.h>
#include <hal/nrf_power.h>
#include <hal/nrf_reset.h>
#include <hal/nrf_spim.h>
#include <hal/nrf_twim.h>
#include <hal/nrf_vregusb.h>
#include <helpers/nrfx_gppi.h>
#include <nrfx_gpiote.h>
#include <nrfx_saadc.h>

#include "../port.h"
#include "../../core/agni.h"
#include "../../core/boot.h"
#include "../../core/dcf77.h"
#include "../../core/settings.h"
#include "radio.h"
#include "usb.h"

/* --- the pins (BM20E.md, The pins) ----------------------------------------------------------- */

#define PIN(port, n) NRF_GPIO_PIN_MAP(port, n)

#define RELAY_IN1 PIN(3, 10)    /* PWM20's channel 0 (agni.dtsi) */
#define RELAY_IN2 PIN(3, 12)    /* PWM20's channel 1 */
#define DCF_T PIN(1, 12)
#define DCF_PON PIN(1, 10)
#define LIGHT PIN(3, 0)         /* PWM21's channel 0 */
#define LIGHT_FOUND PIN(1, 30)
#define DIVIDER PIN(3, 9)       /* its middle on P1.00, AIN0 */
#define PIEZO PIN(1, 6)         /* PWM22's channel 0 */
#define PIEZO_N PIN(1, 27)      /* PWM22's channel 1 */
#define LID PIN(0, 6)
#define LCD_POWER PIN(0, 5)     /* the display's P-MOSFET, on when low */
#define LCD_SCS PIN(1, 25)
#define LCD_SCLK PIN(1, 17)     /* a clock pin (10.1.4, table 81) */
#define LCD_SI PIN(1, 16)
#define LCD_RST PIN(1, 18)
#define VCOM PIN(3, 6)
#define SCL PIN(3, 3)           /* a clock pin */
#define SDA PIN(3, 7)
#define SENSORS PIN(1, 2)       /* NFC2 as a pin */
#define NFC1 PIN(1, 1)          /* not brought out: kept at SENSORS' level (8.13.3) */

#define RELAY_PWM DEVICE_DT_GET(DT_NODELABEL(pwm20))
#define LIGHT_PWM DEVICE_DT_GET(DT_NODELABEL(pwm21))
#define PIEZO_PWM DEVICE_DT_GET(DT_NODELABEL(pwm22))
#define RRAM DEVICE_DT_GET(DT_CHOSEN(zephyr_flash_controller))
#define WDT DEVICE_DT_GET(DT_NODELABEL(wdt31))
#define AREA PARTITION_OFFSET(agni_partition)  /* rram.dtsi */
#define TWIM NRF_TWIM21
#define SPIM NRF_SPIM20

/* The buttons to ground, on the processor's pull-ups; which pad is which is the board's. */
static const struct {
    uint32_t pin;
    uint8_t bit;
} buttons[] = {
    {PIN(1, 19), BUTTON_UP}, {PIN(1, 9), BUTTON_DOWN}, {PIN(1, 26), BUTTON_OK},
    {PIN(1, 31), BUTTON_ESC}, {PIN(1, 8), BUTTON_MENU}, {PIN(0, 0), BUTTON_FUNCTION},
    {PIN(0, 2), BUTTON_RESET},
};
#define BUTTONS (sizeof buttons / sizeof buttons[0])

static void out(uint32_t pin, bool high)
{
    nrf_gpio_pin_write(pin, high);
    nrf_gpio_cfg_output(pin);
}

static bool high(uint32_t pin) { return nrf_gpio_pin_read(pin) != 0; }

/* --- the events the interrupts leave for the main loop ---------------------------------------- */

static K_SEM_DEFINE(wake, 0, 1);  /* the main loop's nap, given by each event */
static volatile bool woke_alarm, woke_button, woke_lid;
static volatile struct { bool high; uint32_t ms; } edges[8];  /* T's level after each edge */
static volatile uint8_t edges_in, edges_out;

uint32_t port_ms(void) { return k_uptime_get_32(); }

/* GPIOTE20 serves P1 and P3, GPIOTE30 P0 (3.3; 8.9.3). Each line by its pin's sense, no channel
 * of its own, so that no fast clock runs for it (nrfx_gpiote.h, p_in_channel). */
static nrfx_gpiote_t g20 = NRFX_GPIOTE_INSTANCE(NRF_GPIOTE20);
static nrfx_gpiote_t g30 = NRFX_GPIOTE_INSTANCE(NRF_GPIOTE30);

static nrfx_gpiote_t *gpiote(uint32_t pin) { return pin < 32u ? &g30 : &g20; }

static void on_pin(nrfx_gpiote_pin_t pin, nrfx_gpiote_trigger_t trigger, void *context)
{
    (void)trigger;
    (void)context;
    if (pin == LID)
        woke_lid = true;
    else if (pin == DCF_T) {
        const uint8_t k = edges_in;
        edges[k % 8u].high = high(DCF_T);
        edges[k % 8u].ms = port_ms();
        edges_in = (uint8_t)(k + 1u);
    } else
        woke_button = true;
    k_sem_give(&wake);
}

static void gpiote20_isr(const void *arg)
{
    (void)arg;
    nrfx_gpiote_irq_handler(&g20);
}

static void gpiote30_isr(const void *arg)
{
    (void)arg;
    nrfx_gpiote_irq_handler(&g30);
}

static void line_input(uint32_t pin, nrf_gpio_pin_pull_t pull)
{
    static const nrfx_gpiote_trigger_config_t trigger = {
        .trigger = NRFX_GPIOTE_TRIGGER_TOGGLE, .p_in_channel = NULL};
    static const nrfx_gpiote_handler_config_t handler = {.handler = on_pin, .p_context = NULL};
    const nrfx_gpiote_input_pin_config_t config = {
        .p_pull_config = &pull, .p_trigger_config = &trigger, .p_handler_config = &handler};
    (void)nrfx_gpiote_input_configure(gpiote(pin), pin, &config);
}

static void line_on(uint32_t pin, bool on)
{
    if (on)
        nrfx_gpiote_trigger_enable(gpiote(pin), pin, true);
    else
        nrfx_gpiote_trigger_disable(gpiote(pin), pin);
}

/* --- the clock: GRTC's SYSCOUNTER of 1 us, on the module's 32 kHz crystal -------------------- */

/* UTC is a base plus the SYSCOUNTER's microseconds since it. The SYSCOUNTER runs on through
 * System OFF and a soft reset, and every other reset clears it (8.11; 5.8.10, table 22). At each
 * setting the base goes to a ring of records in the RRAM, the port's own, and a mark to
 * GPREGRET[1], which only a cold boot clears (table 22); GPREGRET[0] is left to Zephyr. The clock
 * is kept where the mark is there, a record is whole, and the start was a wake from System OFF,
 * the USB cable's too, or a soft reset alone (RESETREAS, 5.8.11.1). A watchdog's reset loses it.
 * The crystal's accuracy is not given (Fanstel BM20C Product Specifications v1.00): open. */
#define KEPT_MARK 0xA5u
#define KEEP_REASONS (RESET_RESETREAS_OFF_Msk | RESET_RESETREAS_GRTC_Msk \
                      | RESET_RESETREAS_VBUS_Msk | RESET_RESETREAS_SREQ_Msk)
#define CHECK_MARK 0x41474E49u
#define UNIT 16u                /* the RRAM's word, 128 bits (11.17.1) */
#define RING_AT 0xB000u         /* in the area, after the core's regions */
#define RING 256u               /* records, 4 kB */

struct record {
    uint32_t utc, us_low, us_high, check;
};

static uint32_t base_utc, ring_next;
static uint64_t base_us;
static bool kept;

static uint64_t now_us(void) { return z_nrf_grtc_timer_read(); }

static bool erased(const struct record *r)
{
    return (r->utc & r->us_low & r->us_high & r->check) == 0xFFFFFFFFu;
}

static bool whole(const struct record *r)
{
    return r->check == (r->utc ^ r->us_low ^ r->us_high ^ CHECK_MARK);
}

static bool rram_clear(uint32_t at, uint32_t len);

/* The ring read at the start: the newest whole record, and the place after the last one used. */
static bool ring_read(struct record *newest)
{
    bool found = false;
    ring_next = 0;
    for (uint32_t k = 0; k < RING; k++) {
        struct record r;
        if (flash_read(RRAM, AREA + RING_AT + k * UNIT, &r, UNIT) != 0)
            return false;
        if (erased(&r))
            continue;
        ring_next = k + 1u;
        if (whole(&r)) {
            *newest = r;
            found = true;
        }
    }
    return found;
}

/* A record in the next place; the ring full, it is cleared and begins again. */
static void ring_write(void)
{
    if (ring_next >= RING) {
        (void)rram_clear(AREA + RING_AT, RING * UNIT);
        ring_next = 0;
    }
    struct record r = {base_utc, (uint32_t)base_us, (uint32_t)(base_us >> 32), 0};
    r.check = r.utc ^ r.us_low ^ r.us_high ^ CHECK_MARK;
    (void)flash_write(RRAM, AREA + RING_AT + ring_next * UNIT, &r, UNIT);
    ring_next++;
}

static void clock_start(void)
{
    const uint32_t why = nrf_reset_resetreas_get(NRF_RESET);
    nrf_reset_resetreas_clear(NRF_RESET, why);
    struct record r = {0, 0, 0, 0};
    const bool found = ring_read(&r);
    const uint64_t at = (uint64_t)r.us_high << 32 | r.us_low;
    kept = why != 0 && (why & ~KEEP_REASONS) == 0 && found && at <= now_us()
        && nrf_power_gpregret_get(NRF_POWER, 1) == KEPT_MARK;
    if (kept) {
        base_utc = r.utc;
        base_us = at;
    } else {  /* the clock from 2000 */
        nrf_power_gpregret_set(NRF_POWER, 1, 0);
        base_utc = 0;
        base_us = now_us();
    }
}

uint32_t port_clock(void) { return base_utc + (uint32_t)((now_us() - base_us) / 1000000u); }

bool port_clock_kept(void) { return kept; }

static uint32_t alarm_utc;
static void alarm_arm(void);

void port_clock_set(uint32_t utc)
{
    base_utc = utc;
    base_us = now_us();
    ring_write();
    nrf_power_gpregret_set(NRF_POWER, 1, KEPT_MARK);
    if (alarm_utc)
        alarm_arm();
}

/* The alarm by a kernel timer, at most an hour ahead and then looked at again, and set anew when
 * the clock is set; it falls on the second, as the SYSCOUNTER counts it. */
static void alarm_due(struct k_timer *timer)
{
    (void)timer;
    woke_alarm = true;
    k_sem_give(&wake);
}

static K_TIMER_DEFINE(alarm_timer, alarm_due, NULL);

static void alarm_arm(void)
{
    int64_t us = ((int64_t)alarm_utc - (int64_t)base_utc) * 1000000 - (int64_t)(now_us() - base_us);
    us = us < 0 ? 0 : us > 3600000000 ? 3600000000 : us;
    k_timer_start(&alarm_timer, K_USEC(us), K_NO_WAIT);
}

void port_alarm(uint32_t utc)
{
    alarm_utc = utc;
    if (utc)
        alarm_arm();
    else
        k_timer_stop(&alarm_timer);
}

/* --- the sensors on TWIM21, powered from P1.02 with their pull-ups --------------------------- */

#define SHT45 0x44
#define OPT3001 0x45

/* The pins as TWIM wants them while it runs: inputs, connected, standard 0 and no 1 (8.24,
 * table 67); held low while the sensors are off. P1.01, NFC's other pad, follows P1.02, as the
 * two leak into each other at different levels (8.13.3). */
static void sensors(bool on)
{
    if (on) {
        nrf_gpio_pin_set(SENSORS);
        nrf_gpio_pin_set(NFC1);
        nrf_gpio_cfg(SCL, NRF_GPIO_PIN_DIR_INPUT, NRF_GPIO_PIN_INPUT_CONNECT, NRF_GPIO_PIN_NOPULL,
                     NRF_GPIO_PIN_S0D1, NRF_GPIO_PIN_NOSENSE);
        nrf_gpio_cfg(SDA, NRF_GPIO_PIN_DIR_INPUT, NRF_GPIO_PIN_INPUT_CONNECT, NRF_GPIO_PIN_NOPULL,
                     NRF_GPIO_PIN_S0D1, NRF_GPIO_PIN_NOSENSE);
        nrf_twim_pins_set(TWIM, SCL, SDA);
        nrf_twim_frequency_set(TWIM, NRF_TWIM_FREQ_100K);
        nrf_twim_enable(TWIM);
        k_msleep(1);  /* the SHT45 up within 1 ms (SHT4x V7.3, table 5) */
    } else {
        nrf_twim_disable(TWIM);
        out(SCL, false);
        out(SDA, false);
        nrf_gpio_pin_clear(SENSORS);
        nrf_gpio_pin_clear(NFC1);
    }
}

/* The stop sent; false where the address or a byte was refused, or 10 ms passed. After an error
 * the stop is asked for, as TWIM leaves it to the program. */
static bool twim_done(void)
{
    bool error = false;
    for (uint32_t n = 0; n < 10000u; n++) {
        if (nrf_twim_event_check(TWIM, NRF_TWIM_EVENT_ERROR)) {
            nrf_twim_event_clear(TWIM, NRF_TWIM_EVENT_ERROR);
            error = true;
            nrf_twim_task_trigger(TWIM, NRF_TWIM_TASK_STOP);
        }
        if (nrf_twim_event_check(TWIM, NRF_TWIM_EVENT_STOPPED)) {
            nrf_twim_event_clear(TWIM, NRF_TWIM_EVENT_STOPPED);
            (void)nrf_twim_errorsrc_get_and_clear(TWIM);
            return !error;
        }
        k_busy_wait(1);
    }
    return false;
}

static void twim_start(uint8_t addr, nrf_twim_task_t task, uint32_t shorts)
{
    nrf_twim_address_set(TWIM, addr);
    nrf_twim_shorts_set(TWIM, shorts);
    nrf_twim_event_clear(TWIM, NRF_TWIM_EVENT_STOPPED);
    nrf_twim_event_clear(TWIM, NRF_TWIM_EVENT_ERROR);
    nrf_twim_task_trigger(TWIM, task);
}

/* EasyDMA reads RAM alone: the bytes are copied there first. */
static bool i2c_write(uint8_t addr, const uint8_t *d, uint32_t n)
{
    static uint8_t tx[4];
    if (n > sizeof tx)
        return false;
    memcpy(tx, d, n);
    nrf_twim_tx_buffer_set(TWIM, tx, n);
    twim_start(addr, NRF_TWIM_TASK_STARTTX, NRF_TWIM_SHORT_LASTTX_STOP_MASK);
    return twim_done();
}

static bool i2c_read(uint8_t addr, uint8_t *d, uint32_t n)
{
    nrf_twim_rx_buffer_set(TWIM, d, n);
    twim_start(addr, NRF_TWIM_TASK_STARTRX, NRF_TWIM_SHORT_LASTRX_STOP_MASK);
    return twim_done();
}

static uint8_t crc8(const uint8_t *d, unsigned n)  /* 0x31, from 0xFF (SHT4x V7.3, 4.4) */
{
    uint8_t c = 0xFF;
    while (n--) {
        c ^= *d++;
        for (unsigned b = 0; b < 8; b++)
            c = (uint8_t)(c & 0x80 ? c << 1 ^ 0x31 : c << 1);
    }
    return c;
}

/* Medium repeatability, 0xF6, done within 4.5 ms (SHT4x V7.3, 4.5, table 4); T = -45 + 175 S/65535,
 * RH = -6 + 125 S/65535 (4.6). */
bool port_sht45(int16_t *centi_c, uint16_t *centi_rh)
{
    static const uint8_t measure = 0xF6;
    uint8_t r[6];
    sensors(true);
    bool ok = i2c_write(SHT45, &measure, 1);
    if (ok) {
        k_msleep(5);
        ok = i2c_read(SHT45, r, 6) && crc8(r, 2) == r[2] && crc8(r + 3, 2) == r[5];
    }
    sensors(false);
    if (!ok)
        return false;
    const int32_t t = (int32_t)((uint32_t)(r[0] << 8 | r[1]) * 17500u / 65535u) - 4500;
    int32_t rh = (int32_t)((uint32_t)(r[3] << 8 | r[4]) * 12500u / 65535u) - 600;
    rh = rh < 0 ? 0 : rh > 10000 ? 10000 : rh;
    *centi_c = (int16_t)t;
    *centi_rh = (uint16_t)rh;
    return true;
}

/* One reading of 100 ms, at most 110 ms and 3 ms more (SBOS681C 6.5): the configuration C810h with
 * CT 0 and single-shot, M 01b (7.6.1.1.2); lux = 0.01 x 2^E x R (equation 3). */
bool port_opt3001(uint16_t *lux)
{
    static const uint8_t start[] = {0x01, 0xC2, 0x10}, result = 0x00;
    uint8_t r[2];
    sensors(true);
    bool ok = i2c_write(OPT3001, start, 3);
    if (ok) {
        k_msleep(113);
        ok = i2c_write(OPT3001, &result, 1) && i2c_read(OPT3001, r, 2);
    }
    sensors(false);
    if (!ok)
        return false;
    const uint32_t v = ((uint32_t)(r[0] << 8 | r[1]) & 0xFFFu) << (r[0] >> 4);
    *lux = (uint16_t)(v / 100u > 0xFFFFu ? 0xFFFFu : v / 100u);
    return true;
}

/* --- the cells through their divider, on AIN0 ------------------------------------------------- */

/* The SAADC on its internal 0.9 V reference at gain 2/5, 2.25 V full scale for the divider's
 * 1.8 V at most (PRINCIPLE.md, The supply); 14 bits; acquired for 3 us, what a source of 10 kOhm
 * needs (8.18.8, table 56; 11.18.1 gives 0.5 us), the divider giving 5 kOhm. The input's
 * 735 kOhm, a typical figure (11.18.1), loads the lower 10 kOhm: the cells are 2.0136 times the
 * input. The driver takes the 256 samples in a burst (nrfx_saadc.h); its offset is calibrated
 * each time it starts. */
#define FULL_UV 2250000u
#define DIVIDER_X10000 20136u

static uint16_t rest_mv, dip_mv;
static nrf_saadc_value_t sample;  /* in RAM, for EasyDMA */

static void saadc_isr(const void *arg)
{
    (void)arg;
    nrfx_saadc_irq_handler();
}

static void adc(bool on, nrf_saadc_oversample_t over)
{
    if (!on) {
        nrfx_saadc_uninit();
        return;
    }
    (void)nrfx_saadc_init(DT_IRQ(DT_NODELABEL(adc), priority));
    nrfx_saadc_channel_t ch = NRFX_SAADC_DEFAULT_CHANNEL_SE(NRFX_ANALOG_EXTERNAL_AIN0, 0);
    ch.channel_config.gain = NRF_SAADC_GAIN2_5;
    ch.channel_config.acq_time = 23;  /* (23 + 1) x 125 ns, CH[0].CONFIG.TACQ */
    (void)nrfx_saadc_channel_config(&ch);
    (void)nrfx_saadc_simple_mode_set(1u, NRF_SAADC_RESOLUTION_14BIT, over, NULL);
    (void)nrfx_saadc_offset_calibrate(NULL);
}

static uint32_t cells_now(void)  /* one conversion, in mV at the cells */
{
    (void)nrfx_saadc_buffer_set(&sample, 1);
    (void)nrfx_saadc_mode_trigger();
    const uint32_t raw = sample < 0 ? 0u : (uint32_t)sample;
    return (uint32_t)((uint64_t)raw * FULL_UV / 16384u * DIVIDER_X10000 / 10000000u);
}

uint16_t port_cells_mv(void)
{
    adc(true, NRF_SAADC_OVERSAMPLE_256X);
    nrf_gpio_pin_set(DIVIDER);
    k_busy_wait(20);
    rest_mv = (uint16_t)cells_now();
    nrf_gpio_pin_clear(DIVIDER);
    adc(false, NRF_SAADC_OVERSAMPLE_DISABLED);
    return rest_mv;
}

uint16_t port_cells_radio_mv(void)
{
    radio_tone(true);
    k_msleep(2);  /* the transmitter's load settled: tried on the unit */
    const uint16_t mv = port_cells_mv();
    radio_tone(false);
    return mv;
}

/* --- the relay's bridge on PWM20, the cells watched through the pulse ------------------------- */

/* The coil kept at its rated 2.2 V on average: one input high through the pulse, the other one
 * the PWM, so that the bridge drives forward and brakes in turn, the coil's current running on
 * through the two low sides between (SLVSFY8B, table 8-3); the share that drives is 2.2 V over
 * what the cells give the coil through the bridge, 22 ohm against 22 + 1.05 (TE PE014F02,
 * SLVSFY8B; calc/budget.py), worked out again from each sample of the cells under the load, and
 * the pulse cut below 1.8 V. Both inputs low at the end: the coil's current goes back to the
 * cells, and the bridge sleeps. Zephyr's driver holds a channel at 0 or 100 % by its pin. */
#define PULSE_MS 20u        /* the shortest TE allows: the loop gives 20 to 21 ms */
#define COIL_MV 2200u       /* the coil's rated voltage */
#define R_COIL 2200u        /* 0.01 ohm */
#define R_BRIDGE 105u
#define CUT_MV 1800u        /* the pulse cut */
#define BRIDGE_NS 31250u    /* 32 kHz, "tens of kHz": tried on the unit */

static uint32_t brake(uint32_t cells_mv)  /* the PWM input's high time, in ns */
{
    const uint32_t full = COIL_MV * (R_COIL + R_BRIDGE) / R_COIL;  /* the cells for 100 % */
    if (cells_mv <= full)
        return 0;
    return BRIDGE_NS - BRIDGE_NS * full / cells_mv;
}

bool port_relay(bool on)
{
    const uint32_t cells = rest_mv ? rest_mv : port_cells_mv();
    adc(true, NRF_SAADC_OVERSAMPLE_DISABLED);
    nrf_gpio_pin_set(DIVIDER);
    k_busy_wait(20);

    /* which way sets the relay is the board's: here IN1 held high sets it */
    const uint32_t held = on ? 0u : 1u, pwm = on ? 1u : 0u;
    (void)pwm_set(RELAY_PWM, pwm, BRIDGE_NS, brake(cells), 0);
    (void)pwm_set(RELAY_PWM, held, BRIDGE_NS, BRIDGE_NS, 0);

    uint32_t least = UINT32_MAX;
    bool cut = false;
    const uint32_t from = port_ms();
    while (port_ms() - from <= PULSE_MS) {
        const uint32_t mv = cells_now();
        least = mv < least ? mv : least;
        if (mv < CUT_MV) {
            cut = true;
            break;
        }
        (void)pwm_set(RELAY_PWM, pwm, BRIDGE_NS, brake(mv), 0);
    }
    (void)pwm_set(RELAY_PWM, 0, BRIDGE_NS, 0, 0);  /* both low: coast, then the bridge sleeps */
    (void)pwm_set(RELAY_PWM, 1, BRIDGE_NS, 0, 0);
    nrf_gpio_pin_clear(DIVIDER);
    adc(false, NRF_SAADC_OVERSAMPLE_DISABLED);
    dip_mv = (uint16_t)(least == UINT32_MAX ? 0u : least);
    return !cut;
}

uint16_t port_pulse_mv(void) { return dip_mv; }

/* --- the buttons, the lid switch, what is fitted ---------------------------------------------- */

static uint8_t fitted;
#define CARRIES_THREAD IS_ENABLED(CONFIG_CHIP)  /* Thread's program, with Matter */
static bool other;  /* the other network's program found in MCUboot's second slot at the start */
static bool lid_sleep;
static void lcd_power(bool on);

/* The function button is found by its first press, as one not pressed reads like none. */
uint8_t port_buttons(void)
{
    uint8_t b = 0;
    for (unsigned k = 0; k < BUTTONS; k++)
        if (!high(buttons[k].pin))
            b |= buttons[k].bit;
    if (b & BUTTON_FUNCTION)
        fitted |= FITTED_FUNCTION;
    return b;
}

bool port_lid(void) { return !high(LID); }  /* low once the front is off */

/* DCF77's receiver, found by its pulses: its T's level alone does not tell it from none, as
 * MAS6180's own output is pulled low asleep, low while the carrier is whole, and drives 5 uA, less
 * than any pull of the processor's (DA6180B.003, notes 2 to 4); modules differ in their polarity.
 * At each start it is woken for 3 minutes and T read with no pull: five seconds in a row, one
 * level for 0.1 or 0.2 s and the other for the rest, find it, and the short level is the drop.
 * Found once, it is kept with its polarity in the flash with the settings (agni_find()). */
#define PROBE_MS 180000u

static bool dcf_on, probing, drop_high, t_line;  /* the core's wish; the search; the drop; T's */
static uint32_t probe_until, segment_at;
static uint8_t seconds;  /* seconds in a row that look like DCF77's */
static bool pulse_seen, pulse_high;

static void dcf_power(void)
{
    const bool awake = dcf_on || probing;
    nrf_gpio_pin_write(DCF_PON, !awake);  /* PON low wakes it */
    if (awake && !t_line) {
        line_input(DCF_T, NRF_GPIO_PIN_NOPULL);
        line_on(DCF_T, true);
    } else if (!awake && t_line) {
        line_on(DCF_T, false);
        nrf_gpio_cfg_default(DCF_T);  /* input disconnected, which draws nothing */
    }
    t_line = awake;
}

static void probe(bool now_high, uint32_t ms)  /* a level of T ended: was it a pulse or a gap */
{
    const bool was = !now_high;
    const uint32_t d = ms - segment_at;
    segment_at = ms;
    if (d >= 70u && d <= 230u) {
        if (pulse_seen || (seconds && was != pulse_high))
            seconds = 0;
        pulse_seen = true;
        pulse_high = was;
    } else if (pulse_seen && was != pulse_high
               && ((d >= 770u && d <= 930u) || (d >= 1770u && d <= 1930u))) {
        pulse_seen = false;
        if (++seconds >= 5u) {
            probing = false;
            drop_high = pulse_high;
            fitted |= FITTED_DCF77;
            dcf_power();
        }
    } else {
        seconds = 0;
        pulse_seen = false;
    }
}

/* The front light by P1.30 pulled down: high where its resistance is fitted; the light sensor by
 * its answer at 0x45, its device ID's register named (SBOS681C, 7.6.1). */
static void find_fitted(void)
{
    static const uint8_t device_id = 0x7F;
    nrf_gpio_cfg_input(LIGHT_FOUND, NRF_GPIO_PIN_PULLDOWN);
    k_busy_wait(50);
    fitted = 0;
    if (high(LIGHT_FOUND))
        fitted |= FITTED_LIGHT;
    nrf_gpio_cfg_default(LIGHT_FOUND);
    sensors(true);
    if (i2c_write(OPT3001, &device_id, 1))
        fitted |= FITTED_LIGHT_SENSOR;
    sensors(false);
}

/* What the core kept found: the function button and DCF77; DCF77 not kept is sought anew. */
static void take_found(void)
{
    const uint8_t found = agni_found();
    fitted |= found & (FITTED_FUNCTION | FITTED_DCF77);
    drop_high = found & FOUND_DROP_HIGH;
    if (!(found & FITTED_DCF77) && !lid_sleep) {
        probing = true;
        probe_until = port_ms() + PROBE_MS;
        segment_at = port_ms();
        dcf_power();
    }
}

static void keep_found(void)
{
    const uint8_t now = (uint8_t)((fitted & (FITTED_FUNCTION | FITTED_DCF77))
                                  | (drop_high ? FOUND_DROP_HIGH : 0));
    if (now != agni_found())
        agni_find(now);
}

uint8_t port_fitted(void) { return fitted | (CARRIES_THREAD || other ? FITTED_THREAD : 0); }

void port_dcf77(bool on)
{
    dcf_on = on;
    dcf_power();
}

/* The front off, or the cells spent: the display off, the readings stopped, and the main loop
 * puts the processor in System OFF (standby()) once the USB cable is out; the reset button's line
 * alone left, for the front off with the cable in. */
void port_sleep_lid(void)
{
    radio_listen_end();
    lid_sleep = true;
    lcd_power(false);
    for (unsigned k = 0; k < BUTTONS; k++)
        line_on(buttons[k].pin, buttons[k].bit == BUTTON_RESET);
    port_alarm(0);
    probing = false;
    port_dcf77(false);
}

/* --- the display: SPIM20 at 1 MHz, SCS, RST, VCOM from GRTC ----------------------------------- */

/* A line: its address AG0 first, its 300 dots, 36 dummy cycles; 344 clocks, 43 B; 0 black; SCS
 * high 4 ms before the first clock and 1 ms after the last; SCLK at most 1.5 MHz
 * (TQ3C-8EAF0-E1YCA08-00, 9-1, 9-2, its timing table). */
#define LCD_LINES 240u
#define VCOM_US 500000u  /* toggled twice a second: 1 Hz, 50 % */
static uint8_t lcd_done[LCD_LINES / 8u];  /* the lines written since the start */
static bool lcd_shown, lcd_off = true;  /* off from the start until the first writing */
static uint8_t line_buf[43];  /* in RAM, for EasyDMA */

/* VCOM with no processor: GRTC's CC[0], the one channel that repeats by itself (8.11.2,
 * Periodic interval), toggles the pin through a GPIOTE20 task over DPPI, both in the peripheral
 * domain, running asleep. Zephyr keeps CC[0] for such use (z_nrf_grtc_timer_ext_chan_alloc);
 * where it is not to be had, a kernel timer toggles the pin. */
static int32_t vcom_chan = -1;
static nrfx_gppi_handle_t vcom_conn;
static bool vcom_by_grtc;

static void vcom_tick(struct k_timer *timer)
{
    (void)timer;
    nrf_gpio_pin_toggle(VCOM);
}

static K_TIMER_DEFINE(vcom_timer, vcom_tick, NULL);

static void vcom_init(void)
{
    static const nrfx_gpiote_output_config_t output = NRFX_GPIOTE_DEFAULT_OUTPUT_CONFIG;
    uint8_t ch;
    vcom_chan = z_nrf_grtc_timer_ext_chan_alloc();
    if (vcom_chan < 0 || nrfx_gpiote_channel_alloc(&g20, &ch) != 0)
        return;
    const nrfx_gpiote_task_config_t task = {.task_ch = ch,
                                            .polarity = NRF_GPIOTE_POLARITY_TOGGLE,
                                            .init_val = NRF_GPIOTE_INITIAL_VALUE_LOW};
    if (nrfx_gpiote_output_configure(&g20, VCOM, &output, &task) != 0)
        return;
    vcom_by_grtc = nrfx_gppi_conn_alloc(z_nrf_grtc_timer_compare_evt_address_get(vcom_chan),
                                        nrfx_gpiote_out_task_address_get(&g20, VCOM),
                                        &vcom_conn) == 0;
}

static void vcom_start(void)
{
    if (vcom_by_grtc) {
        nrfx_gpiote_out_task_enable(&g20, VCOM);
        nrfx_gppi_conn_enable(vcom_conn);
        if (z_nrf_grtc_timer_interval_set(vcom_chan, VCOM_US, VCOM_US, NULL, NULL) == 0)
            return;
        nrfx_gppi_conn_disable(vcom_conn);
        nrfx_gpiote_out_task_disable(&g20, VCOM);
        vcom_by_grtc = false;
    }
    k_timer_start(&vcom_timer, K_USEC(VCOM_US), K_USEC(VCOM_US));
}

static void vcom_stop(void)
{
    if (vcom_by_grtc) {
        z_nrf_grtc_timer_interval_stop(vcom_chan);
        nrfx_gppi_conn_disable(vcom_conn);
        nrfx_gpiote_out_task_disable(&g20, VCOM);
    }
    k_timer_stop(&vcom_timer);
    nrf_gpio_pin_clear(VCOM);
}

/* Off as the panel wants it (TQ3C-8EAF0-E1YCA08-00, 6-2): VCOM and the lines low, 1 ms, RST high,
 * the picture black, 1 ms, the supply off. Then RST low at once, where the sheet holds it high
 * until VDD is at ground: VDD falls only with the panel's own draw, and RST high would feed the
 * panel through its input's protection (asked of Kyocera). It comes back at the next writing,
 * black under RST until written whole, as at power-on. */
static void lcd_power(bool on)
{
    if (on == !lcd_off)
        return;
    lcd_off = !on;
    if (on) {
        nrf_gpio_pin_clear(LCD_POWER);
        nrf_gpio_pin_set(LCD_RST);
        return;
    }
    vcom_stop();
    nrf_gpio_pin_clear(LCD_SCS);
    nrf_gpio_pin_clear(LCD_SI);
    nrf_gpio_pin_clear(LCD_SCLK);
    k_msleep(1);  /* t3 */
    nrf_gpio_pin_set(LCD_RST);
    k_msleep(1);  /* t4 */
    nrf_gpio_pin_set(LCD_POWER);
    nrf_gpio_pin_clear(LCD_RST);
    lcd_shown = false;
    memset(lcd_done, 0, sizeof lcd_done);
}

static uint8_t reversed(uint8_t b)
{
    uint8_t r = 0;
    for (unsigned k = 0; k < 8u; k++)
        r = (uint8_t)(r << 1 | (b >> k & 1u));
    return r;
}

static void spim_send(uint32_t n)  /* line_buf's first n bytes; 43 B take 344 us */
{
    nrf_spim_tx_buffer_set(SPIM, line_buf, n);
    nrf_spim_rx_buffer_set(SPIM, NULL, 0);
    nrf_spim_event_clear(SPIM, NRF_SPIM_EVENT_END);
    nrf_spim_task_trigger(SPIM, NRF_SPIM_TASK_START);
    for (uint32_t k = 0; k < 10000u && !nrf_spim_event_check(SPIM, NRF_SPIM_EVENT_END); k++)
        k_busy_wait(1);
}

/* SPIM20 sends alone, mode 0, MSB first; its core clock of 16 MHz, the peripheral domain's (3.3),
 * divided by 16: 1 MHz (8.19.8.23). Off between writings, its pins are the outputs low that
 * pins() set, as SPIM wants them (8.19.4, table 57). */
void port_lcd(uint16_t first, uint16_t count, const uint8_t *lines)
{
    lcd_power(true);
    nrf_spim_pins_set(SPIM, LCD_SCLK, LCD_SI, NRF_SPIM_PIN_NOT_CONNECTED);
    nrf_spim_configure(SPIM, NRF_SPIM_MODE_0, NRF_SPIM_BIT_ORDER_MSB_FIRST);
    nrf_spim_prescaler_set(SPIM, 16);
    nrf_spim_enable(SPIM);

    nrf_gpio_pin_set(LCD_SCS);
    k_msleep(4);
    for (uint16_t k = 0; k < count; k++) {
        const uint16_t line = (uint16_t)(first + k);
        line_buf[0] = reversed((uint8_t)line);  /* AG0 first */
        for (unsigned b = 0; b < 38u; b++)      /* the last 4 bits begin the dummies */
            line_buf[1u + b] = (uint8_t)~lines[k * 38u + b];
        memset(line_buf + 39, 0, 4);
        spim_send(sizeof line_buf);
        if (line < LCD_LINES)
            lcd_done[line / 8u] |= (uint8_t)(1u << line % 8u);
    }
    k_msleep(1);
    nrf_gpio_pin_clear(LCD_SCS);
    nrf_spim_disable(SPIM);

    if (!lcd_shown) {  /* the whole picture written: RST low, 1 ms, then VCOM (6-2, t2; 8) */
        unsigned n = 0;
        for (unsigned b = 0; b < sizeof lcd_done; b++)
            n += lcd_done[b] == 0xFFu;
        if (n == sizeof lcd_done) {
            nrf_gpio_pin_clear(LCD_RST);
            k_msleep(1);
            vcom_start();
            lcd_shown = true;
        }
    }
}

/* --- the front light on PWM21, the piezo's bridge on PWM22's two channels --------------------- */

#define LIGHT_NS 1000000u  /* 1 kHz */
#define PIEZO_HZ 4250u     /* the piezo's own (PARTS.md) */
static bool ringing;
static uint8_t light_own;  /* port_light's, given back when the piezo is silenced */
static uint8_t ring_light; /* RING_LIGHT_* or PORT_LIGHT_CAPPED, while the piezo sounds */
static bool blink_on;

static void light_set(uint32_t percent)
{
    (void)pwm_set(LIGHT_PWM, 0, LIGHT_NS, LIGHT_NS / 100u * percent, 0);
}

static uint32_t ring_level(void)  /* the light while the piezo sounds */
{
    switch (ring_light) {
    case RING_LIGHT_OFF: return 0u;
    case RING_LIGHT_BLINKS: return blink_on ? PORT_RING_LIGHT : 0u;
    case RING_LIGHT_LIT: return PORT_RING_LIGHT;
    default: return light_own < PORT_RING_LIGHT ? light_own : PORT_RING_LIGHT;
    }
}

void port_light(uint8_t percent)
{
    light_own = percent > 100 ? 100u : percent;
    light_set(ringing ? ring_level() : light_own);
}

/* The eight sounds, each a list of steps up to the one of 0 ms, then again: a tone at so many Hz
 * for so many ms, 0 Hz silent; a glide from one tone to another in steps of 10 ms; a trill
 * between two tones, 25 ms each. The volume by the duty, the two channels on the piezo's bridge's
 * inputs, the second the first's complement, so the bridge drives forward and reverse in turn
 * (SLVSFY8B, table 8-3): 5, 10, 20 and 50 %; rising, 1 to 4 by steps of 20 s. The front light
 * blinks by itself, 0.5 s lit and 0.5 s dark. */
enum { HOW_STEADY, HOW_GLIDE, HOW_TRILL };
typedef struct { uint16_t ms, hz, to; uint8_t how; } piezo_step_t;
#define TONE(ms, hz) {ms, hz, 0, HOW_STEADY}
#define REST(ms) {ms, 0, 0, HOW_STEADY}
#define GLIDE(ms, from, to) {ms, from, to, HOW_GLIDE}
#define TRILL(ms, one, other) {ms, one, other, HOW_TRILL}
#define TOP PIEZO_HZ
static const piezo_step_t sounds[8][11] = {
    {TONE(60, TOP), REST(60), TONE(60, TOP), REST(60), TONE(60, TOP), REST(60), TONE(60, TOP),
     REST(500)},                                                     /* four, then a pause */
    {TONE(150, TOP), TONE(150, 3600)},                               /* two tones in turn */
    {TONE(30, TOP), REST(30)},                                       /* fast, without a pause */
    {TONE(80, 3500), REST(40), TONE(80, 3900), REST(40), TONE(160, TOP), REST(400)},  /* rising */
    {TRILL(400, TOP, 4100), REST(300)},                              /* a trill, then a pause */
    {TONE(50, TOP), REST(400), TONE(50, TOP), REST(300), TONE(50, TOP), REST(200),
     TONE(50, TOP), REST(100), TONE(50, TOP), REST(50)},             /* coming faster */
    {TONE(50, TOP), REST(50), TONE(50, TOP), REST(600)},             /* a double beep */
    {GLIDE(500, 3400, TOP), GLIDE(500, TOP, 3400)},                  /* up and down */
};
static const uint8_t duties[5] = {0, 5, 10, 20, 50};
static uint8_t sound, step, volume;
static uint32_t ring_from, step_from, next_at, blink_at;
static uint32_t period_now = 1000000000u / PIEZO_HZ;  /* ns */

static void tone(uint32_t hz, uint32_t ms)  /* 0 Hz: both inputs low, the bridge coasts, sleeps */
{
    uint32_t v = volume;
    if (v == VOLUME_RISING) {
        v = 1u + (ms - ring_from) / 20000u;
        if (v > 4u)
            v = 4u;
    }
    const uint32_t period = hz ? 1000000000u / hz : period_now;
    const uint32_t ns = hz ? period / 100u * duties[v] : 0u;
    if (period != period_now) {  /* the instance's channels share one period: the second idle */
        (void)pwm_set(PIEZO_PWM, 1, period_now, 0, 0);
        period_now = period;
    }
    (void)pwm_set(PIEZO_PWM, 0, period, ns, 0);
    (void)pwm_set(PIEZO_PWM, 1, period, ns, hz ? PWM_POLARITY_INVERTED : 0);
}

static void play(uint32_t ms)  /* the step's tone now, and when it changes next */
{
    const piezo_step_t *s = &sounds[sound][step];
    const uint32_t in = ms - step_from < s->ms ? ms - step_from : s->ms;
    uint32_t hz = s->hz, next = step_from + s->ms;

    if (s->how == HOW_GLIDE) {
        hz = (uint32_t)((int32_t)s->hz + ((int32_t)s->to - (int32_t)s->hz) * (int32_t)in / s->ms);
        if (in + 10u < s->ms)
            next = ms + 10u;
    } else if (s->how == HOW_TRILL) {
        const uint32_t k = in / 25u + 1u;
        if (k % 2u == 0)
            hz = s->to;
        if (k * 25u < s->ms)
            next = step_from + k * 25u;
    }
    tone(hz, ms);
    next_at = next;
}

void port_piezo(uint8_t which, uint8_t vol, uint8_t light)
{
    const uint32_t ms = port_ms();
    ringing = vol > 0;
    if (!ringing) {
        tone(0, ms);
        ring_light = RING_LIGHT_OFF;
        light_set(light_own);
        return;
    }
    sound = which & 7u;
    volume = vol > VOLUME_RISING ? VOLUME_RISING : vol;
    ring_light = light;
    step = 0;
    ring_from = step_from = ms;
    blink_on = true;
    blink_at = ms + 500u;
    light_set(ring_level());
    play(ms);
}

static void piezo_step(uint32_t ms)
{
    if (!ringing)
        return;
    if (ring_light == RING_LIGHT_BLINKS && (int32_t)(ms - blink_at) >= 0) {
        blink_on = !blink_on;
        light_set(ring_level());
        blink_at = ms + 500u;
    }
    if ((int32_t)(ms - next_at) < 0)
        return;
    if ((int32_t)(ms - (step_from + sounds[sound][step].ms)) >= 0) {  /* the step's end */
        step_from = ms;
        if (!sounds[sound][++step].ms)
            step = 0;
    }
    play(ms);
}

static uint32_t piezo_in(uint32_t now)  /* ms to the piezo's or the light's next change */
{
    uint32_t next = next_at - now;
    if (ring_light == RING_LIGHT_BLINKS && blink_at - now < next)
        next = blink_at - now;
    return next;
}

/* --- the flash: the RRAM, in the area rram.dtsi gives the unit -------------------------------- */

/* The RRAM is written by words of 128 bits and needs no erase (11.17.1); the core's erase of a
 * page of 4 kB writes 0xFF over each word not already so. Each word takes at least 10 000 writes
 * (11.17.1), two of them each round of a page, a write and its erase (BM20E.md, The port).
 * Zephyr's driver writes; the radio's share of the time is the radio's step. */
#define CORE_PAGE 4096u

static const struct { uint32_t at, size; } regions[] = {  /* within the area */
    [REGION_NETWORK] = {0x0000u, 0u},  /* none: ZBOSS keeps its own (radio.c) */
    [REGION_GATEWAY] = {0x0000u, 4096u},
    [REGION_SETTINGS] = {0x1000u, 8192u},
    [REGION_EVENTS] = {0x3000u, 16384u},
    [REGION_BOOTLOG] = {0x7000u, 16384u},
};

static bool within(port_region_t r, uint32_t at, uint32_t len)
{
    return (unsigned)r < sizeof regions / sizeof regions[0] && at <= regions[r].size
        && len <= regions[r].size - at;
}

bool port_flash_read(port_region_t r, uint32_t at, void *buf, uint32_t len)
{
    return within(r, at, len) && flash_read(RRAM, AREA + regions[r].at + at, buf, len) == 0;
}

bool port_flash_write(port_region_t r, uint32_t at, const void *buf, uint32_t len)
{
    if (!within(r, at, len) || at % UNIT || len % UNIT)
        return false;
    const uint32_t to = AREA + regions[r].at + at;
    bool ok = true;
    for (uint32_t k = 0; k < len && ok; k += UNIT) {
        uint8_t back[UNIT];
        ok = flash_write(RRAM, to + k, (const uint8_t *)buf + k, UNIT) == 0
          && flash_read(RRAM, to + k, back, UNIT) == 0
          && memcmp(back, (const uint8_t *)buf + k, UNIT) == 0;
    }
    return ok;
}

static bool rram_clear(uint32_t at, uint32_t len)  /* 0xFF over each word not already so */
{
    uint8_t ff[UNIT], word[UNIT];
    memset(ff, 0xFF, sizeof ff);
    bool ok = true;
    for (uint32_t k = 0; k < len && ok; k += UNIT) {
        ok = flash_read(RRAM, at + k, word, UNIT) == 0;
        if (ok && memcmp(word, ff, UNIT) != 0)
            ok = flash_write(RRAM, at + k, ff, UNIT) == 0;
    }
    return ok;
}

bool port_flash_erase(port_region_t r, uint32_t page)
{
    return within(r, page * CORE_PAGE, CORE_PAGE)
        && rram_clear(AREA + regions[r].at + page * CORE_PAGE, CORE_PAGE);
}

/* --- random bytes, the loader, the two programs ----------------------------------------------- */

/* From Zephyr's generator of secure random numbers; where it fails, its plain one. */
void port_random(uint8_t *out, unsigned n)
{
    if (sys_csrand_get(out, n) != 0)
        sys_rand_get(out, n);
}

/* The loader is MCUboot, which takes both programs from the cable (BM20E.md, The port); the asking
 * is a soft reset, which keeps the clock (agni.conf), made by the main loop 200 ms on, so that the
 * answer to the command gets out first, not a sheet's figure. */
#define LOADER_MS 200u

static uint32_t loader_at;  /* the restart's time, odd; 0 none */
void port_loader(void) { loader_at = (port_ms() + LOADER_MS) | 1u; }

/* Two programs, each carrying one network's stack: Zigbee's and Thread's with Matter, the one
 * running in MCUboot's first slot, the other waiting in its second. A network chosen that the
 * program running does not carry, in the menu or from the phone, asks MCUboot to swap the two at
 * the next start, for good, and restarts; the settings, the clock and the unit's area stay, both
 * programs sharing them (rram.dtsi). Without the other program, Zigbee's never offers Thread
 * (port_fitted) and Thread's keeps it. */
static void programs_find(void)
{
    struct mcuboot_img_header h;

    other = boot_read_bank_header(PARTITION_ID(slot1_partition), &h, sizeof h) == 0;
}

static void programs_check(void)
{
    const uint8_t net = agni_settings()[S_NETWORK];
    const bool named = CARRIES_THREAD ? net == NETWORK_THREAD : net == NETWORK_ZIGBEE;
    const enum radio_net kept = named ? RADIO_NET_NONE : radio_net();
    if (kept == RADIO_NET_KEPT)
        port_network_leave();  /* a network the settings no longer name: left and erased */
    if ((net == NETWORK_THREAD) == CARRIES_THREAD || kept != RADIO_NET_NONE)
        return;  /* the other program only once this one's network is left */
    if (other && boot_request_upgrade(BOOT_UPGRADE_PERMANENT) == 0)
        sys_reboot(SYS_REBOOT_WARM);
    static uint8_t s[SETTINGS_SIZE];  /* too large for the stack */
    memcpy(s, agni_settings(), SETTINGS_SIZE);
    s[S_NETWORK] = CARRIES_THREAD ? NETWORK_THREAD : NETWORK_NONE;
    (void)agni_settings_write(s);
}

/* --- the start, the main loop, the sleep ----------------------------------------------------- */

#define TICK_MS (AGNI_TICK_S * 1000u)
#define SETTLE_MS 10u          /* a button's bounce: tried on the unit */
#define WAKE_US (30ull * 24u * 3600u * 1000000u)  /* GRTC's wake from System OFF: 30 days */

static uint32_t next_tick, ui_at;
static int wdt_channel = -1;

void port_wake_in(uint32_t ms) { ui_at = ms ? (port_ms() + ms) | 1u : 0u; }

/* 32 s, paused while the debugger holds the processor; System OFF stops it (8.29.2). */
static void watchdog(void)
{
    const struct wdt_timeout_cfg cfg = {
        .window = {.min = 0, .max = 32000}, .callback = NULL, .flags = WDT_FLAG_RESET_SOC};
    wdt_channel = wdt_install_timeout(WDT, &cfg);
    if (wdt_channel >= 0)
        (void)wdt_setup(WDT, WDT_OPT_PAUSE_HALTED_BY_DBG);
}

/* The pins as they are asleep. The PWMs' pins are Zephyr's driver's, low until used. NFC's pads
 * as pins (8.13.3). Through a wake from System OFF the pins keep their levels (table 22). */
static void pins(void)
{
    nrf_nfct_pad_config_enable_set(NRF_NFCT, false);
    out(DIVIDER, false);
    out(SENSORS, false);
    out(NFC1, false);
    out(SCL, false);
    out(SDA, false);
    out(DCF_PON, true);
    nrf_gpio_cfg_default(DCF_T);
    out(VCOM, false);
    out(LCD_SI, false);
    out(LCD_SCS, false);
    out(LCD_SCLK, false);
    out(LCD_RST, false);
    out(LCD_POWER, true);  /* the display off until its first writing */
    nrf_gpio_cfg_default(LIGHT_FOUND);

    IRQ_CONNECT(DT_IRQN(DT_NODELABEL(gpiote20)), DT_IRQ(DT_NODELABEL(gpiote20), priority),
                gpiote20_isr, NULL, 0);
    IRQ_CONNECT(DT_IRQN(DT_NODELABEL(gpiote30)), DT_IRQ(DT_NODELABEL(gpiote30), priority),
                gpiote30_isr, NULL, 0);
    IRQ_CONNECT(DT_IRQN(DT_NODELABEL(adc)), DT_IRQ(DT_NODELABEL(adc), priority), saadc_isr,
                NULL, 0);
    (void)nrfx_gpiote_init(&g20, DT_IRQ(DT_NODELABEL(gpiote20), priority));
    (void)nrfx_gpiote_init(&g30, DT_IRQ(DT_NODELABEL(gpiote30), priority));
    irq_enable(DT_IRQN(DT_NODELABEL(gpiote20)));
    irq_enable(DT_IRQN(DT_NODELABEL(gpiote30)));
    for (unsigned k = 0; k < BUTTONS; k++) {
        line_input(buttons[k].pin, NRF_GPIO_PIN_PULLUP);
        line_on(buttons[k].pin, true);
    }
    line_input(LID, NRF_GPIO_PIN_NOPULL);  /* a changeover through 330 Ohm, held by its 10 nF */
    line_on(LID, true);
}

/* The reset button, which lies behind the cells' cover, held for 5 s with the front off makes a
 * factory reset: at a start, the core not started, from the flash alone (agni_reset_asleep()), the
 * stacks not started and so the network not told: what a stack keeps is left at the next start
 * with the front on (programs_check); with the USB cable in, by the core that runs
 * (agni_factory_reset()). Then, or where the button is let go before, back once it is free. */
#define RESET_HOLD_MS 5000u

static void reset_held(bool core)
{
    const uint32_t from = port_ms();
    bool done = false;
    while (port_lid() && (port_buttons() & BUTTON_RESET)) {
        if (wdt_channel >= 0)
            (void)wdt_feed(WDT, wdt_channel);
        if (!done && port_ms() - from >= RESET_HOLD_MS) {
            if (core)
                agni_factory_reset();
            else
                agni_reset_asleep();
            done = true;
        }
        k_msleep(10);
    }
}

/* --- the boot log (boot.h; BM20E.md, The port) ------------------------------------------------ */

/* What a run leaves for the next start, in the RAM's last 1 kB, which rram.dtsi keeps out of
 * MCUboot's RAM and the programs': a soft reset and a lockup leave the RAM as it is, a watchdog's,
 * a pin's and a power-on reset do not (table 22). */
#define KEPT ((boot_kept_t *)DT_REG_ADDR(DT_NODELABEL(agni_kept)))
BUILD_ASSERT(sizeof(boot_kept_t) <= DT_REG_SIZE(DT_NODELABEL(agni_kept)));

/* How the run before ended where it fell, by RESETREAS (5.8.11.1): a pin reset alone, the other
 * bits then ignored, as asked; the watchdog; a lockup, a fault; a soft reset, the debugger's
 * resets and a tamper, a restart, which a fault kept in RAM turns into a fault (boot.c); a
 * power-on and the wakes from System OFF tell nothing, their run closed as it went to sleep. */
static uint8_t fell(uint32_t why)
{
    if (why & RESET_RESETREAS_RESETPIN_Msk)
        return BOOTLOG_END_RESTART;
    if (why & (RESET_RESETREAS_DOG0_Msk | RESET_RESETREAS_DOG1_Msk))
        return BOOTLOG_END_WATCHDOG;
    if (why & RESET_RESETREAS_LOCKUP_Msk)
        return BOOTLOG_END_FAULT;
    if (why & (RESET_RESETREAS_SREQ_Msk | RESET_RESETREAS_CTRLAPSOFT_Msk
               | RESET_RESETREAS_CTRLAPHARD_Msk | RESET_RESETREAS_CTRLAPPIN_Msk
               | RESET_RESETREAS_DIF_Msk | RESET_RESETREAS_SECTAMPER_Msk))
        return BOOTLOG_END_RESTART;
    return BOOT_FELL_NONE;
}

/* The die's temperature by MPSL, which owns the TEMP peripheral for the radio's calibration: its
 * call made on MPSL's work queue, as MPSL asks (mpsl_temp.h), in 0.25 C, some 50 us. */
static int32_t die_quarters;
static K_SEM_DEFINE(die_read, 0, 1);

static void die_work(struct k_work *work)
{
    (void)work;
    die_quarters = mpsl_temperature_get();
    k_sem_give(&die_read);
}

static K_WORK_DEFINE(die, die_work);

static int8_t die_c(void)
{
    mpsl_work_submit(&die);
    if (k_sem_take(&die_read, K_MSEC(10)) != 0)
        return BOOTLOG_NO_TEMP;
    const int32_t c = (die_quarters + (die_quarters < 0 ? -2 : 2)) / 4;
    return (int8_t)(c > 127 ? 127 : c < -127 ? -127 : c);
}

/* A fatal error: its reason and address kept for the next start, then a soft reset, in place of
 * Zephyr's halt, which would wait for the watchdog. */
void k_sys_fatal_error_handler(unsigned int reason, const struct arch_esf *esf)
{
    boot_fault((uint8_t)reason, esf ? esf->basic.pc : 0u);
    sys_reboot(SYS_REBOOT_COLD);
    CODE_UNREACHABLE;
}

/* System OFF, the SYSCOUNTER alone running, until the lid switch changes or the USB cable comes:
 * the lid's pin senses the level it has not; with the front off the reset button's pin senses a
 * press too, on its pull-up; every other sense off and the latches cleared, so that nothing else
 * wakes it. The USB regulator left started, which detects VBUS, its events cleared: a valid VBUS
 * wakes the processor (5.2, 5.9.1.1); whether it must be started for that the sheet does not say.
 * RESETREAS cleared, or it wakes at once (5.2); GRTC's wake, which Zephyr's call needs, in
 * 30 days. The outputs keep their levels; the wake is a start. A lid moved meanwhile wakes it at
 * once. Zephyr's call stops the kernel's timer: there is no way back but the start. The run's
 * record is closed first, with its end (boot.h). */
#define VREGUSB ((NRF_VREGUSB_Type *)DT_REG_ADDR(DT_NODELABEL(vregusb)))

static void standby(uint8_t end)
{
    boot_end(end);
    lcd_power(false);
    port_alarm(0);
    const bool off = port_lid();
    for (unsigned k = 0; k < BUTTONS; k++) {
        line_on(buttons[k].pin, false);
        nrf_gpio_cfg_sense_set(buttons[k].pin, off && buttons[k].bit == BUTTON_RESET
                                                   ? NRF_GPIO_PIN_SENSE_LOW
                                                   : NRF_GPIO_PIN_NOSENSE);
    }
    line_on(LID, false);
    nrf_gpio_cfg_sense_set(LID, off ? NRF_GPIO_PIN_SENSE_HIGH : NRF_GPIO_PIN_SENSE_LOW);
#if defined(NRF_GPIO_LATCH_PRESENT)
    for (unsigned k = 0; k < BUTTONS; k++)
        nrf_gpio_pin_latch_clear(buttons[k].pin);
    nrf_gpio_pin_latch_clear(DCF_T);
    nrf_gpio_pin_latch_clear(LID);
#endif
    nrf_vregusb_event_clear(VREGUSB, NRF_VREGUSB_EVENT_VBUS_DETECTED);
    nrf_vregusb_event_clear(VREGUSB, NRF_VREGUSB_EVENT_VBUS_REMOVED);
    nrf_vregusb_task_trigger(VREGUSB, NRF_VREGUSB_TASK_START);
    nrf_reset_resetreas_clear(NRF_RESET, UINT32_MAX);
    (void)z_nrf_grtc_wakeup_prepare(WAKE_US);
    sys_poweroff();
}

/* The radio's work in the main loop: a Bluetooth event, a frame sent (radio.c); the cable's
 * (usb.c). */
void port_kick(void) { k_sem_give(&wake); }

/* The cable as the core knows it: the main loop tells it each change (AGNI_CABLE). The stack's
 * first word of it at a start with the front off waited for 200 ms at most, not a sheet's figure:
 * to try on the unit. */
#define CABLE_MS 200u

/* Once the cable is out, the polarity guard opens as its gate falls through R1, 10 kOhm, with the
 * 4.7 uF at the module's VBUS (BOARD.md): 52 ms a time constant at the most. Until then the guard's
 * body diode feeds the unit, and the cells would read its drop lower: the core hears of it, and
 * tests them, once the gate is down. */
#define GUARD_MS 500u

static bool cable;
bool port_cable(void) { return cable; }

/* Asleep in System ON: Zephyr's idle waits for the next event or timeout. */
static void nap(uint32_t ms)
{
    if (!woke_alarm && !woke_button && !woke_lid && edges_in == edges_out)
        (void)k_sem_take(&wake, K_MSEC(ms));
}

static bool take(volatile bool *flag)
{
    const unsigned int key = irq_lock();
    const bool was = *flag;
    *flag = false;
    irq_unlock(key);
    return was;
}

int main(void)
{
    const uint32_t why = nrf_reset_resetreas_get(NRF_RESET);  /* clock_start() clears it */
    pins();
    boot_begin((uint16_t)why, fell(why), KEPT, CARRIES_THREAD ? BOOT_THREAD : BOOT_ZIGBEE,
               boot_is_img_confirmed(), die_c());
    clock_start();
    boot_step(BOOT_CLOCK, BOOTLOG_GOOD, 0);
    usb_start();
    boot_step(BOOT_USB, BOOTLOG_GOOD, 0);
    if (port_lid()) {  /* the front off at the start: asleep until it is on, the core not woken, */
        reset_held(false);
        if (!usb_wait(CABLE_MS))  /* unless the cable is in */
            standby(BOOTLOG_END_NOT_ON);
    }
    cable = usb_cable();
    watchdog();
    vcom_init();
    find_fitted();
    programs_find();
    boot_step(BOOT_PARTS, BOOTLOG_GOOD, 0);
    radio_core(true);
    radio_start();
    boot_step(BOOT_RADIO, BOOTLOG_GOOD, 0);
    agni_wake(AGNI_START);
    programs_check();  /* the network the settings keep: the other program at once where it is */
    boot_done();
    take_found();
    next_tick = port_ms() + TICK_MS;

    for (;;) {
        if (wdt_channel >= 0)
            (void)wdt_feed(WDT, wdt_channel);
        boot_ran(port_ms() / 1000u);
        if (take(&woke_lid)) {
            lid_sleep = false;  /* the core asks for it again where the cells are still spent */
            for (unsigned k = 0; k < BUTTONS; k++)
                line_on(buttons[k].pin, true);
            agni_wake(AGNI_LID);
        }
        if (usb_cable() != cable) {
            if (cable)
                k_msleep(GUARD_MS);
            if (usb_cable() != cable) {
                cable = !cable;
                agni_wake(AGNI_CABLE);
            }
        }
        if (lid_sleep && !cable) {
            reset_held(false);
            standby(0);  /* the core's reason: the front off, or the cells spent */
        }
        if (take(&woke_button)) {
            k_msleep(SETTLE_MS);
            take(&woke_button);
            if (lid_sleep)  /* the front off with the cable in: the reset button alone */
                reset_held(true);
            else
                agni_wake(AGNI_BUTTON);
        }
        if (take(&woke_alarm) && alarm_utc) {
            if ((int32_t)(port_clock() - alarm_utc) >= 0) {
                alarm_utc = 0;
                agni_wake(AGNI_ALARM);
            } else
                alarm_arm();  /* more than an hour ahead, or the timer early */
        }
        while (edges_out != edges_in) {
            const uint8_t k = edges_out;
            if (probing)
                probe(edges[k % 8u].high, edges[k % 8u].ms);
            else if (fitted & FITTED_DCF77)
                dcf77_edge(edges[k % 8u].high == drop_high, edges[k % 8u].ms);
            edges_out = (uint8_t)(k + 1u);
        }
        keep_found();
        programs_check();
        radio_poll();
        usb_events();

        const uint32_t now = port_ms();
        if (probing && (int32_t)(now - probe_until) >= 0) {
            probing = false;  /* none found at this start */
            dcf_power();
        }
        if ((int32_t)(now - next_tick) >= 0) {
            next_tick += TICK_MS;
            if ((int32_t)(now - next_tick) >= 0)
                next_tick = now + TICK_MS;  /* a long stop, by the debugger */
            if (!lid_sleep)  /* the front off with the cable in: no readings, no regulation */
                agni_wake(AGNI_TICK);
        }
        if (ui_at && (int32_t)(now - ui_at) >= 0) {
            ui_at = 0;
            agni_wake(AGNI_BUTTON);
        }
        piezo_step(now);
        if (loader_at && (int32_t)(now - loader_at) >= 0)
            sys_reboot(SYS_REBOOT_WARM);

        uint32_t next = next_tick - now;
        if (ui_at && ui_at - now < next)
            next = ui_at - now;
        if (ringing && piezo_in(now) < next)
            next = piezo_in(now);
        if (radio_due(now) < next)
            next = radio_due(now);
        if (loader_at && loader_at - now < next)
            next = loader_at - now;
        if ((int32_t)next > 0) {
            radio_core(false);  /* ZBOSS's thread may take the core while the loop naps */
            nap(next);
            radio_core(true);
        }
    }
}
