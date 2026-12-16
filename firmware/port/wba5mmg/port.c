/* The port for ST STM32WBA5MMG on STM32CubeWBA: the processor's side, its main loop and its sleep
 * (WBA5MMG.md; the unit as PRINCIPLE.md describes it on the WB5MMG). The radio is in radio.c.
 *
 * Written against ST's LL drivers, stm32wbaxx-hal-driver v1.11.0, and CMSIS: their headers alone,
 * no maker's SDK; `make wba5mmg ST=<folder>` holds it to them, tools/st_headers.sh fetches them.
 * `make image-wba` builds the whole program with the radio's stacks (radio.c). Each figure that is
 * not a sheet's is marked. */

#include "stm32wbaxx.h"
#include "stm32wbaxx_ll_adc.h"
#include "stm32wbaxx_ll_bus.h"
#include "stm32wbaxx_ll_cortex.h"
#include "stm32wbaxx_ll_exti.h"
#include "stm32wbaxx_ll_gpio.h"
#include "stm32wbaxx_ll_i2c.h"
#include "stm32wbaxx_ll_iwdg.h"
#include "stm32wbaxx_ll_lptim.h"
#include "stm32wbaxx_ll_pwr.h"
#include "stm32wbaxx_ll_rcc.h"
#include "stm32wbaxx_ll_rtc.h"
#include "stm32wbaxx_ll_spi.h"
#include "stm32wbaxx_ll_system.h"
#include "stm32wbaxx_ll_tim.h"

#include "../port.h"
#include "../../core/agni.h"
#include "../../core/clock.h"
#include "../../core/dcf77.h"
#include "radio.h"

/* The 32 MHz crystal undivided, in range 1 with the step-down converter, as the radio wants it and
 * ST's Zigbee_TempMeas_Server_SED for the NUCLEO-WBA55CG runs (STM32CubeWBA v1.11.0, main.c);
 * ST's clock manager sets it and brings it back after Stop (radio.c). */
#define HCLK_HZ 32000000u

/* The port's interrupts below the radio's, which ST sets at 0, 1 and 5 (st/app_conf.h). */
#define PORT_IRQ_PRIO 6u

/* --- the pins (WBA5MMG.md, The pins) --------------------------------------------------------- */

#define RELAY_IN1 GPIOA, LL_GPIO_PIN_10
#define RELAY_IN2 GPIOA, LL_GPIO_PIN_9
#define DCF_T GPIOB, LL_GPIO_PIN_14
#define DCF_PON GPIOB, LL_GPIO_PIN_13
#define LIGHT GPIOB, LL_GPIO_PIN_12
#define LIGHT_FOUND GPIOB, LL_GPIO_PIN_11
#define DIVIDER GPIOA, LL_GPIO_PIN_7
#define PIEZO GPIOA, LL_GPIO_PIN_4
#define PIEZO_N GPIOA, LL_GPIO_PIN_3
#define LID GPIOB, LL_GPIO_PIN_7
#define LCD_RST GPIOB, LL_GPIO_PIN_3
#define LCD_SCS GPIOB, LL_GPIO_PIN_5
#define LCD_SI GPIOA, LL_GPIO_PIN_15
#define LCD_SCLK GPIOB, LL_GPIO_PIN_4
#define LCD_POWER GPIOA, LL_GPIO_PIN_12  /* the display's P-MOSFET, on when low */
#define VCOM GPIOA, LL_GPIO_PIN_11
#define SCL GPIOB, LL_GPIO_PIN_2
#define SDA GPIOB, LL_GPIO_PIN_1
#define SENSORS GPIOB, LL_GPIO_PIN_0

/* The outputs held through Standby, all but PA7, which with PA2 may glitch in a hold (ES0592
 * Rev 7, 2.2.20) and has the board's pull-down. */
#define HELD_A (LL_GPIO_PIN_3 | LL_GPIO_PIN_4 | LL_GPIO_PIN_9 | LL_GPIO_PIN_10 | LL_GPIO_PIN_11 \
                | LL_GPIO_PIN_12 | LL_GPIO_PIN_15)
#define HELD_B (LL_GPIO_PIN_0 | LL_GPIO_PIN_1 | LL_GPIO_PIN_2 | LL_GPIO_PIN_3 | LL_GPIO_PIN_4 \
                | LL_GPIO_PIN_5 | LL_GPIO_PIN_12 | LL_GPIO_PIN_13)

/* The buttons to ground, on the processor's pull-ups; which pad is which is the board's. */
static const struct {
    GPIO_TypeDef *port;
    uint32_t pin, line, source_port, source_line;
    uint8_t bit;
} buttons[] = {
    {GPIOA, LL_GPIO_PIN_2, LL_EXTI_LINE_2, LL_EXTI_CONFIG_PORTA, LL_EXTI_CONFIG_LINE2, BUTTON_UP},
    {GPIOB, LL_GPIO_PIN_9, LL_EXTI_LINE_9, LL_EXTI_CONFIG_PORTB, LL_EXTI_CONFIG_LINE9,
     BUTTON_DOWN},
    {GPIOA, LL_GPIO_PIN_5, LL_EXTI_LINE_5, LL_EXTI_CONFIG_PORTA, LL_EXTI_CONFIG_LINE5, BUTTON_OK},
    {GPIOC, LL_GPIO_PIN_13, LL_EXTI_LINE_13, LL_EXTI_CONFIG_PORTC, LL_EXTI_CONFIG_LINE13,
     BUTTON_ESC},
    {GPIOB, LL_GPIO_PIN_8, LL_EXTI_LINE_8, LL_EXTI_CONFIG_PORTB, LL_EXTI_CONFIG_LINE8,
     BUTTON_MENU},
    {GPIOB, LL_GPIO_PIN_6, LL_EXTI_LINE_6, LL_EXTI_CONFIG_PORTB, LL_EXTI_CONFIG_LINE6,
     BUTTON_FUNCTION},
    {GPIOA, LL_GPIO_PIN_1, LL_EXTI_LINE_1, LL_EXTI_CONFIG_PORTA, LL_EXTI_CONFIG_LINE1,
     BUTTON_RESET},
};
#define BUTTONS (sizeof buttons / sizeof buttons[0])

static void output(GPIO_TypeDef *g, uint32_t pin, bool high)
{
    if (high)
        LL_GPIO_SetOutputPin(g, pin);
    else
        LL_GPIO_ResetOutputPin(g, pin);
    LL_GPIO_SetPinOutputType(g, pin, LL_GPIO_OUTPUT_PUSHPULL);
    LL_GPIO_SetPinPull(g, pin, LL_GPIO_PULL_NO);
    LL_GPIO_SetPinMode(g, pin, LL_GPIO_MODE_OUTPUT);
}

static void input(GPIO_TypeDef *g, uint32_t pin, uint32_t pull)
{
    LL_GPIO_SetPinPull(g, pin, pull);
    LL_GPIO_SetPinMode(g, pin, LL_GPIO_MODE_INPUT);
}

static void alternate(GPIO_TypeDef *g, uint32_t pin, uint32_t af, bool open_drain)
{
    if (pin < LL_GPIO_PIN_8)
        LL_GPIO_SetAFPin_0_7(g, pin, af);
    else
        LL_GPIO_SetAFPin_8_15(g, pin, af);
    LL_GPIO_SetPinOutputType(g, pin,
                             open_drain ? LL_GPIO_OUTPUT_OPENDRAIN : LL_GPIO_OUTPUT_PUSHPULL);
    LL_GPIO_SetPinPull(g, pin, LL_GPIO_PULL_NO);
    LL_GPIO_SetPinMode(g, pin, LL_GPIO_MODE_ALTERNATE);
}

static bool high(GPIO_TypeDef *g, uint32_t pin) { return LL_GPIO_IsInputPinSet(g, pin) != 0; }

/* --- time: the SysTick for waits of milliseconds, a spin for microseconds -------------------- */

static volatile uint32_t ticks;
void SysTick_Handler(void) { ticks++; }

static void ms_count(bool on)
{
    if (on) {
        SysTick->LOAD = HCLK_HZ / 1000u - 1u;
        SysTick->VAL = 0;
        SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk
                      | SysTick_CTRL_ENABLE_Msk;
    } else
        SysTick->CTRL = 0;
}

static void wait_ms(uint32_t ms)  /* in Sleep, the peripherals running */
{
    ms_count(true);
    const uint32_t from = ticks;
    while (ticks - from < ms)
        __WFI();
    ms_count(false);
}

static void spin_us(uint32_t us)  /* at least so long: a loop of more than 4 cycles a turn */
{
    for (volatile uint32_t n = us * (HCLK_HZ / 4000000u); n; n--) {
    }
}

static bool until(volatile uint32_t *reg, uint32_t mask, uint32_t want)  /* false: 10 ms past */
{
    for (uint32_t n = HCLK_HZ / 400u; n; n--)
        if ((*reg & mask) == want)
            return true;
    return false;
}

static uint32_t any(volatile uint32_t *reg, uint32_t mask)  /* the bits that came; 0: 10 ms past */
{
    for (uint32_t n = HCLK_HZ / 400u; n; n--)
        if (*reg & mask)
            return *reg & mask;
    return 0;
}

/* --- the clock: the RTC on the module's 32 kHz crystal, kept by the rail ---------------------- */

#define KEPT_MARK 0x41474E49u  /* in backup register 0 once the clock was set */
/* The module's crystal at its least drive, medium-low, 450 nA (DS14127 Rev 10, the LSE's table),
 * as ST's example drives it. Its accuracy is not given (DS14801 Rev 4), so the clock is not
 * calibrated: open. */

static uint32_t ms_base;  /* port_ms() is the RTC's milliseconds less this */

static uint32_t bcd(uint32_t v) { return (v >> 4) * 10u + (v & 15u); }
static uint32_t to_bcd(uint32_t v) { return (v / 10u) << 4 | v % 10u; }

/* The RTC read twice until alike, its shadow registers bypassed; UTC from 2000 and 1/256 s. */
static uint32_t rtc_read(uint32_t *sub)
{
    uint32_t ssr, tr, dr;
    do {
        ssr = RTC->SSR;
        tr = RTC->TR;
        dr = RTC->DR;
    } while (ssr != RTC->SSR || tr != RTC->TR || dr != RTC->DR);
    *sub = 255u - (ssr & 255u);
    return clock_utc((uint16_t)(2000u + bcd(dr >> 16 & 0xFFu)), (uint8_t)bcd(dr >> 8 & 0x1Fu),
                     (uint8_t)bcd(dr & 0x3Fu), (uint8_t)bcd(tr >> 16 & 0x3Fu),
                     (uint8_t)bcd(tr >> 8 & 0x7Fu), 0, false) + bcd(tr & 0x7Fu);
}

static uint32_t rtc_ms(void)  /* modulo 2^32, as port_ms() */
{
    uint32_t sub;
    const uint32_t s = rtc_read(&sub);
    return s * 1000u + sub * 1000u / 256u;
}

static void fields(uint32_t utc, uint32_t *tr, uint32_t *dr)
{
    uint16_t y, minute;
    uint8_t mo, d, wd;
    clock_date(utc, &y, &mo, &d);
    clock_local(utc, 0, false, &wd, &minute);
    *tr = to_bcd(minute / 60u) << 16 | to_bcd(minute % 60u) << 8 | to_bcd(utc % 60u);
    *dr = to_bcd(y - 2000u) << 16 | (wd + 1u) << 13 | to_bcd(mo) << 8 | to_bcd(d);
}

static void rtc_write(uint32_t utc)
{
    uint32_t tr, dr;
    fields(utc, &tr, &dr);
    LL_RTC_DisableWriteProtection(RTC);
    LL_RTC_EnableInitMode(RTC);
    until(&RTC->ICSR, RTC_ICSR_INITF, RTC_ICSR_INITF);
    LL_RTC_SetAsynchPrescaler(RTC, 127);  /* 32 768 / 128 / 256: 1 Hz */
    LL_RTC_SetSynchPrescaler(RTC, 255);
    LL_RTC_SetHourFormat(RTC, LL_RTC_HOURFORMAT_24HOUR);
    RTC->TR = tr;
    RTC->DR = dr;
    LL_RTC_DisableInitMode(RTC);
    LL_RTC_EnableWriteProtection(RTC);
}

static void rtc_start(void)
{
    LL_PWR_EnableBkUpAccess();
    if (!LL_RCC_LSE_IsReady()) {
        LL_RCC_LSE_SetDriveCapability(LL_RCC_LSEDRIVE_MEDIUMLOW);
        LL_RCC_LSE_Enable();
        while (!LL_RCC_LSE_IsReady()) {
        }
    }
    if (LL_RCC_GetRTCClockSource() != LL_RCC_RTC_CLKSOURCE_LSE)
        LL_RCC_SetRTCClockSource(LL_RCC_RTC_CLKSOURCE_LSE);
    LL_APB7_GRP1_EnableClock(LL_APB7_GRP1_PERIPH_RTCAPB);
    if (!LL_RTC_IsActiveFlag_INITS(RTC)) {  /* the backup domain new: the clock from 2000 */
        LL_RTC_BKP_SetRegister(RTC, LL_RTC_BKP_DR0, 0);
        rtc_write(0);
    }
    LL_RTC_DisableWriteProtection(RTC);
    LL_RTC_EnableShadowRegBypass(RTC);
    LL_RTC_EnableWriteProtection(RTC);
    ms_base = rtc_ms();
}

uint32_t port_clock(void)
{
    uint32_t sub;
    return rtc_read(&sub);
}

bool port_clock_kept(void) { return LL_RTC_BKP_GetRegister(RTC, LL_RTC_BKP_DR0) == KEPT_MARK; }

void port_clock_set(uint32_t utc)
{
    const uint32_t before = rtc_ms();
    rtc_write(utc);
    ms_base += rtc_ms() - before;  /* port_ms() runs on through the change */
    LL_RTC_BKP_SetRegister(RTC, LL_RTC_BKP_DR0, KEPT_MARK);
}

uint32_t port_ms(void) { return rtc_ms() - ms_base; }

/* Alarm A at an alarm's second: its date, hours, minutes and seconds all compared. */
void port_alarm(uint32_t utc)
{
    LL_RTC_DisableWriteProtection(RTC);
    LL_RTC_ALMA_Disable(RTC);
    LL_RTC_DisableIT_ALRA(RTC);
    if (utc) {
        uint32_t tr, dr;
        fields(utc, &tr, &dr);
        RTC->ALRMAR = (dr & 0x3Fu) << 24 | tr;
        RTC->ALRMASSR = 0;
        LL_RTC_ClearFlag_ALRA(RTC);
        LL_RTC_EnableIT_ALRA(RTC);
        LL_RTC_ALMA_Enable(RTC);
    }
    LL_RTC_EnableWriteProtection(RTC);
}

/* The wake-up timer at RTCCLK / 16, 2048 Hz: the next of the readings, the ui's wakes and the
 * piezo's steps, at most 32 s on; 0 stops it. */
static void wake_after(uint32_t ms)
{
    uint32_t n = ms * 2048u / 1000u;
    n = n < 1u ? 1u : n > 0xFFFFu ? 0xFFFFu : n;
    LL_RTC_DisableWriteProtection(RTC);
    LL_RTC_WAKEUP_Disable(RTC);
    LL_RTC_DisableIT_WUT(RTC);
    until(&RTC->ICSR, RTC_ICSR_WUTWF, RTC_ICSR_WUTWF);
    LL_RTC_ClearFlag_WUT(RTC);
    if (ms) {
        LL_RTC_WAKEUP_SetClock(RTC, LL_RTC_WAKEUPCLOCK_DIV_16);
        LL_RTC_WAKEUP_SetAutoReload(RTC, n - 1u);
        LL_RTC_EnableIT_WUT(RTC);
        LL_RTC_WAKEUP_Enable(RTC);
    }
    LL_RTC_EnableWriteProtection(RTC);
}

/* --- the events the interrupts leave for the main loop ---------------------------------------- */

static volatile bool woke_alarm, woke_button, woke_lid;
static volatile struct { bool high; uint32_t ms; } edges[8];  /* T's level after each edge */
static volatile uint8_t edges_in, edges_out;

/* A word the flash cannot read back, as a write cut by a power loss may leave it, raises the
 * NMI (RM0493 Rev 7, 7.9.10); the flag is cleared and the read goes on, the record then failing
 * its check. Nothing else raises the NMI here: the clock security is not used. */
void NMI_Handler(void)
{
    if (FLASH->ECCR & FLASH_ECCR_ECCD)
        FLASH->ECCR |= FLASH_ECCR_ECCD;
}

void RTC_IRQHandler(void)  /* the alarm and the wake-up timer on one line */
{
    if (LL_RTC_IsActiveFlag_ALRA(RTC)) {
        LL_RTC_ClearFlag_ALRA(RTC);
        woke_alarm = true;
    }
    if (LL_RTC_IsActiveFlag_WUT(RTC))
        LL_RTC_ClearFlag_WUT(RTC);
}

static void lines(void)  /* the pins' lines: the buttons, the lid, DCF77's T */
{
    const uint32_t pending = (EXTI->RPR1 | EXTI->FPR1) & 0xFFFFu;
    LL_EXTI_ClearRisingFlag_0_31(pending);
    LL_EXTI_ClearFallingFlag_0_31(pending);
    if (pending & LL_EXTI_LINE_7)
        woke_lid = true;
    if (pending & LL_EXTI_LINE_14) {
        const uint8_t k = edges_in;
        edges[k % 8u].high = high(DCF_T);
        edges[k % 8u].ms = port_ms();
        edges_in = (uint8_t)(k + 1u);
    }
    if (pending & ~(LL_EXTI_LINE_7 | LL_EXTI_LINE_14))
        woke_button = true;
}

void EXTI1_IRQHandler(void) { lines(); }
void EXTI2_IRQHandler(void) { lines(); }
void EXTI5_IRQHandler(void) { lines(); }
void EXTI6_IRQHandler(void) { lines(); }
void EXTI7_IRQHandler(void) { lines(); }
void EXTI8_IRQHandler(void) { lines(); }
void EXTI9_IRQHandler(void) { lines(); }
void EXTI13_IRQHandler(void) { lines(); }
void EXTI14_IRQHandler(void) { lines(); }

static void line_on(uint32_t line, bool on)
{
    if (on) {
        LL_EXTI_EnableRisingTrig_0_31(line);
        LL_EXTI_EnableFallingTrig_0_31(line);
        LL_EXTI_EnableIT_0_31(line);
    } else
        LL_EXTI_DisableIT_0_31(line);
}

/* --- the sensors on I2C3, powered from PB0 with their pull-ups ------------------------------- */

#define SHT45 0x44
#define OPT3001 0x45
/* 100 kHz from PCLK7 at 32 MHz: SCLDEL 4, SDADEL 2, SCLH 15, SCLL 19, as RM0434's table 209 gives
 * them for 16 MHz, PRESC 7 keeping their steps of 250 ns; the I2C is the same block. */
#define I2C_TIMING 0x70420F13u

static void sensors(bool on)
{
    if (on) {
        output(SENSORS, true);
        LL_APB7_GRP1_EnableClock(LL_APB7_GRP1_PERIPH_I2C3);
        LL_RCC_SetI2CClockSource(LL_RCC_I2C3_CLKSOURCE_PCLK7);
        alternate(SCL, LL_GPIO_AF_6, true);
        alternate(SDA, LL_GPIO_AF_6, true);
        LL_I2C_Disable(I2C3);
        LL_I2C_SetTiming(I2C3, I2C_TIMING);
        LL_I2C_Enable(I2C3);
        wait_ms(1);  /* the SHT45 up within 1 ms (SHT4x V7.3, table 5) */
    } else {
        LL_I2C_Disable(I2C3);
        LL_APB7_GRP1_DisableClock(LL_APB7_GRP1_PERIPH_I2C3);
        output(SCL, false);  /* held low while they are off (4.8) */
        output(SDA, false);
        output(SENSORS, false);
    }
}

static bool i2c_done(void)  /* the stop sent; false where the address or a byte was refused */
{
    const bool stopped = until(&I2C3->ISR, I2C_ISR_STOPF, I2C_ISR_STOPF);
    const bool nack = LL_I2C_IsActiveFlag_NACK(I2C3) != 0;
    LL_I2C_ClearFlag_NACK(I2C3);
    LL_I2C_ClearFlag_STOP(I2C3);
    return stopped && !nack;
}

static bool i2c_write(uint8_t addr, const uint8_t *d, uint32_t n)
{
    LL_I2C_HandleTransfer(I2C3, (uint32_t)addr << 1, LL_I2C_ADDRSLAVE_7BIT, n,
                          LL_I2C_MODE_AUTOEND, LL_I2C_GENERATE_START_WRITE);
    for (uint32_t k = 0; k < n; k++) {
        if (any(&I2C3->ISR, I2C_ISR_TXIS | I2C_ISR_NACKF) != I2C_ISR_TXIS) {
            i2c_done();
            return false;
        }
        LL_I2C_TransmitData8(I2C3, d[k]);
    }
    return i2c_done();
}

static bool i2c_read(uint8_t addr, uint8_t *d, uint32_t n)
{
    LL_I2C_HandleTransfer(I2C3, (uint32_t)addr << 1, LL_I2C_ADDRSLAVE_7BIT, n,
                          LL_I2C_MODE_AUTOEND, LL_I2C_GENERATE_START_READ);
    for (uint32_t k = 0; k < n; k++) {
        if (any(&I2C3->ISR, I2C_ISR_RXNE | I2C_ISR_NACKF) != I2C_ISR_RXNE) {
            i2c_done();
            return false;
        }
        d[k] = LL_I2C_ReceiveData8(I2C3);
    }
    return i2c_done();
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
        wait_ms(5);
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
        wait_ms(113);
        ok = i2c_write(OPT3001, &result, 1) && i2c_read(OPT3001, r, 2);
    }
    sensors(false);
    if (!ok)
        return false;
    const uint32_t v = ((uint32_t)(r[0] << 8 | r[1]) & 0xFFFu) << (r[0] >> 4);
    *lux = (uint16_t)(v / 100u > 0xFFFFu ? 0xFFFFu : v / 100u);
    return true;
}

/* --- the cells through their divider, on ADC4_IN3 --------------------------------------------- */

static uint32_t vdda_mv = 3300;  /* VREF+, measured at each reading */
static uint16_t rest_mv, dip_mv;

/* ADC4 on HCLK halved, 16 MHz, of at most 55 MHz; its regulator, then its calibration (DS14127
 * Rev 10, the ADC's table; stm32wbaxx_ll_adc.h). VREFINT sampled with the first common time, the
 * divider with the second. */
static void adc(bool on)
{
    ADC_Common_TypeDef *common = __LL_ADC_COMMON_INSTANCE(ADC4);
    if (on) {
        LL_RCC_SetADCClockSource(LL_RCC_ADC_CLKSOURCE_HCLK);
        LL_AHB4_GRP1_EnableClock(LL_AHB4_GRP1_PERIPH_ADC4);
        LL_ADC_SetCommonClock(common, LL_ADC_CLOCK_ASYNC_DIV2);
        LL_ADC_SetCommonPathInternalCh(common, LL_ADC_PATH_INTERNAL_VREFINT);
        LL_ADC_EnableInternalRegulator(ADC4);
        until(&ADC4->ISR, ADC_ISR_LDORDY, ADC_ISR_LDORDY);  /* within 25 us */
        LL_ADC_StartCalibration(ADC4);
        until(&ADC4->CR, ADC_CR_ADCAL, 0);
        LL_ADC_ClearFlag_EOCAL(ADC4);
        LL_ADC_REG_SetSequencerConfigurable(ADC4, LL_ADC_REG_SEQ_FIXED);
        LL_ADC_REG_SetOverrun(ADC4, LL_ADC_REG_OVR_DATA_OVERWRITTEN);
        LL_ADC_SetSamplingTimeCommonChannels(ADC4, LL_ADC_SAMPLINGTIME_COMMON_1,
                                             LL_ADC_SAMPLINGTIME_814CYCLES_5);
        LL_ADC_SetSamplingTimeCommonChannels(ADC4, LL_ADC_SAMPLINGTIME_COMMON_2,
                                             LL_ADC_SAMPLINGTIME_79CYCLES_5);
        LL_ADC_SetChannelSamplingTime(ADC4, LL_ADC_CHANNEL_VREFINT, LL_ADC_SAMPLINGTIME_COMMON_1);
        LL_ADC_SetChannelSamplingTime(ADC4, LL_ADC_CHANNEL_3, LL_ADC_SAMPLINGTIME_COMMON_2);
    } else {
        if (LL_ADC_REG_IsConversionOngoing(ADC4)) {
            LL_ADC_REG_StopConversion(ADC4);
            until(&ADC4->CR, ADC_CR_ADSTP, 0);
        }
        if (LL_ADC_IsEnabled(ADC4)) {
            LL_ADC_Disable(ADC4);
            until(&ADC4->CR, ADC_CR_ADEN, 0);
        }
        LL_ADC_SetCommonPathInternalCh(common, LL_ADC_PATH_INTERNAL_NONE);
        LL_ADC_DisableInternalRegulator(ADC4);
        LL_AHB4_GRP1_DisableClock(LL_AHB4_GRP1_PERIPH_ADC4);
    }
}

/* One channel, its oversampling set while the ADC is off, as ADC4 wants it (stm32wbaxx_ll_adc.h,
 * LL_ADC_ConfigOverSamplingRatioShift); ratio 0: none. */
static void adc_channel(uint32_t channel, uint32_t ratio, uint32_t shift, bool continuous)
{
    if (LL_ADC_IsEnabled(ADC4)) {
        LL_ADC_Disable(ADC4);
        until(&ADC4->CR, ADC_CR_ADEN, 0);
    }
    LL_ADC_REG_SetSequencerChannels(ADC4, channel);
    LL_ADC_SetOverSamplingScope(ADC4, ratio ? LL_ADC_OVS_GRP_REGULAR_CONTINUED
                                            : LL_ADC_OVS_DISABLE);
    if (ratio)
        LL_ADC_ConfigOverSamplingRatioShift(ADC4, ratio, shift);
    LL_ADC_REG_SetContinuousMode(ADC4, continuous ? LL_ADC_REG_CONV_CONTINUOUS
                                                  : LL_ADC_REG_CONV_SINGLE);
    LL_ADC_ClearFlag_ADRDY(ADC4);
    LL_ADC_Enable(ADC4);
    until(&ADC4->ISR, ADC_ISR_ADRDY, ADC_ISR_ADRDY);
}

static uint32_t adc_sum(uint32_t channel, uint32_t ratio, uint32_t shift)  /* to 16 bits */
{
    adc_channel(channel, ratio, shift, false);
    LL_ADC_ClearFlag_EOC(ADC4);
    LL_ADC_REG_StartConversion(ADC4);
    until(&ADC4->ISR, ADC_ISR_EOC, ADC_ISR_EOC);
    return LL_ADC_REG_ReadConversionData32(ADC4);
}

/* VREF+ from VREFINT, ST's figure for each part taken at 3.0 V (DS14127 Rev 10, the VREFINT's
 * table), its sampling at least 11.25 us there, 814.5 cycles at 16 MHz, 16 samples in 0.8 ms; then
 * the divider, half the cells, whose two 10 kOhm give the input 5 kOhm: sampled 79.5 cycles,
 * 5.0 us, 256 samples in 1.5 ms, as 12 bits from 6.8 kOhm want 4.75 us (DS14127 Rev 10,
 * table 84). */
uint16_t port_cells_mv(void)
{
    adc(true);
    const uint32_t ref = adc_sum(LL_ADC_CHANNEL_VREFINT, LL_ADC_OVS_RATIO_16,
                                 LL_ADC_OVS_SHIFT_NONE);
    LL_GPIO_SetOutputPin(DIVIDER);
    spin_us(20);
    const uint32_t raw = adc_sum(LL_ADC_CHANNEL_3, LL_ADC_OVS_RATIO_256,
                                 LL_ADC_OVS_SHIFT_RIGHT_4);
    LL_GPIO_ResetOutputPin(DIVIDER);
    adc(false);
    if (ref)
        vdda_mv = VREFINT_CAL_VREF * (uint32_t)*VREFINT_CAL_ADDR * 16u / ref;
    rest_mv = (uint16_t)(2u * vdda_mv * raw / 65520u);
    return rest_mv;
}

uint16_t port_cells_radio_mv(void)
{
    radio_tone(true);
    wait_ms(2);  /* the transmitter's load settled: tried on the unit */
    const uint16_t mv = port_cells_mv();
    radio_tone(false);
    return mv;
}

/* --- the relay's bridge on TIM3's PWM, the cells watched through the pulse -------------------- */

/* The coil kept at its rated 2.2 V on average: one input high through the pulse, the other one
 * the PWM, so that the bridge drives forward and brakes in turn, the coil's current running on
 * through the two low sides between (SLVSFY8B, table 8-3); the share that drives is 2.2 V over
 * what the cells give the coil through the bridge, 22 ohm against 22 + 1.05 (TE PE014F02,
 * SLVSFY8B; calc/budget.py), worked out again from each sample of the cells under the load. Both
 * inputs low at the end: the coil's current goes back to the cells, and the bridge sleeps. */
#define PULSE_MS 20u        /* PRINCIPLE.md, The supply */
#define COIL_MV 2200u       /* the coil's rated voltage */
#define R_COIL 2200u        /* 0.01 ohm */
#define R_BRIDGE 105u
#define CUT_MV 1800u        /* the pulse cut */
#define BRIDGE_ARR (HCLK_HZ / 32000u - 1u)  /* 32 kHz, "tens of kHz": tried on the unit */

static uint32_t brake(uint32_t cells_mv)  /* the PWM input's high time, in the timer's counts */
{
    const uint32_t full = COIL_MV * (R_COIL + R_BRIDGE) / R_COIL;  /* the cells for 100 % */
    if (cells_mv <= full)
        return 0;
    return (BRIDGE_ARR + 1u) - (BRIDGE_ARR + 1u) * full / cells_mv;
}

bool port_relay(bool on)
{
    const uint32_t cells = rest_mv ? rest_mv : port_cells_mv();
    const uint32_t cut_raw = CUT_MV / 2u * 4095u / vdda_mv;
    adc(true);
    LL_GPIO_SetOutputPin(DIVIDER);
    spin_us(20);
    LL_ADC_SetAnalogWDMonitChannels(ADC4, LL_ADC_AWD1, LL_ADC_AWD_CHANNEL_3_REG);
    LL_ADC_ConfigAnalogWDThresholds(ADC4, LL_ADC_AWD1, 4095u, cut_raw);
    adc_channel(LL_ADC_CHANNEL_3, 0, 0, true);
    LL_ADC_ClearFlag_AWD1(ADC4);
    LL_ADC_REG_StartConversion(ADC4);

    /* which way sets the relay is the board's: here IN1 held high sets it */
    const uint32_t held = on ? LL_TIM_CHANNEL_CH1 : LL_TIM_CHANNEL_CH2;
    const uint32_t pwm = on ? LL_TIM_CHANNEL_CH2 : LL_TIM_CHANNEL_CH1;
    LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_TIM3);
    LL_TIM_SetPrescaler(TIM3, 0);
    LL_TIM_SetAutoReload(TIM3, BRIDGE_ARR);
    LL_TIM_OC_SetMode(TIM3, LL_TIM_CHANNEL_CH1, LL_TIM_OCMODE_PWM1);
    LL_TIM_OC_SetMode(TIM3, LL_TIM_CHANNEL_CH2, LL_TIM_OCMODE_PWM1);
    LL_TIM_OC_EnablePreload(TIM3, LL_TIM_CHANNEL_CH1);
    LL_TIM_OC_EnablePreload(TIM3, LL_TIM_CHANNEL_CH2);
    if (on) {
        LL_TIM_OC_SetCompareCH1(TIM3, BRIDGE_ARR + 1u);
        LL_TIM_OC_SetCompareCH2(TIM3, brake(cells));
    } else {
        LL_TIM_OC_SetCompareCH2(TIM3, BRIDGE_ARR + 1u);
        LL_TIM_OC_SetCompareCH1(TIM3, brake(cells));
    }
    LL_TIM_GenerateEvent_UPDATE(TIM3);
    LL_TIM_CC_EnableChannel(TIM3, held | pwm);
    alternate(RELAY_IN1, LL_GPIO_AF_2, false);
    alternate(RELAY_IN2, LL_GPIO_AF_2, false);
    LL_TIM_EnableCounter(TIM3);

    uint32_t least = 4095u;
    bool cut = false;
    ms_count(true);
    const uint32_t from = ticks;
    while (ticks - from < PULSE_MS) {
        if (LL_ADC_IsActiveFlag_EOC(ADC4)) {
            const uint32_t v = LL_ADC_REG_ReadConversionData12(ADC4);
            least = v < least ? v : least;
            const uint32_t b = brake(2u * vdda_mv * v / 4095u);
            if (on)
                LL_TIM_OC_SetCompareCH2(TIM3, b);
            else
                LL_TIM_OC_SetCompareCH1(TIM3, b);
        }
        if (LL_ADC_IsActiveFlag_AWD1(ADC4)) {
            cut = true;
            least = least < cut_raw ? least : cut_raw;
            break;
        }
    }
    ms_count(false);
    output(RELAY_IN1, false);  /* both low: coast, then the bridge sleeps */
    output(RELAY_IN2, false);
    LL_TIM_DisableCounter(TIM3);
    LL_TIM_CC_DisableChannel(TIM3, LL_TIM_CHANNEL_CH1 | LL_TIM_CHANNEL_CH2);
    LL_APB1_GRP1_DisableClock(LL_APB1_GRP1_PERIPH_TIM3);
    adc(false);
    LL_ADC_SetAnalogWDMonitChannels(ADC4, LL_ADC_AWD1, LL_ADC_AWD_DISABLE);
    LL_GPIO_ResetOutputPin(DIVIDER);
    dip_mv = (uint16_t)(2u * vdda_mv * least / 4095u);
    return !cut;
}

uint16_t port_pulse_mv(void) { return dip_mv; }

/* --- the buttons, the lid switch, what is fitted ---------------------------------------------- */

static uint8_t fitted;
static bool lid_sleep;
static void lcd_power(bool on);

/* The function button is found by its first press, as one not pressed reads like none. */
uint8_t port_buttons(void)
{
    uint8_t b = 0;
    for (unsigned k = 0; k < BUTTONS; k++)
        if (!high(buttons[k].port, buttons[k].pin))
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

static bool dcf_on, probing, drop_high;  /* the core's wish; the search; the drop's level */
static uint32_t probe_until, segment_at;
static uint8_t seconds;  /* seconds in a row that look like DCF77's */
static bool pulse_seen, pulse_high;

static void dcf_power(void)
{
    const bool awake = dcf_on || probing;
    output(DCF_PON, !awake);  /* PON low wakes it */
    if (awake)
        input(DCF_T, LL_GPIO_PULL_NO);
    else
        LL_GPIO_SetPinMode(DCF_T, LL_GPIO_MODE_ANALOG);
    line_on(LL_EXTI_LINE_14, awake);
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

/* The front light by PB11 pulled down: high where its resistance is fitted; the light sensor by
 * its answer at 0x45. */
static void find_fitted(void)
{
    input(LIGHT_FOUND, LL_GPIO_PULL_DOWN);
    spin_us(50);
    fitted = 0;
    if (high(LIGHT_FOUND))
        fitted |= FITTED_LIGHT;
    LL_GPIO_SetPinPull(LIGHT_FOUND, LL_GPIO_PULL_NO);
    LL_GPIO_SetPinMode(LIGHT_FOUND, LL_GPIO_MODE_ANALOG);
    sensors(true);
    if (i2c_write(OPT3001, (const uint8_t *)0, 0))
        fitted |= FITTED_LIGHT_SENSOR;
    sensors(false);
}

/* What the core kept found: the function button and DCF77; DCF77 not kept is sought anew. */
static void take_found(void)
{
    const uint8_t kept = agni_found();
    fitted |= kept & (FITTED_FUNCTION | FITTED_DCF77);
    drop_high = kept & FOUND_DROP_HIGH;
    if (!(kept & FITTED_DCF77) && !lid_sleep) {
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

uint8_t port_fitted(void) { return fitted; }

void port_dcf77(bool on)
{
    dcf_on = on;
    dcf_power();
}

/* The front off, or the cells spent: the display off, the readings stopped, and the main loop
 * puts the processor in Standby (standby()). */
void port_sleep_lid(void)
{
    radio_listen_end();
    lid_sleep = true;
    lcd_power(false);
    for (unsigned k = 0; k < BUTTONS; k++)
        line_on(buttons[k].line, false);
    port_alarm(0);
    probing = false;
    port_dcf77(false);
}

/* --- the display: SPI1 at 1 MHz, SCS, RST, VCOM from LPTIM2 ----------------------------------- */

/* A line: its address AG0 first, its 300 dots, 36 dummy cycles; 344 clocks, 43 B; 0 black; SCS
 * high 4 ms before the first clock and 1 ms after the last; SCLK at most 1.5 MHz
 * (TQ3C-8EAF0-E1YCA08-00, 9-1, 9-2, its timing table). */
#define LCD_LINES 240u
static uint8_t lcd_done[LCD_LINES / 8u];  /* the lines written since the start */
static bool lcd_shown, lcd_off = true;  /* off from the start until the first writing */

static void spi_send(uint8_t b)
{
    until(&SPI1->SR, SPI_SR_TXP, SPI_SR_TXP);
    LL_SPI_TransmitData8(SPI1, b);
}

/* 1 Hz, 50 %, on the crystal, running in Stop 1 (DS14127 Rev 10, table 10); the channel set while
 * the timer is off, the reload above the compare (stm32wbaxx_ll_lptim.h). */
static void vcom_start(void)
{
    LL_RCC_SetLPTIMClockSource(LL_RCC_LPTIM2_CLKSOURCE_LSE);
    LL_APB1_GRP2_EnableClock(LL_APB1_GRP2_PERIPH_LPTIM2);
    LL_LPTIM_CC_EnableChannel(LPTIM2, LL_LPTIM_CHANNEL_CH1);
    LL_LPTIM_Enable(LPTIM2);
    LL_LPTIM_SetAutoReload(LPTIM2, 32767);
    until(&LPTIM2->ISR, LPTIM_ISR_ARROK, LPTIM_ISR_ARROK);
    LL_LPTIM_OC_SetCompareCH1(LPTIM2, 16384);
    until(&LPTIM2->ISR, LPTIM_ISR_CMP1OK, LPTIM_ISR_CMP1OK);
    alternate(VCOM, LL_GPIO_AF_14, false);
    LL_LPTIM_StartCounter(LPTIM2, LL_LPTIM_OPERATING_MODE_CONTINUOUS);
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
        output(LCD_POWER, false);
        output(LCD_RST, true);
        return;
    }
    LL_APB1_GRP2_ForceReset(LL_APB1_GRP2_PERIPH_LPTIM2);  /* VCOM's timer stopped whole */
    LL_APB1_GRP2_ReleaseReset(LL_APB1_GRP2_PERIPH_LPTIM2);
    LL_APB1_GRP2_DisableClock(LL_APB1_GRP2_PERIPH_LPTIM2);
    output(VCOM, false);
    output(LCD_SCS, false);
    output(LCD_SI, false);
    output(LCD_SCLK, false);
    wait_ms(1);  /* t3 */
    output(LCD_RST, true);
    wait_ms(1);  /* t4 */
    output(LCD_POWER, true);
    output(LCD_RST, false);
    lcd_shown = false;
    for (unsigned b = 0; b < sizeof lcd_done; b++)
        lcd_done[b] = 0;
}

/* SPI1 sends alone, its NSS by software and held high inside, as stm32wbaxx_ll_spi.h sets a master
 * so; 32 MHz / 32, 1 MHz. */
void port_lcd(uint16_t first, uint16_t count, const uint8_t *lines)
{
    lcd_power(true);
    LL_RCC_SetSPIClockSource(LL_RCC_SPI1_CLKSOURCE_PCLK2);
    LL_APB2_GRP1_EnableClock(LL_APB2_GRP1_PERIPH_SPI1);
    LL_SPI_SetMode(SPI1, LL_SPI_MODE_MASTER);
    LL_SPI_SetClockPolarity(SPI1, LL_SPI_POLARITY_LOW);
    LL_SPI_SetClockPhase(SPI1, LL_SPI_PHASE_1EDGE);
    LL_SPI_SetBaudRatePrescaler(SPI1, LL_SPI_BAUDRATEPRESCALER_DIV32);
    LL_SPI_SetTransferBitOrder(SPI1, LL_SPI_MSB_FIRST);
    LL_SPI_SetTransferDirection(SPI1, LL_SPI_SIMPLEX_TX);
    LL_SPI_SetNSSMode(SPI1, LL_SPI_NSS_SOFT);
    LL_SPI_SetInternalSSLevel(SPI1, LL_SPI_SS_LEVEL_HIGH);
    LL_SPI_SetDataWidth(SPI1, LL_SPI_DATAWIDTH_8BIT);
    LL_SPI_Enable(SPI1);
    alternate(LCD_SCLK, LL_GPIO_AF_5, false);
    alternate(LCD_SI, LL_GPIO_AF_5, false);

    LL_GPIO_SetOutputPin(LCD_SCS);
    wait_ms(4);
    LL_SPI_StartMasterTransfer(SPI1);
    for (uint16_t k = 0; k < count; k++) {
        const uint16_t line = (uint16_t)(first + k);
        spi_send((uint8_t)(__RBIT(line) >> 24));  /* AG0 first */
        for (unsigned b = 0; b < 38u; b++)        /* the last 4 bits begin the dummies */
            spi_send((uint8_t)~lines[k * 38u + b]);
        for (unsigned b = 0; b < 4u; b++)
            spi_send(0);
        if (line < LCD_LINES)
            lcd_done[line / 8u] |= (uint8_t)(1u << line % 8u);
    }
    until(&SPI1->SR, SPI_SR_TXC, SPI_SR_TXC);
    wait_ms(1);
    LL_GPIO_ResetOutputPin(LCD_SCS);
    LL_SPI_Disable(SPI1);
    output(LCD_SCLK, false);
    output(LCD_SI, false);
    LL_APB2_GRP1_DisableClock(LL_APB2_GRP1_PERIPH_SPI1);

    if (!lcd_shown) {  /* the whole picture written: RST low, 1 ms, then VCOM (6-2, t2; 8) */
        unsigned n = 0;
        for (unsigned b = 0; b < sizeof lcd_done; b++)
            n += lcd_done[b] == 0xFFu;
        if (n == sizeof lcd_done) {
            LL_GPIO_ResetOutputPin(LCD_RST);
            wait_ms(1);
            vcom_start();
            lcd_shown = true;
        }
    }
}

/* --- the front light on TIM2's PWM, the piezo on TIM16's two outputs -------------------------- */

#define LIGHT_ARR (HCLK_HZ / 1000u - 1u)  /* 1 kHz */
#define PIEZO_ARR (HCLK_HZ / 4250u - 1u)  /* 4.25 kHz, the piezo's own (PARTS.md) */
static bool lit, ringing;

void port_light(uint8_t percent)
{
    lit = percent > 0;
    if (!lit) {
        output(LIGHT, false);
        LL_TIM_DisableCounter(TIM2);
        LL_APB1_GRP1_DisableClock(LL_APB1_GRP1_PERIPH_TIM2);
        return;
    }
    LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_TIM2);
    LL_TIM_SetAutoReload(TIM2, LIGHT_ARR);
    LL_TIM_OC_SetMode(TIM2, LL_TIM_CHANNEL_CH1, LL_TIM_OCMODE_PWM1);
    LL_TIM_OC_SetCompareCH1(TIM2, (LIGHT_ARR + 1u) * (percent > 100 ? 100u : percent) / 100u);
    LL_TIM_CC_EnableChannel(TIM2, LL_TIM_CHANNEL_CH1);
    alternate(LIGHT, LL_GPIO_AF_1, false);
    LL_TIM_EnableCounter(TIM2);
}

/* The four sounds: on and off in ms from the first on, 0 the end, then again; the volume by the
 * duty, the piezo between CH1 and CH1N: 5, 10, 20 and 50 %. */
static const uint16_t sounds[4][8] = {
    {100, 900, 0}, {100, 100, 100, 700, 0}, {80, 80, 80, 80, 80, 600, 0}, {500, 500, 0}};
static const uint8_t duties[5] = {0, 5, 10, 20, 50};
static uint8_t sound, step, volume;
static uint32_t step_at;

static void tone(bool on)  /* between the beeps both ends low */
{
    if (on) {
        LL_TIM_OC_SetCompareCH1(TIM16, (PIEZO_ARR + 1u) * duties[volume] / 100u);
        alternate(PIEZO, LL_GPIO_AF_14, false);
        alternate(PIEZO_N, LL_GPIO_AF_14, false);
    } else {
        output(PIEZO, false);
        output(PIEZO_N, false);
    }
}

void port_piezo(uint8_t which, uint8_t vol)
{
    ringing = vol > 0;
    if (!ringing) {
        output(PIEZO, false);
        output(PIEZO_N, false);
        LL_TIM_DisableCounter(TIM16);
        LL_APB2_GRP1_DisableClock(LL_APB2_GRP1_PERIPH_TIM16);
        return;
    }
    sound = which & 3u;
    volume = vol > 4 ? 4 : vol;
    step = 0;
    step_at = port_ms() + sounds[sound][0];
    LL_APB2_GRP1_EnableClock(LL_APB2_GRP1_PERIPH_TIM16);
    LL_TIM_SetAutoReload(TIM16, PIEZO_ARR);
    LL_TIM_OC_SetMode(TIM16, LL_TIM_CHANNEL_CH1, LL_TIM_OCMODE_PWM1);
    LL_TIM_CC_EnableChannel(TIM16, LL_TIM_CHANNEL_CH1 | LL_TIM_CHANNEL_CH1N);
    LL_TIM_EnableAllOutputs(TIM16);
    LL_TIM_EnableCounter(TIM16);
    tone(true);
}

static void piezo_step(uint32_t ms)
{
    if (!ringing || (int32_t)(ms - step_at) < 0)
        return;
    step++;
    if (!sounds[sound][step])
        step = 0;
    tone(step % 2u == 0);
    step_at = ms + sounds[sound][step];
}

/* --- the flash -------------------------------------------------------------------------------- */

/* The chip's pages are of 8 kB, the core's of 4 kB: each of the core's pages is the first half of
 * a page of its own (FLASH_PAGE_SIZE, stm32wbaxx_hal_flash.h), at the flash's end; ST's stacks keep
 * nothing of their own there, Zigbee's data going to REGION_NETWORK (radio.c). Written by
 * quad-words, 16 B, the least it writes (FLASH_DOUBLEWORD_SUPPORT not defined for the WBA5, the
 * same header). Each erase and each millisecond of writing in a time clear of the radio, as ST's
 * Flash Manager asks for them (flash_manager.h, TIME_WINDOW_ERASE_DURATION and
 * TIME_WINDOW_WRITE_DURATION). */
#define CORE_PAGE 4096u
#define CHIP_PAGE 8192u
#define ERASE_US 4000u
#define WRITE_US 1000u

static const struct { uint32_t at, size; } regions[] = {  /* size: the core's bytes */
    [REGION_NETWORK] = {0x080E6000u, 8192u},
    [REGION_GATEWAY] = {0x080EA000u, 4096u},
    [REGION_SETTINGS] = {0x080EC000u, 8192u},
    [REGION_EVENTS] = {0x080F0000u, 16384u},
    [REGION_BOOTLOG] = {0x080F8000u, 16384u},
};

static bool within(port_region_t r, uint32_t at, uint32_t len)
{
    return (unsigned)r < sizeof regions / sizeof regions[0] && at <= regions[r].size
        && len <= regions[r].size - at;
}

static uint32_t chip(port_region_t r, uint32_t at)  /* the address of the core's byte at */
{
    return regions[r].at + at / CORE_PAGE * CHIP_PAGE + at % CORE_PAGE;
}

bool port_flash_read(port_region_t r, uint32_t at, void *buf, uint32_t len)
{
    if (!within(r, at, len))
        return false;
    uint8_t *to = buf;
    while (len) {
        uint32_t n = CORE_PAGE - at % CORE_PAGE;
        n = n < len ? n : len;
        __builtin_memcpy(to, (const void *)chip(r, at), n);
        to += n;
        at += n;
        len -= n;
    }
    return true;
}

#define FLASH_ERRORS (FLASH_NSSR_OPERR | FLASH_NSSR_PROGERR | FLASH_NSSR_WRPERR \
                      | FLASH_NSSR_PGAERR | FLASH_NSSR_SIZERR | FLASH_NSSR_PGSERR)

static void flash_wait(void)  /* BSY and WDW both down, as ST's FLASH_WaitForLastOperation */
{
    while (FLASH->NSSR & (FLASH_NSSR_BSY | FLASH_NSSR_WDW)) {
    }
}

static void flash(bool open)
{
    if (open) {
        if (READ_BIT(FLASH->NSCR1, FLASH_NSCR1_LOCK)) {
            FLASH->NSKEYR = 0x45670123u;  /* stm32wbaxx_hal_flash.h */
            FLASH->NSKEYR = 0xCDEF89ABu;
        }
    } else
        SET_BIT(FLASH->NSCR1, FLASH_NSCR1_LOCK);
}

/* One operation: an erase of a page, or a quad-word written with the interrupts off, as ST's
 * FLASH_Program_QuadWord does it. */
static bool flash_one(uint32_t page_or_at, const uint8_t *qw)
{
    flash_wait();
    FLASH->NSSR = FLASH_ERRORS | FLASH_NSSR_EOP;
    if (!qw) {
        MODIFY_REG(FLASH->NSCR1, FLASH_NSCR1_PNB, page_or_at << FLASH_NSCR1_PNB_Pos);
        SET_BIT(FLASH->NSCR1, FLASH_NSCR1_PER);
        SET_BIT(FLASH->NSCR1, FLASH_NSCR1_STRT);
    } else {
        uint32_t w[4];
        __builtin_memcpy(w, qw, 16);
        SET_BIT(FLASH->NSCR1, FLASH_NSCR1_PG);
        __disable_irq();
        for (unsigned k = 0; k < 4u; k++)
            ((volatile uint32_t *)page_or_at)[k] = w[k];
        __enable_irq();
    }
    flash_wait();
    const bool ok = (FLASH->NSSR & FLASH_ERRORS) == 0;
    FLASH->NSSR = FLASH_ERRORS | FLASH_NSSR_EOP;
    CLEAR_BIT(FLASH->NSCR1, FLASH_NSCR1_PG | FLASH_NSCR1_PER | FLASH_NSCR1_PNB);
    return ok;
}

bool port_flash_write(port_region_t r, uint32_t at, const void *buf, uint32_t len)
{
    if (!within(r, at, len) || at % 16u || len % 16u)
        return false;
    bool ok = true;
    flash(true);
    for (uint32_t k = 0; k < len && ok;) {
        radio_window(WRITE_US);
        do {
            const uint32_t to = chip(r, at + k);
            ok = flash_one(to, (const uint8_t *)buf + k)
              && __builtin_memcmp((const void *)to, (const uint8_t *)buf + k, 16) == 0;
            k += 16u;
        } while (k < len && ok && radio_window_open());
        radio_window_end();
    }
    flash(false);
    return ok;
}

bool port_flash_erase(port_region_t r, uint32_t page)
{
    if (!within(r, page * CORE_PAGE, CORE_PAGE))
        return false;
    flash(true);
    radio_window(ERASE_US);
    const bool ok = flash_one((chip(r, page * CORE_PAGE) - FLASH_BASE) / CHIP_PAGE,
                              (const uint8_t *)0);
    radio_window_end();
    flash(false);
    return ok;
}

/* The watchdog frozen in Standby, so that it wakes no unit asleep for the lid: the option's bit
 * cleared once, at the first start, then the options loaded by a reset, as ST's
 * HAL_FLASHEx_OBProgram and HAL_FLASH_OB_Launch do it (stm32wbaxx_hal_flash.h, the keys). */
static void watchdog_frozen(void)
{
    if (!(FLASH->OPTR & FLASH_OPTR_IWDG_STDBY))
        return;
    flash(true);
    if (READ_BIT(FLASH->NSCR1, FLASH_NSCR1_OPTLOCK)) {
        FLASH->OPTKEYR = 0x08192A3Bu;
        FLASH->OPTKEYR = 0x4C5D6E7Fu;
    }
    flash_wait();
    CLEAR_BIT(FLASH->OPTR, FLASH_OPTR_IWDG_STDBY);
    SET_BIT(FLASH->NSCR1, FLASH_NSCR1_OPTSTRT);
    flash_wait();
    SET_BIT(FLASH->NSCR1, FLASH_NSCR1_OBL_LAUNCH);  /* a reset: the start again */
    for (;;) {
    }
}

/* --- ST's loader (random bytes come from the radio's generator, radio.c) ---------------------- */

/* ST's loader for the WBA comes with the radio; until then the asking is a start again. */
void port_loader(void) { NVIC_SystemReset(); }

/* --- the start, the main loop, the sleep ----------------------------------------------------- */

#define TICK_MS (AGNI_TICK_S * 1000u)
#define SETTLE_MS 10u   /* a button's bounce: tried on the unit */
#define HSE_TRIM ((const uint8_t *)0x0BF9000Eu)  /* the module's own (DS14801 Rev 4, 3.2) */

static uint32_t next_tick, ui_at;

void port_wake_in(uint32_t ms) { ui_at = ms ? (port_ms() + ms) | 1u : 0u; }

/* Before main, from ST's startup: the FPU on and the vectors where the program begins, as ST's
 * system_stm32wbaxx.c sets both. The instruction cache stays off: after Stop it may fail
 * (ES0592 Rev 7, 2.2.15, 2.2.27). */
void SystemInit(void)
{
    extern const uint32_t g_pfnVectors[];
    SCB->CPACR |= (3uL << 20) | (3uL << 22);
    SCB->VTOR = (uint32_t)g_pfnVectors;
}

/* The step-down converter first, as ST's HAL wants it out of Standby before any change of range;
 * the crystal trimmed, then ST's clock manager (radio.c); Stop 1 and Standby with ULPMEN at 1
 * (WBA5MMG.md, The sleep); no RAM kept in Standby, whose wake is a start. */
static void clocks(void)
{
    LL_PWR_SetRegulatorSupply(LL_PWR_SMPS_SUPPLY);
    if (*HSE_TRIM <= 63u)
        LL_RCC_HSE_SetClockTrimming(*HSE_TRIM);
    radio_clocks();
    LL_PWR_EnableUltraLowPowerMode();
    LL_PWR_SetSRAM1SBRetention(LL_PWR_SRAM1_SB_NO_RETENTION);
    LL_PWR_SetSRAM2SBRetention(LL_PWR_SRAM2_SB_NO_RETENTION);
    LL_PWR_SetRadioSBRetention(LL_PWR_RADIO_SB_NO_RETENTION);
    LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOA | LL_AHB2_GRP1_PERIPH_GPIOB
                             | LL_AHB2_GRP1_PERIPH_GPIOC);
}

static void watchdog(void)  /* LSI / 256, 4095: some 32 s; frozen in Standby (watchdog_frozen) */
{
    LL_IWDG_Enable(IWDG);
    LL_IWDG_EnableWriteAccess(IWDG);
    LL_IWDG_SetPrescaler(IWDG, LL_IWDG_PRESCALER_256);
    LL_IWDG_SetReloadCounter(IWDG, 4095);
    until(&IWDG->SR, IWDG_SR_PVU | IWDG_SR_RVU, 0);
    LL_IWDG_ReloadCounter(IWDG);
}

/* The pins as they are asleep, then the hold of Standby let go, the same levels set below it. */
static void pins(void)
{
    output(RELAY_IN1, false);
    output(RELAY_IN2, false);
    output(DIVIDER, false);
    output(SENSORS, false);
    output(SCL, false);
    output(SDA, false);
    output(DCF_PON, true);
    LL_GPIO_SetPinMode(DCF_T, LL_GPIO_MODE_ANALOG);
    output(PIEZO, false);
    output(PIEZO_N, false);
    output(VCOM, false);
    output(LIGHT, false);
    output(LCD_SI, false);
    output(LCD_SCS, false);
    output(LCD_SCLK, false);
    output(LCD_RST, false);
    output(LCD_POWER, true);  /* the display off until its first writing */
    input(LID, LL_GPIO_PULL_NO);  /* a changeover through 330 Ohm, held by its 10 nF */
    LL_PWR_ClearGPIOStandbyRetentionStatus(LL_PWR_GPIO_STATE_RETENTION_STATUS_PORTA, 0xFFFFu);
    LL_PWR_ClearGPIOStandbyRetentionStatus(LL_PWR_GPIO_STATE_RETENTION_STATUS_PORTB, 0xFFFFu);
    LL_PWR_ClearFlag_SB();
    LL_PWR_ClearFlag_WU();
    for (unsigned k = 0; k < BUTTONS; k++) {
        input(buttons[k].port, buttons[k].pin, LL_GPIO_PULL_UP);
        LL_EXTI_SetEXTISource(buttons[k].source_port, buttons[k].source_line);
        line_on(buttons[k].line, true);
    }
    LL_EXTI_SetEXTISource(LL_EXTI_CONFIG_PORTB, LL_EXTI_CONFIG_LINE7);
    line_on(LL_EXTI_LINE_7, true);
    LL_EXTI_SetEXTISource(LL_EXTI_CONFIG_PORTB, LL_EXTI_CONFIG_LINE14);
    static const IRQn_Type irqs[] = {RTC_IRQn, EXTI1_IRQn, EXTI2_IRQn, EXTI5_IRQn, EXTI6_IRQn,
                                     EXTI7_IRQn, EXTI8_IRQn, EXTI9_IRQn, EXTI13_IRQn,
                                     EXTI14_IRQn};
    NVIC_SetPriority(SysTick_IRQn, PORT_IRQ_PRIO);
    for (unsigned k = 0; k < sizeof irqs / sizeof irqs[0]; k++) {
        NVIC_SetPriority(irqs[k], PORT_IRQ_PRIO);
        NVIC_EnableIRQ(irqs[k]);
    }
}

/* Standby, the clock alone running, until the lid switch changes: WKUP5 on PB7, its second
 * source (stm32wbaxx_hal_pwr.h, PWR_WAKEUP_PIN5_HIGH_2), looking for the level the pin has not;
 * the outputs held. With the front off the reset button wakes it too, which lies behind the
 * cells' cover: WKUP3 on PA1, its first source, low (PWR_WAKEUP_PIN3_LOW_1; DS14127 Rev 10,
 * table 24), the pin held with the outputs for its pull-up, as a pin's state in Standby can be
 * kept with its pull-up (DS14127 Rev 10, 3.12, Low-power modes). The retention keeps a pull, not
 * a driven level: an output high becomes a pull-up, an output low a pull-down, an input keeps its
 * own pull (RM0493 Rev 7, 11.7.8, table 93). The wake is a start. The watchdog was refreshed just
 * before and is frozen there, so that no reset falls at the entry (ES0592 Rev 7, 2.2.22). Back
 * only where the lid moved meanwhile, or an interrupt kept it out. */
#define RESET_HELD LL_GPIO_PIN_1

static void standby(void)
{
    lcd_power(false);
    wake_after(0);
    port_alarm(0);
    const bool off = port_lid();
    LL_PWR_DisableWakeUpPin(LL_PWR_WAKEUP_PIN5 | LL_PWR_WAKEUP_PIN3);
    LL_PWR_SetWakeUpPinSignal2Selection(LL_PWR_WAKEUP_PIN5);
    LL_PWR_SetWakeUpPinSignal1Selection(LL_PWR_WAKEUP_PIN3);
    LL_PWR_SetWakeUpPinPolarityLow(LL_PWR_WAKEUP_PIN3);
    if (off)
        LL_PWR_SetWakeUpPinPolarityHigh(LL_PWR_WAKEUP_PIN5);
    else
        LL_PWR_SetWakeUpPinPolarityLow(LL_PWR_WAKEUP_PIN5);
    LL_PWR_EnableWakeUpPin(off ? LL_PWR_WAKEUP_PIN5 | LL_PWR_WAKEUP_PIN3 : LL_PWR_WAKEUP_PIN5);
    LL_PWR_ClearFlag_WU();
    LL_PWR_EnableGPIOStandbyRetention(LL_PWR_GPIO_STATE_RETENTION_ENABLE_PORTA,
                                      HELD_A | RESET_HELD);
    LL_PWR_EnableGPIOStandbyRetention(LL_PWR_GPIO_STATE_RETENTION_ENABLE_PORTB, HELD_B);
    LL_PWR_SetPowerMode(LL_PWR_MODE_STANDBY);
    LL_LPM_EnableDeepSleep();
    __disable_irq();
    LL_IWDG_ReloadCounter(IWDG);
    if (!woke_lid && port_lid() == off && !LL_PWR_IsActiveFlag_WU5()
        && !(off && (LL_PWR_IsActiveFlag_WU3() || (port_buttons() & BUTTON_RESET))))
        __WFI();
    LL_LPM_EnableSleep();
    LL_PWR_DisableWakeUpPin(LL_PWR_WAKEUP_PIN5 | LL_PWR_WAKEUP_PIN3);
    __enable_irq();
}

/* The front off at a start, the core not started: the reset button held for 5 s makes a factory
 * reset (agni_reset_asleep()), the radio not started and so the network not told; then, or where
 * the button is let go before, back once it is free. The time by the processor's own loop. */
#define RESET_HOLD_MS 5000u

static void reset_asleep(void)
{
    uint32_t held_ms = 0;
    bool done = false;
    while (port_lid() && (port_buttons() & BUTTON_RESET)) {
        LL_IWDG_ReloadCounter(IWDG);
        spin_us(1000);
        if (!done && ++held_ms >= RESET_HOLD_MS) {
            agni_reset_asleep();
            done = true;
        }
    }
}

/* Stop 1 unless a timer runs that stops in it, the light's or the piezo's, or the radio's link
 * layer asks for less: then Sleep. Out of Stop the processor runs on the HSI16 until the clock
 * manager's interrupts bring the crystal back, which the port waits for (radio.c). */
static void nap(uint32_t ms)
{
    wake_after(ms);
    __disable_irq();
    bool stop = false;
    if (!woke_alarm && !woke_button && !woke_lid && edges_in == edges_out && !radio_busy()) {
        stop = !lit && !ringing && radio_may_stop();
        radio_sleep(stop);
        if (stop) {
            LL_PWR_SetPowerMode(LL_PWR_MODE_STOP1);
            LL_LPM_EnableDeepSleep();
        } else
            LL_LPM_EnableSleep();
        __WFI();
        LL_LPM_EnableSleep();
        radio_wake(stop);
    }
    __enable_irq();
    if (stop)
        radio_clock_back();
}

static bool take(volatile bool *flag)
{
    __disable_irq();
    const bool was = *flag;
    *flag = false;
    __enable_irq();
    return was;
}

int main(void)
{
    clocks();
    rtc_start();
    pins();
    while (port_lid()) {  /* the front off at the start: asleep until it is on, no core woken */
        take(&woke_lid);
        reset_asleep();
        standby();
    }
    watchdog_frozen();
    watchdog();
    find_fitted();
    radio_start();
    agni_wake(AGNI_START);
    take_found();
    next_tick = port_ms() + TICK_MS;

    for (;;) {
        LL_IWDG_ReloadCounter(IWDG);
        if (take(&woke_lid)) {
            lid_sleep = false;  /* the core asks for it again where the cells are still spent */
            for (unsigned k = 0; k < BUTTONS; k++)
                line_on(buttons[k].line, true);
            agni_wake(AGNI_LID);
        }
        if (lid_sleep) {  /* asleep, or back at once where the reset button is pressed */
            take(&woke_button);
            take(&woke_alarm);
            edges_out = edges_in;
            reset_asleep();
            standby();
            continue;
        }
        if (take(&woke_button)) {
            wait_ms(SETTLE_MS);
            take(&woke_button);
            agni_wake(AGNI_BUTTON);
        }
        if (take(&woke_alarm))
            agni_wake(AGNI_ALARM);
        while (edges_out != edges_in) {
            const uint8_t k = edges_out;
            if (probing)
                probe(edges[k % 8u].high, edges[k % 8u].ms);
            else if (fitted & FITTED_DCF77)
                dcf77_edge(edges[k % 8u].high == drop_high, edges[k % 8u].ms);
            edges_out = (uint8_t)(k + 1u);
        }
        keep_found();
        radio_poll();

        const uint32_t now = port_ms();
        if (probing && (int32_t)(now - probe_until) >= 0) {
            probing = false;  /* none found at this start */
            dcf_power();
        }
        if ((int32_t)(now - next_tick) >= 0) {
            next_tick += TICK_MS;
            if ((int32_t)(now - next_tick) >= 0)
                next_tick = now + TICK_MS;  /* a long stop, by the debugger or a write */
            agni_wake(AGNI_TICK);
        }
        if (ui_at && (int32_t)(now - ui_at) >= 0) {
            ui_at = 0;
            agni_wake(AGNI_BUTTON);
        }
        piezo_step(now);

        uint32_t next = next_tick - now;
        if (ui_at && ui_at - now < next)
            next = ui_at - now;
        if (ringing && step_at - now < next)
            next = step_at - now;
        if (radio_due(now) < next)
            next = radio_due(now);
        if ((int32_t)next > 0)
            nap(next);
    }
}
