/* The port for ST STM32WB5MMG on STM32CubeWB: the processor's side, its main loop and its sleep
 * (PRINCIPLE.md, The processor's day, The pins, The flash). The radio is in radio.c.
 *
 * Written against ST's LL drivers, stm32wbxx-hal-driver v1.14.8, and CMSIS: their headers alone,
 * no maker's SDK; `make wb5mmg ST=<folder>` holds it to them, tools/st_headers.sh fetches them.
 * The build with ST's start-up file and linker script comes with the radio. Each figure that is
 * not a sheet's is marked: the unit tries it. */

#include "stm32wbxx.h"
#include "stm32wbxx_ll_adc.h"
#include "stm32wbxx_ll_bus.h"
#include "stm32wbxx_ll_cortex.h"
#include "stm32wbxx_ll_exti.h"
#include "stm32wbxx_ll_gpio.h"
#include "stm32wbxx_ll_hsem.h"
#include "stm32wbxx_ll_i2c.h"
#include "stm32wbxx_ll_iwdg.h"
#include "stm32wbxx_ll_lptim.h"
#include "stm32wbxx_ll_pwr.h"
#include "stm32wbxx_ll_rcc.h"
#include "stm32wbxx_ll_rng.h"
#include "stm32wbxx_ll_rtc.h"
#include "stm32wbxx_ll_spi.h"
#include "stm32wbxx_ll_system.h"
#include "stm32wbxx_ll_tim.h"

#include "../port.h"
#include "../../core/agni.h"
#include "../../core/clock.h"
#include "../../core/dcf77.h"
#include "radio.h"

/* HSE at 32 MHz in range 1: the radio's core wants 32 MHz and switches to the HSE by itself as it
 * wakes, and range 2 allows 16 MHz at most (RM0434 Rev 16, 5.1.8, table 34); so ST's
 * BLE_Zigbee_Dyn_SED runs. */
#define HCLK_HZ 32000000u

/* --- the pins (PRINCIPLE.md, The pins) ------------------------------------------------------- */

#define RELAY_IN1 GPIOA, LL_GPIO_PIN_0
#define RELAY_IN2 GPIOA, LL_GPIO_PIN_1
#define DIVIDER GPIOC, LL_GPIO_PIN_3
#define SENSORS GPIOC, LL_GPIO_PIN_6
#define SCL GPIOB, LL_GPIO_PIN_13
#define SDA GPIOB, LL_GPIO_PIN_14
#define DCF_PON GPIOB, LL_GPIO_PIN_15
#define DCF_T GPIOD, LL_GPIO_PIN_1
#define PIEZO GPIOB, LL_GPIO_PIN_8
#define PIEZO_N GPIOB, LL_GPIO_PIN_6
#define VCOM GPIOB, LL_GPIO_PIN_2
#define LIGHT GPIOA, LL_GPIO_PIN_8
#define LIGHT_FOUND GPIOA, LL_GPIO_PIN_9
#define LCD_SI GPIOA, LL_GPIO_PIN_7
#define LCD_SCS GPIOA, LL_GPIO_PIN_6
#define LCD_SCLK GPIOA, LL_GPIO_PIN_5
#define LCD_RST GPIOA, LL_GPIO_PIN_4
#define LCD_POWER GPIOA, LL_GPIO_PIN_3  /* the display's P-MOSFET, on when low */
#define LID GPIOA, LL_GPIO_PIN_15

/* The buttons to ground, on the processor's pull-ups; which pad is which is the board's. */
static const struct {
    GPIO_TypeDef *port;
    uint32_t pin, line, source_port, source_line;
    uint8_t bit;
} buttons[] = {
    {GPIOB, LL_GPIO_PIN_7, LL_EXTI_LINE_7, LL_SYSCFG_EXTI_PORTB, LL_SYSCFG_EXTI_LINE7, BUTTON_UP},
    {GPIOB, LL_GPIO_PIN_5, LL_EXTI_LINE_5, LL_SYSCFG_EXTI_PORTB, LL_SYSCFG_EXTI_LINE5, BUTTON_DOWN},
    {GPIOB, LL_GPIO_PIN_4, LL_EXTI_LINE_4, LL_SYSCFG_EXTI_PORTB, LL_SYSCFG_EXTI_LINE4, BUTTON_OK},
    {GPIOC, LL_GPIO_PIN_10, LL_EXTI_LINE_10, LL_SYSCFG_EXTI_PORTC, LL_SYSCFG_EXTI_LINE10,
     BUTTON_ESC},
    {GPIOC, LL_GPIO_PIN_11, LL_EXTI_LINE_11, LL_SYSCFG_EXTI_PORTC, LL_SYSCFG_EXTI_LINE11,
     BUTTON_MENU},
    {GPIOC, LL_GPIO_PIN_12, LL_EXTI_LINE_12, LL_SYSCFG_EXTI_PORTC, LL_SYSCFG_EXTI_LINE12,
     BUTTON_FUNCTION},
    {GPIOC, LL_GPIO_PIN_0, LL_EXTI_LINE_0, LL_SYSCFG_EXTI_PORTC, LL_SYSCFG_EXTI_LINE0,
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

/* --- the clock: the RTC on the 32 kHz crystal, kept by VBAT --------------------------------- */

/* In backup register 0 once the clock was set: 16 bits set and 16 clear, as ST's errata want
 * the mark that tells a kept backup domain from a broken one (ES0394 Rev 18, 2.2.26). */
#define KEPT_MARK 0x5A3CA5C3u
/* The crystal runs at 32.774 kHz, 183 ppm fast (DS13252 3.3): 192 pulses taken out every 32 s,
 * steps of 0.954 ppm (DS11929 3.21), of at most 511 (stm32wbxx_ll_rtc.h, LL_RTC_CAL_SetMinus). */
#define CAL_MINUS 192u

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
    until(&RTC->ISR, RTC_ISR_INITF, RTC_ISR_INITF);
    LL_RTC_SetAsynchPrescaler(RTC, 127);  /* 32 768 / 128 / 256: 1 Hz */
    LL_RTC_SetSynchPrescaler(RTC, 255);
    LL_RTC_SetHourFormat(RTC, LL_RTC_HOURFORMAT_24HOUR);
    RTC->TR = tr;
    RTC->DR = dr;
    LL_RTC_DisableInitMode(RTC);
    LL_RTC_EnableWriteProtection(RTC);
}

/* A power-on may miss the backup domain's reset where its supply fell to between 100 and
 * 700 mV, as the clock's capacitors do when the cells stay out, and leave its registers at any
 * value (ES0394 Rev 18, 2.2.26); so after a power-on a backup domain without the mark is reset
 * here, ST's workaround, and the clock starts as lost. */
static void rtc_start(void)
{
    LL_PWR_EnableBkUpAccess();
    LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_RTCAPB);
    if (LL_RCC_IsActiveFlag_BORRST() && LL_RTC_BAK_GetRegister(RTC, LL_RTC_BKP_DR0) != KEPT_MARK) {
        LL_RCC_ForceBackupDomainReset();
        LL_RCC_ReleaseBackupDomainReset();
    }
    LL_RCC_ClearResetFlags();
    if (!LL_RCC_LSE_IsReady()) {
        LL_RCC_LSE_SetDriveCapability(LL_RCC_LSEDRIVE_MEDIUMHIGH);  /* DS13252 3.3 */
        LL_RCC_LSE_Enable();
        while (!LL_RCC_LSE_IsReady()) {
        }
    }
    if (LL_RCC_GetRTCClockSource() != LL_RCC_RTC_CLKSOURCE_LSE)
        LL_RCC_SetRTCClockSource(LL_RCC_RTC_CLKSOURCE_LSE);
    LL_RCC_EnableRTC();
    if (!LL_RTC_IsActiveFlag_INITS(RTC)) {  /* the backup domain new: the clock from 2000 */
        LL_RTC_BAK_SetRegister(RTC, LL_RTC_BKP_DR0, 0);
        rtc_write(0);
    }
    LL_RTC_DisableWriteProtection(RTC);
    LL_RTC_EnableShadowRegBypass(RTC);
    if (!LL_RTC_IsActiveFlag_RECALP(RTC))
        LL_RTC_CAL_SetMinus(RTC, CAL_MINUS);
    LL_RTC_EnableWriteProtection(RTC);
    ms_base = rtc_ms();
}

uint32_t port_clock(void)
{
    uint32_t sub;
    return rtc_read(&sub);
}

bool port_clock_kept(void) { return LL_RTC_BAK_GetRegister(RTC, LL_RTC_BKP_DR0) == KEPT_MARK; }

void port_clock_set(uint32_t utc)
{
    const uint32_t before = rtc_ms();
    rtc_write(utc);
    ms_base += rtc_ms() - before;  /* port_ms() runs on through the change */
    LL_RTC_BAK_SetRegister(RTC, LL_RTC_BKP_DR0, KEPT_MARK);
}

uint32_t port_ms(void) { return rtc_ms() - ms_base; }

/* Alarm A at an alarm's second: its date, hours, minutes and seconds all compared. */
void port_alarm(uint32_t utc)
{
    LL_RTC_DisableWriteProtection(RTC);
    LL_RTC_ALMA_Disable(RTC);
    until(&RTC->ISR, RTC_ISR_ALRAWF, RTC_ISR_ALRAWF);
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
 * piezo's steps, at most 32 s on. */
static void wake_after(uint32_t ms)
{
    uint32_t n = ms * 2048u / 1000u;
    n = n < 1u ? 1u : n > 0xFFFFu ? 0xFFFFu : n;
    LL_RTC_DisableWriteProtection(RTC);
    LL_RTC_WAKEUP_Disable(RTC);
    until(&RTC->ISR, RTC_ISR_WUTWF, RTC_ISR_WUTWF);
    LL_RTC_WAKEUP_SetClock(RTC, LL_RTC_WAKEUPCLOCK_DIV_16);
    LL_RTC_WAKEUP_SetAutoReload(RTC, n - 1u);
    LL_RTC_ClearFlag_WUT(RTC);
    LL_RTC_EnableIT_WUT(RTC);
    LL_RTC_WAKEUP_Enable(RTC);
    LL_RTC_EnableWriteProtection(RTC);
}

/* --- the events the interrupts leave for the main loop ---------------------------------------- */

static volatile bool woke_alarm, woke_button, woke_lid;
static volatile struct { bool high; uint32_t ms; } edges[8];  /* T's level after each edge */
static volatile uint8_t edges_in, edges_out;

/* A double word the flash cannot read back, as a write cut by a power loss may leave it, raises
 * the NMI (RM0434 Rev 16, the flash's ECC); the flag is cleared and the read goes on, the record
 * then failing its check, and its page is erased as its ring comes round (ES0394 Rev 18,
 * 2.2.13). Nothing else raises the NMI here: the clock security is not used. */
void NMI_Handler(void)
{
    if (FLASH->ECCR & FLASH_ECCR_ECCD)
        FLASH->ECCR |= FLASH_ECCR_ECCD;
}

void RTC_WKUP_IRQHandler(void)
{
    LL_RTC_ClearFlag_WUT(RTC);
    LL_EXTI_ClearFlag_0_31(LL_EXTI_LINE_19);
}

void RTC_Alarm_IRQHandler(void)
{
    if (LL_RTC_IsActiveFlag_ALRA(RTC)) {
        LL_RTC_ClearFlag_ALRA(RTC);
        woke_alarm = true;
    }
    LL_EXTI_ClearFlag_0_31(LL_EXTI_LINE_17);
}

static void lines(void)  /* the pins' lines: the buttons, the lid, DCF77's T */
{
    const uint32_t pending = EXTI->PR1 & 0xFFFFu;
    LL_EXTI_ClearFlag_0_31(pending);
    if (pending & LL_EXTI_LINE_15)
        woke_lid = true;
    if (pending & LL_EXTI_LINE_1) {
        const uint8_t k = edges_in;
        edges[k % 8u].high = high(DCF_T);
        edges[k % 8u].ms = port_ms();
        edges_in = (uint8_t)(k + 1u);
    }
    if (pending & ~(LL_EXTI_LINE_15 | LL_EXTI_LINE_1))
        woke_button = true;
}

void EXTI0_IRQHandler(void) { lines(); }
void EXTI1_IRQHandler(void) { lines(); }
void EXTI4_IRQHandler(void) { lines(); }
void EXTI9_5_IRQHandler(void) { lines(); }
void EXTI15_10_IRQHandler(void) { lines(); }

static void line_on(uint32_t line, bool on)
{
    if (on) {
        LL_EXTI_EnableRisingTrig_0_31(line);
        LL_EXTI_EnableFallingTrig_0_31(line);
        LL_EXTI_EnableIT_0_31(line);
    } else
        LL_EXTI_DisableIT_0_31(line);
}

/* --- the sensors on I2C3, powered from PC6 with their pull-ups ------------------------------- */

#define SHT45 0x44
#define OPT3001 0x45
/* 100 kHz: SCLDEL 4, SDADEL 2, SCLH 15, SCLL 19 as RM0434's table 209 gives them for 16 MHz with
 * PRESC 3; PRESC 7 keeps its steps of 250 ns from PCLK1 at 32 MHz. */
#define I2C_TIMING 0x70420F13u

static void sensors(bool on)
{
    if (on) {
        output(SENSORS, true);
        LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_I2C3);
        LL_RCC_SetI2CClockSource(LL_RCC_I2C3_CLKSOURCE_PCLK1);
        alternate(SCL, LL_GPIO_AF_4, true);
        alternate(SDA, LL_GPIO_AF_4, true);
        LL_I2C_Disable(I2C3);
        LL_I2C_SetTiming(I2C3, I2C_TIMING);
        LL_I2C_Enable(I2C3);
        wait_ms(1);  /* the SHT45 up within 1 ms (SHT4x V7.3, table 5) */
    } else {
        LL_I2C_Disable(I2C3);
        LL_APB1_GRP1_DisableClock(LL_APB1_GRP1_PERIPH_I2C3);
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

/* --- the cells through their divider, on ADC1_IN3 --------------------------------------------- */

static uint32_t vdda_mv = 3300;  /* VREF+, measured at each reading */
static uint16_t rest_mv, dip_mv;

static void adc(bool on)
{
    ADC_Common_TypeDef *common = __LL_ADC_COMMON_INSTANCE(ADC1);
    if (on) {
        LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_ADC);
        LL_ADC_SetCommonClock(common, LL_ADC_CLOCK_SYNC_PCLK_DIV1);
        LL_ADC_SetCommonPathInternalCh(common, LL_ADC_PATH_INTERNAL_VREFINT);
        LL_ADC_DisableDeepPowerDown(ADC1);
        LL_ADC_EnableInternalRegulator(ADC1);
        spin_us(20);  /* the regulator's start, tADCVREG_STUP (DS11929, to read) */
        LL_ADC_StartCalibration(ADC1, LL_ADC_SINGLE_ENDED);
        until(&ADC1->CR, ADC_CR_ADCAL, 0);
        spin_us(1);
        LL_ADC_REG_SetOverrun(ADC1, LL_ADC_REG_OVR_DATA_OVERWRITTEN);
        LL_ADC_ClearFlag_ADRDY(ADC1);
        LL_ADC_Enable(ADC1);
        until(&ADC1->ISR, ADC_ISR_ADRDY, ADC_ISR_ADRDY);
    } else {
        if (LL_ADC_REG_IsConversionOngoing(ADC1)) {
            LL_ADC_REG_StopConversion(ADC1);
            until(&ADC1->CR, ADC_CR_ADSTP, 0);
        }
        LL_ADC_Disable(ADC1);
        until(&ADC1->CR, ADC_CR_ADEN, 0);
        LL_ADC_SetCommonPathInternalCh(common, LL_ADC_PATH_INTERNAL_NONE);
        LL_ADC_DisableInternalRegulator(ADC1);
        LL_ADC_EnableDeepPowerDown(ADC1);
        LL_AHB2_GRP1_DisableClock(LL_AHB2_GRP1_PERIPH_ADC);
    }
}

static void adc_channel(uint32_t channel, uint32_t sampling, bool sum, bool continuous)
{
    LL_ADC_REG_SetSequencerRanks(ADC1, LL_ADC_REG_RANK_1, channel);
    LL_ADC_SetChannelSamplingTime(ADC1, channel, sampling);
    LL_ADC_SetOverSamplingScope(ADC1, sum ? LL_ADC_OVS_GRP_REGULAR_CONTINUED : LL_ADC_OVS_DISABLE);
    LL_ADC_ConfigOverSamplingRatioShift(ADC1, LL_ADC_OVS_RATIO_256, LL_ADC_OVS_SHIFT_RIGHT_4);
    LL_ADC_REG_SetContinuousMode(ADC1, continuous ? LL_ADC_REG_CONV_CONTINUOUS
                                                  : LL_ADC_REG_CONV_SINGLE);
}

static uint32_t adc_sum(uint32_t channel, uint32_t sampling)  /* 256 samples to 16 bits */
{
    adc_channel(channel, sampling, true, false);
    LL_ADC_ClearFlag_EOC(ADC1);
    LL_ADC_REG_StartConversion(ADC1);
    until(&ADC1->ISR, ADC_ISR_EOC, ADC_ISR_EOC);
    return LL_ADC_REG_ReadConversionData32(ADC1);
}

/* VREF+ from VREFINT, ST's figure for each part taken at 3.6 V (stm32wbxx_ll_adc.h), its sampling
 * at least 4 us (DS11929 Rev 18, table 36), 247.5 cycles at 32 MHz; then the divider, half the
 * cells, whose two 10 kOhm give the input 5 kOhm: sampled 92.5 cycles, 2.9 us, 256 samples in
 * some 0.8 ms. A source of 5 kOhm wants 526 ns at 12 bits on a slow channel, 482 ns on a fast
 * one (DS11929 Rev 18, table 78), so 92.5 cycles are five times the need. */
#define DIVIDER_SAMPLING LL_ADC_SAMPLINGTIME_92CYCLES_5
uint16_t port_cells_mv(void)
{
    adc(true);
    const uint32_t ref = adc_sum(LL_ADC_CHANNEL_VREFINT, LL_ADC_SAMPLINGTIME_247CYCLES_5);
    LL_GPIO_SetOutputPin(DIVIDER);
    spin_us(20);
    const uint32_t raw = adc_sum(LL_ADC_CHANNEL_3, DIVIDER_SAMPLING);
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

/* --- the relay's bridge on TIM2's PWM, the cells watched through the pulse -------------------- */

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
    adc_channel(LL_ADC_CHANNEL_3, DIVIDER_SAMPLING, false, true);
    LL_ADC_SetAnalogWDMonitChannels(ADC1, LL_ADC_AWD1, LL_ADC_AWD_CHANNEL_3_REG);
    LL_ADC_ConfigAnalogWDThresholds(ADC1, LL_ADC_AWD1, 4095u, cut_raw);
    LL_ADC_ClearFlag_AWD1(ADC1);
    LL_ADC_REG_StartConversion(ADC1);

    /* which way sets the relay is the board's: here IN1 held high sets it */
    const uint32_t held = on ? LL_TIM_CHANNEL_CH1 : LL_TIM_CHANNEL_CH2;
    const uint32_t pwm = on ? LL_TIM_CHANNEL_CH2 : LL_TIM_CHANNEL_CH1;
    LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_TIM2);
    LL_TIM_SetPrescaler(TIM2, 0);
    LL_TIM_SetAutoReload(TIM2, BRIDGE_ARR);
    LL_TIM_OC_SetMode(TIM2, LL_TIM_CHANNEL_CH1, LL_TIM_OCMODE_PWM1);
    LL_TIM_OC_SetMode(TIM2, LL_TIM_CHANNEL_CH2, LL_TIM_OCMODE_PWM1);
    LL_TIM_OC_EnablePreload(TIM2, LL_TIM_CHANNEL_CH1);
    LL_TIM_OC_EnablePreload(TIM2, LL_TIM_CHANNEL_CH2);
    if (on) {
        LL_TIM_OC_SetCompareCH1(TIM2, BRIDGE_ARR + 1u);
        LL_TIM_OC_SetCompareCH2(TIM2, brake(cells));
    } else {
        LL_TIM_OC_SetCompareCH2(TIM2, BRIDGE_ARR + 1u);
        LL_TIM_OC_SetCompareCH1(TIM2, brake(cells));
    }
    LL_TIM_GenerateEvent_UPDATE(TIM2);
    LL_TIM_CC_EnableChannel(TIM2, held | pwm);
    alternate(RELAY_IN1, LL_GPIO_AF_1, false);
    alternate(RELAY_IN2, LL_GPIO_AF_1, false);
    LL_TIM_EnableCounter(TIM2);

    uint32_t least = 4095u;
    bool cut = false;
    ms_count(true);
    const uint32_t from = ticks;
    while (ticks - from < PULSE_MS) {
        if (LL_ADC_IsActiveFlag_EOC(ADC1)) {
            const uint32_t v = LL_ADC_REG_ReadConversionData12(ADC1);
            least = v < least ? v : least;
            const uint32_t b = brake(2u * vdda_mv * v / 4095u);
            if (on)
                LL_TIM_OC_SetCompareCH2(TIM2, b);
            else
                LL_TIM_OC_SetCompareCH1(TIM2, b);
        }
        if (LL_ADC_IsActiveFlag_AWD1(ADC1)) {
            cut = true;
            least = least < cut_raw ? least : cut_raw;
            break;
        }
    }
    ms_count(false);
    output(RELAY_IN1, false);  /* both low: coast, then the bridge sleeps */
    output(RELAY_IN2, false);
    LL_TIM_DisableCounter(TIM2);
    LL_TIM_CC_DisableChannel(TIM2, LL_TIM_CHANNEL_CH1 | LL_TIM_CHANNEL_CH2);
    LL_APB1_GRP1_DisableClock(LL_APB1_GRP1_PERIPH_TIM2);
    LL_ADC_SetAnalogWDMonitChannels(ADC1, LL_ADC_AWD1, LL_ADC_AWD_DISABLE);
    adc(false);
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

bool port_lid(void) { return !high(LID); }  /* closed to ground once the front is off */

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
    line_on(LL_EXTI_LINE_1, awake);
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

/* The front light by PA9 pulled down: high where its resistance is fitted; the light sensor by its
 * answer at 0x45. */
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

/* From the next sleep on: the lid's line and the reset button's, which lies behind the cells'
 * cover, alone; the readings stopped, the display off; the clock still wakes the processor every
 * 20 s, only to refresh the watchdog, which runs in Stop 2. */
void port_sleep_lid(void)
{
    radio_listen_end();
    lid_sleep = true;
    lcd_power(false);
    for (unsigned k = 0; k < BUTTONS; k++)
        line_on(buttons[k].line, buttons[k].bit == BUTTON_RESET);
    port_alarm(0);
    probing = false;
    port_dcf77(false);
}

/* --- the display: SPI1 at 1 MHz, SCS, RST, VCOM from LPTIM1 ----------------------------------- */

/* A line: its address AG0 first, its 300 dots, 36 dummy cycles; 344 clocks, 43 B; 0 black; SCS
 * high 4 ms before the first clock and 1 ms after the last; SCLK at most 1.5 MHz
 * (TQ3C-8EAF0-E1YCA08-00, 9-1, 9-2, its timing table). */
#define LCD_LINES 240u
static uint8_t lcd_done[LCD_LINES / 8u];  /* the lines written since the start */
static bool lcd_shown, lcd_off;

static void spi_send(uint8_t b)
{
    until(&SPI1->SR, SPI_SR_TXE, SPI_SR_TXE);
    LL_SPI_TransmitData8(SPI1, b);
}

static void vcom_start(void)  /* 1 Hz, 50 %, on the crystal, running in Stop 2 */
{
    LL_RCC_SetLPTIMClockSource(LL_RCC_LPTIM1_CLKSOURCE_LSE);
    LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_LPTIM1);
    LL_LPTIM_Enable(LPTIM1);
    LL_LPTIM_SetAutoReload(LPTIM1, 32767);
    until(&LPTIM1->ISR, LPTIM_ISR_ARROK, LPTIM_ISR_ARROK);
    LL_LPTIM_SetCompare(LPTIM1, 16384);
    until(&LPTIM1->ISR, LPTIM_ISR_CMPOK, LPTIM_ISR_CMPOK);
    alternate(VCOM, LL_GPIO_AF_1, false);
    LL_LPTIM_StartCounter(LPTIM1, LL_LPTIM_OPERATING_MODE_CONTINUOUS);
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
    LL_APB1_GRP1_ForceReset(LL_APB1_GRP1_PERIPH_LPTIM1);  /* VCOM's timer stopped whole */
    LL_APB1_GRP1_ReleaseReset(LL_APB1_GRP1_PERIPH_LPTIM1);
    LL_APB1_GRP1_DisableClock(LL_APB1_GRP1_PERIPH_LPTIM1);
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

void port_lcd(uint16_t first, uint16_t count, const uint8_t *lines)
{
    lcd_power(true);
    LL_APB2_GRP1_EnableClock(LL_APB2_GRP1_PERIPH_SPI1);
    LL_SPI_SetMode(SPI1, LL_SPI_MODE_MASTER);
    LL_SPI_SetClockPolarity(SPI1, LL_SPI_POLARITY_LOW);
    LL_SPI_SetClockPhase(SPI1, LL_SPI_PHASE_1EDGE);
    LL_SPI_SetBaudRatePrescaler(SPI1, LL_SPI_BAUDRATEPRESCALER_DIV32);
    LL_SPI_SetTransferBitOrder(SPI1, LL_SPI_MSB_FIRST);
    LL_SPI_SetTransferDirection(SPI1, LL_SPI_HALF_DUPLEX_TX);
    LL_SPI_SetNSSMode(SPI1, LL_SPI_NSS_SOFT);
    LL_SPI_SetDataWidth(SPI1, LL_SPI_DATAWIDTH_8BIT);
    LL_SPI_Enable(SPI1);
    alternate(LCD_SCLK, LL_GPIO_AF_5, false);
    alternate(LCD_SI, LL_GPIO_AF_5, false);

    LL_GPIO_SetOutputPin(LCD_SCS);
    wait_ms(4);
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
    until(&SPI1->SR, SPI_SR_TXE, SPI_SR_TXE);
    until(&SPI1->SR, SPI_SR_BSY, 0);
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

/* --- the front light on TIM1's PWM, the piezo on TIM16's two outputs -------------------------- */

#define LIGHT_ARR (HCLK_HZ / 1000u - 1u)  /* 1 kHz */
#define PIEZO_ARR (HCLK_HZ / 4250u - 1u)  /* 4.25 kHz, the piezo's own (PARTS.md) */
static bool lit, ringing;

void port_light(uint8_t percent)
{
    lit = percent > 0;
    if (!lit) {
        output(LIGHT, false);
        LL_TIM_DisableCounter(TIM1);
        LL_APB2_GRP1_DisableClock(LL_APB2_GRP1_PERIPH_TIM1);
        return;
    }
    LL_APB2_GRP1_EnableClock(LL_APB2_GRP1_PERIPH_TIM1);
    LL_TIM_SetAutoReload(TIM1, LIGHT_ARR);
    LL_TIM_OC_SetMode(TIM1, LL_TIM_CHANNEL_CH1, LL_TIM_OCMODE_PWM1);
    LL_TIM_OC_SetCompareCH1(TIM1, (LIGHT_ARR + 1u) * (percent > 100 ? 100u : percent) / 100u);
    LL_TIM_CC_EnableChannel(TIM1, LL_TIM_CHANNEL_CH1);
    LL_TIM_EnableAllOutputs(TIM1);
    alternate(LIGHT, LL_GPIO_AF_1, false);
    LL_TIM_EnableCounter(TIM1);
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

/* --- the flash, shared with the radio's core ------------------------------------------------- */

/* Semaphores as ST's BLE examples number them (hw_conf.h): 2 the flash, 6 CPU2 forbids CPU1's
 * writes, 7 CPU1 writing; each double word written as ST's flash_driver.c does it (AN5289 to read).
 * The erase and the write in range 1, where the processor always runs. */
#define SEM_FLASH 2u
#define SEM_CPU1_BLOCKED 6u
#define SEM_CPU1_WRITES 7u
#define SEM_RNG 0u
#define SEM_RCC 3u   /* the clocks, between the cores */
#define SEM_STOP 4u  /* CPU1 entering Stop */

static const struct { uint32_t at, size; } regions[] = {
    [REGION_GATEWAY] = {0x08081000u, 4096u},
    [REGION_SETTINGS] = {0x08082000u, 8192u},
    [REGION_EVENTS] = {0x08084000u, 16384u},
    [REGION_BOOTLOG] = {0x08088000u, 16384u},
    [REGION_NETWORK] = {0x0807F000u, 8192u},
};

static bool within(port_region_t r, uint32_t at, uint32_t len)
{
    return (unsigned)r < sizeof regions / sizeof regions[0] && at <= regions[r].size
        && len <= regions[r].size - at;
}

bool port_flash_read(port_region_t r, uint32_t at, void *buf, uint32_t len)
{
    if (!within(r, at, len))
        return false;
    __builtin_memcpy(buf, (const void *)(regions[r].at + at), len);
    return true;
}

static void flash(bool open)
{
    if (open) {
        while (LL_HSEM_1StepLock(HSEM, SEM_FLASH)) {
        }
        if (READ_BIT(FLASH->CR, FLASH_CR_LOCK)) {
            FLASH->KEYR = 0x45670123u;  /* stm32wbxx_hal_flash.h */
            FLASH->KEYR = 0xCDEF89ABu;
        }
    } else {
        SET_BIT(FLASH->CR, FLASH_CR_LOCK);
        LL_HSEM_ReleaseLock(HSEM, SEM_FLASH, 0);
    }
}

/* One operation, while CPU2 allows it: an erase of a page, or a double word. */
static bool flash_one(uint32_t page_or_at, const uint8_t *dw)
{
    const uint32_t errors = FLASH_SR_OPERR | FLASH_SR_PROGERR | FLASH_SR_WRPERR | FLASH_SR_PGAERR
                          | FLASH_SR_SIZERR | FLASH_SR_PGSERR | FLASH_SR_MISERR | FLASH_SR_FASTERR;
    for (;;) {
        until(&FLASH->SR, FLASH_SR_PESD, 0);
        __disable_irq();
        if (!LL_HSEM_GetStatus(HSEM, SEM_CPU1_BLOCKED) && !LL_HSEM_1StepLock(HSEM, SEM_CPU1_WRITES))
            break;
        __enable_irq();
    }
    FLASH->SR = errors;
    if (!dw) {
        MODIFY_REG(FLASH->CR, FLASH_CR_PNB, page_or_at << FLASH_CR_PNB_Pos);
        SET_BIT(FLASH->CR, FLASH_CR_PER);
        SET_BIT(FLASH->CR, FLASH_CR_STRT);
    } else {
        uint32_t w[2];
        __builtin_memcpy(w, dw, 8);
        SET_BIT(FLASH->CR, FLASH_CR_PG);
        *(volatile uint32_t *)page_or_at = w[0];
        __ISB();
        *(volatile uint32_t *)(page_or_at + 4u) = w[1];
    }
    until(&FLASH->SR, FLASH_SR_BSY, 0);  /* an erase 24.5 ms at most (DS11929 table 65) */
    const bool ok = (FLASH->SR & errors) == 0;
    FLASH->SR = errors | FLASH_SR_EOP;
    CLEAR_BIT(FLASH->CR, FLASH_CR_PG | FLASH_CR_PER);
    until(&FLASH->SR, FLASH_SR_CFGBSY, 0);
    LL_HSEM_ReleaseLock(HSEM, SEM_CPU1_WRITES, 0);
    __enable_irq();
    return ok;
}

bool port_flash_write(port_region_t r, uint32_t at, const void *buf, uint32_t len)
{
    if (!within(r, at, len) || at % 8u || len % 8u)
        return false;
    bool ok = true;
    flash(true);
    for (uint32_t k = 0; k < len && ok; k += 8u)
        ok = flash_one(regions[r].at + at + k, (const uint8_t *)buf + k);
    flash(false);
    return ok && __builtin_memcmp((const void *)(regions[r].at + at), buf, len) == 0;
}

bool port_flash_erase(port_region_t r, uint32_t page)
{
    if (!within(r, page * 4096u, 4096u))
        return false;
    flash(true);
    radio_erase(true);  /* the radio's core told, as ST's driver does it */
    const bool ok = flash_one((regions[r].at - FLASH_BASE) / 4096u + page, (const uint8_t *)0);
    radio_erase(false);
    flash(false);
    return ok;
}

/* --- random bytes, ST's loader --------------------------------------------------------------- */

void port_random(uint8_t *out, unsigned n)
{
    while (LL_HSEM_1StepLock(HSEM, SEM_RNG)) {
    }
    LL_RCC_HSI48_Enable();
    until(&RCC->CRRCR, RCC_CRRCR_HSI48RDY, RCC_CRRCR_HSI48RDY);
    LL_RCC_SetCLK48ClockSource(LL_RCC_CLK48_CLKSOURCE_HSI48);
    LL_RCC_SetRNGClockSource(LL_RCC_RNG_CLKSOURCE_CLK48);
    LL_AHB3_GRP1_EnableClock(LL_AHB3_GRP1_PERIPH_RNG);
    LL_RNG_Enable(RNG);
    while (n) {
        if (LL_RNG_IsActiveFlag_SEIS(RNG) || LL_RNG_IsActiveFlag_CEIS(RNG)) {
            LL_RNG_ClearFlag_SEIS(RNG);  /* a seed error: started again */
            LL_RNG_ClearFlag_CEIS(RNG);
            LL_RNG_Disable(RNG);
            LL_RNG_Enable(RNG);
        }
        if (!LL_RNG_IsActiveFlag_DRDY(RNG))
            continue;
        uint32_t v = LL_RNG_ReadRandData32(RNG);
        for (unsigned b = 0; b < 4u && n; b++, n--, v >>= 8)
            *out++ = (uint8_t)v;
    }
    LL_RNG_Disable(RNG);
    LL_AHB3_GRP1_DisableClock(LL_AHB3_GRP1_PERIPH_RNG);
    LL_RCC_HSI48_Disable();
    LL_HSEM_ReleaseLock(HSEM, SEM_RNG, 0);
}

/* ST's BLE_Ota at 0x08000000 takes the update where the program asks it at the start of SRAM1:
 * 0x01, then the first page and the number of pages it may erase, the program's room, 7 and 122
 * (ST's BLE_Ota, app_conf.h; AN5247 to read). The linker keeps those bytes from the program. */
void port_loader(void)
{
    volatile uint8_t *ask = (volatile uint8_t *)SRAM1_BASE;
    ask[0] = 0x01;
    ask[1] = 7;
    ask[2] = 120;
    NVIC_SystemReset();
}

/* The image's tags for BLE_Ota, as ST's BLE_HeartRate_ota sets them: at 0x08007140 the address of
 * the last word, the last word at the image's end (agni.ld). */
__attribute__((section("TAG_OTA_END"), used)) const uint32_t ota_end = 0x94448A29u;
__attribute__((section("TAG_OTA_START"), used)) const uint32_t ota_start = (uint32_t)&ota_end;

/* --- the start, the main loop, the sleep ----------------------------------------------------- */

#define TICK_MS (AGNI_TICK_S * 1000u)
#define LID_MS 20000u   /* the watchdog's refresh alone while asleep for the lid */
#define SETTLE_MS 10u   /* a button's bounce: tried on the unit */

static uint32_t next_tick, ui_at;

void port_wake_in(uint32_t ms) { ui_at = ms ? (port_ms() + ms) | 1u : 0u; }

/* The HSE's tuning, from the OTP's last record with the id 0: the BD address, then the tuning, then
 * the id, in 8 B (ST's otp.c and otp.h). */
static void hse_tuning(void)
{
    for (const uint8_t *p = (const uint8_t *)(OTP_AREA_END_ADDR - 7u);
         p >= (const uint8_t *)OTP_AREA_BASE; p -= 8)
        if (p[7] == 0u) {
            LL_RCC_HSE_SetCapacitorTuning(p[6]);
            return;
        }
}

static void hsi_on(void)
{
    LL_RCC_HSI_Enable();
    while (!LL_RCC_HSI_IsReady()) {
    }
    LL_RCC_SetSysClkSource(LL_RCC_SYS_CLKSOURCE_HSI);
    LL_RCC_SetSMPSClockSource(LL_RCC_SMPS_CLKSOURCE_HSI);
    while (LL_RCC_GetSysClkSource() != LL_RCC_SYS_CLKSOURCE_STATUS_HSI) {
    }
}

static void hse_on(void)  /* flash 1 WS at 32 MHz in range 1 (RM0434, table 4) */
{
    LL_RCC_HSE_Enable();
    LL_FLASH_SetLatency(LL_FLASH_LATENCY_1);
    while (!LL_RCC_HSE_IsReady()) {
    }
    LL_RCC_SetSysClkSource(LL_RCC_SYS_CLKSOURCE_HSE);
    while (LL_RCC_GetSysClkSource() != LL_RCC_SYS_CLKSOURCE_STATUS_HSE) {
    }
    LL_RCC_SetSMPSClockSource(LL_RCC_SMPS_CLKSOURCE_HSE);  /* 8 MHz (RM0434, 6.2.14, table 35) */
}

/* Into Stop and out of it as ST's stm32_lpm_if.c: the clocks taken under the cores' semaphore; the
 * HSI16 as the system's clock while both cores sleep, as the wake's own clock is (STOPWUCK). */
static void stop_enter(void)
{
    while (LL_HSEM_1StepLock(HSEM, SEM_RCC)) {
    }
    if (!LL_HSEM_1StepLock(HSEM, SEM_STOP)) {
        if (LL_PWR_IsActiveFlag_C2DS() || LL_PWR_IsActiveFlag_C2SB()) {
            LL_HSEM_ReleaseLock(HSEM, SEM_STOP, 0);
            hsi_on();
        }
    } else
        hsi_on();
    LL_HSEM_ReleaseLock(HSEM, SEM_RCC, 0);
}

static void stop_leave(void)
{
    LL_HSEM_ReleaseLock(HSEM, SEM_STOP, 0);
    while (LL_HSEM_1StepLock(HSEM, SEM_RCC)) {
    }
    if (LL_RCC_GetSysClkSource() == LL_RCC_SYS_CLKSOURCE_STATUS_HSI)
        hse_on();
    LL_HSEM_ReleaseLock(HSEM, SEM_RCC, 0);
}

/* Before main, from ST's startup: the FPU on and the vectors where the program begins, after ST's
 * loader, as ST's system_stm32wbxx.c sets both. */
void SystemInit(void)
{
    extern const uint32_t g_pfnVectors[];
    SCB->CPACR |= (3uL << 20) | (3uL << 22);
    SCB->VTOR = (uint32_t)g_pfnVectors;
}

#define REV_Y 0x2001u  /* DBGMCU_IDCODE's REV_ID on the chip's revision Y (ES0394 Rev 18, table 2) */

static void clocks(void)
{
    hse_tuning();
    hse_on();
    LL_RCC_MSI_Disable();
    LL_RCC_SetSMPSPrescaler(LL_RCC_SMPS_DIV_0);
    LL_RCC_SetClkAfterWakeFromStop(LL_RCC_STOP_WAKEUPCLOCK_HSI);
    /* the step-down converter as ST's example: 80 mA at the start, 1.40 V, which holds the radio
     * to 3.7 dBm by ST's comment there. On the chip's revision Y it stays in bypass, as after a
     * reset: there its change to bypass in Stop 2 may upset the whole system, and ST's way out
     * is not to use it (ES0394 Rev 18, 2.2.21; REV_ID 0x2001 is Y, 0x2003 is X). */
    if ((DBGMCU->IDCODE & DBGMCU_IDCODE_REV_ID) >> DBGMCU_IDCODE_REV_ID_Pos != REV_Y) {
        LL_PWR_SMPS_SetStartupCurrent(LL_PWR_SMPS_STARTUP_CURRENT_80MA);
        LL_PWR_SMPS_SetOutputVoltageLevel(LL_PWR_SMPS_OUTPUT_VOLTAGE_1V40);
        LL_PWR_SMPS_SetMode(LL_PWR_SMPS_STEP_DOWN);
        LL_PWR_SMPS_Enable();
    }
    LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOA | LL_AHB2_GRP1_PERIPH_GPIOB
                             | LL_AHB2_GRP1_PERIPH_GPIOC | LL_AHB2_GRP1_PERIPH_GPIOD);
    LL_AHB3_GRP1_EnableClock(LL_AHB3_GRP1_PERIPH_HSEM);
}

static void watchdog(void)  /* LSI / 256, 4095: some 32 s (PRINCIPLE.md, The processor's day) */
{
    LL_IWDG_Enable(IWDG);
    LL_IWDG_EnableWriteAccess(IWDG);
    LL_IWDG_SetPrescaler(IWDG, LL_IWDG_PRESCALER_256);
    LL_IWDG_SetReloadCounter(IWDG, 4095);
    until(&IWDG->SR, IWDG_SR_PVU | IWDG_SR_RVU, 0);
    LL_IWDG_ReloadCounter(IWDG);
}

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
    output(VCOM, false);  /* low while RST is high */
    output(LIGHT, false);
    output(LCD_SI, false);
    output(LCD_SCS, false);
    output(LCD_SCLK, false);
    output(LCD_RST, true);  /* black until the whole picture is written */
    output(LCD_POWER, false);
    input(LID, LL_GPIO_PULL_NO);  /* a changeover through 330 Ohm, held by its 10 nF */
    for (unsigned k = 0; k < BUTTONS; k++) {
        input(buttons[k].port, buttons[k].pin, LL_GPIO_PULL_UP);
        LL_SYSCFG_SetEXTISource(buttons[k].source_port, buttons[k].source_line);
        line_on(buttons[k].line, true);
    }
    LL_SYSCFG_SetEXTISource(LL_SYSCFG_EXTI_PORTA, LL_SYSCFG_EXTI_LINE15);
    line_on(LL_EXTI_LINE_15, true);
    LL_SYSCFG_SetEXTISource(LL_SYSCFG_EXTI_PORTD, LL_SYSCFG_EXTI_LINE1);
    LL_EXTI_EnableIT_0_31(LL_EXTI_LINE_17 | LL_EXTI_LINE_19);  /* alarm A, the wake-up timer */
    LL_EXTI_EnableRisingTrig_0_31(LL_EXTI_LINE_17 | LL_EXTI_LINE_19);
    static const IRQn_Type irqs[] = {RTC_WKUP_IRQn, RTC_Alarm_IRQn, EXTI0_IRQn, EXTI1_IRQn,
                                     EXTI4_IRQn, EXTI9_5_IRQn, EXTI15_10_IRQn};
    for (unsigned k = 0; k < sizeof irqs / sizeof irqs[0]; k++)
        NVIC_EnableIRQ(irqs[k]);
}

/* Stop 2 unless a timer runs that stops in it, the light's or the piezo's: then Sleep. */
static void nap(uint32_t ms)
{
    wake_after(ms);
    __disable_irq();
    if (!woke_alarm && !woke_button && !woke_lid && edges_in == edges_out && !radio_busy()) {
        if (lit || ringing)
            LL_LPM_EnableSleep();
        else {
            LL_PWR_SetPowerMode(LL_PWR_MODE_STOP2);
            LL_LPM_EnableDeepSleep();
            stop_enter();
        }
        __WFI();
        if (!lit && !ringing)
            stop_leave();
        LL_LPM_EnableSleep();
    }
    __enable_irq();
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
        if (lid_sleep) {  /* the reset button alone, for its 5 s (the core's ui_buttons) */
            take(&woke_alarm);
            edges_out = edges_in;
            if (take(&woke_button)) {
                wait_ms(SETTLE_MS);
                take(&woke_button);
                agni_wake(AGNI_BUTTON);
            }
            if (ui_at && (int32_t)(port_ms() - ui_at) >= 0) {
                ui_at = 0;
                agni_wake(AGNI_BUTTON);
            }
            radio_events();  /* what a reset's leaving brings back; the parent is not asked */
            const uint32_t left = ui_at - port_ms();
            if (!ui_at || (int32_t)left > 0)
                nap(ui_at && left < LID_MS ? left : LID_MS);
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
