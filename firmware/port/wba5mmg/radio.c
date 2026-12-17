/* The WBA5MMG's radio: ST's STM32_WPAN for the WBA runs in the processor itself, Bluetooth and
 * Zigbee sharing the one radio by ST's concurrent link layer, as ST's example BLE_HeartRate_Zigbee
 * runs them (NUCLEO-WBA65RI, STM32CubeWBA v1.11.0); the end device sleeps as ST's
 * Zigbee_TempMeas_Server_SED (NUCLEO-WBA55CG) does. tools/st_wba.sh fetches ST's set. ST's
 * sequencer runs the stacks from the main loop (radio_poll); ST's application files are replaced by
 * the few calls below, each named after the file of ST's that it stands for. Bluetooth serves the
 * phone's window (FRAMES.md); Zigbee is a sleepy end device with the clusters of a thermostat
 * (PRINCIPLE.md, The network), as on the WB5MMG. */

#include <stdlib.h>
#include <string.h>

#include "app_common.h"
#include "main.h"
#include "stm32_rtos.h"
#include "stm32_seq.h"
#include "stm32_lpm.h"
#include "stm32_lpm_if.h"
#include "scm.h"
#include "baes.h"
#include "RTDebug.h"
#include "linklayer_plat.h"
#include "ll_sys_if.h"
#include "ll_sys_startup.h"
#include "evnt_schdlr_gnrc_if.h"
#include "blestack.h"
#include "bleplat.h"
#include "ble_core.h"
#include "ble_wrap.c"  /* the commands' wrappers, as ST's bleplat.c takes them */
#include "zigbee.h"
#include "zigbee_plat.h"
#include "zigbee.stm32wba.sys.h"
#include "zcl/zcl.h"
#include "zcl/general/zcl.basic.h"
#include "zcl/general/zcl.identify.h"
#include "zcl/general/zcl.onoff.h"
#include "zcl/general/zcl.power.config.h"
#include "zcl/general/zcl.temp.meas.h"
#include "zcl/general/zcl.therm.h"
#include "zcl/general/zcl.therm.ui.h"
#include "zcl/general/zcl.time.h"
#include "zcl/general/zcl.wcm.h"

#include "../port.h"
#include "../../core/agni.h"
#include "../../core/crc32.h"
#include "../../core/frames.h"
#include "../../core/cells.h"
#include "../../core/net.h"
#include "../../core/settings.h"
#include "radio.h"

void APP_ZIGBEE_Init(void);  /* in ST's Zigbee library, zigbee.stm32wba.rtos.o */
void APP_ZIGBEE_Task(void);
extern const uint8_t sec_key_ha[ZB_SEC_KEYSIZE];  /* there too, as ST's app_zigbee.h names it */

static bool ready;  /* both stacks set up */

/* --- the system, as ST's main.c, app_entry.c and stm32wbaxx_it.c have it --------------------- */

uint32_t SystemCoreClock = 16000000u;  /* the HSI16 at reset */

/* For ST's clock manager, which calls it at each change; the PLL is not used. */
void SystemCoreClockUpdate(void)
{
    static const uint8_t shift[8] = {0, 0, 0, 0, 1, 2, 3, 4};  /* HPRE, RM0493's RCC_CFGR2 */
    uint32_t hz = 16000000u;
    if (LL_RCC_GetSysClkSource() == LL_RCC_SYS_CLKSOURCE_STATUS_HSE)
        hz = LL_RCC_HSE_IsEnabledPrescaler() ? 16000000u : 32000000u;
    SystemCoreClock = hz >> shift[(RCC->CFGR2 & RCC_CFGR2_HPRE) >> RCC_CFGR2_HPRE_Pos];
}

uint32_t HAL_GetTick(void) { return port_ms(); }

void Error_Handler(void)  /* the watchdog starts the unit again */
{
    for (;;) {
    }
}

/* ST's debug pins, not used */
void SYSTEM_DEBUG_SIGNAL_SET(system_debug_signal_t s) { (void)s; }
void SYSTEM_DEBUG_SIGNAL_RESET(system_debug_signal_t s) { (void)s; }
void SYSTEM_DEBUG_SIGNAL_TOGGLE(system_debug_signal_t s) { (void)s; }
void LINKLAYER_DEBUG_SIGNAL_SET(linklayer_debug_signal_t s) { (void)s; }
void LINKLAYER_DEBUG_SIGNAL_RESET(linklayer_debug_signal_t s) { (void)s; }
void LINKLAYER_DEBUG_SIGNAL_TOGGLE(linklayer_debug_signal_t s) { (void)s; }

/* The HSI16 off once the generator and the clock manager are done with it, as ST's app_entry.c
 * without its log. */
void RNG_KERNEL_CLK_OFF(void) { LL_RCC_HSI_Disable(); }
void SCM_HSI_CLK_OFF(void) { LL_RCC_HSI_Disable(); }

void HWCB_RNG_Process(void) { UTIL_SEQ_SetTask(1u << CFG_TASK_HW_RNG, TASK_PRIO_RNG); }
static void rng_task(void) { (void)HW_RNG_Process(); }

/* The core's random bytes from ST's generator, its pool filled first. */
void port_random(uint8_t *out, unsigned n)
{
    while (n) {
        uint32_t v;
        while (HW_RNG_Process() != HW_OK) {
        }
        HW_RNG_Get(1, &v);
        for (unsigned b = 0; b < 4u && n; b++, n--, v >>= 8)
            *out++ = (uint8_t)v;
    }
}

void RCC_IRQHandler(void)
{
    if (__HAL_RCC_GET_IT(RCC_IT_HSERDY)) {
        __HAL_RCC_CLEAR_IT(RCC_IT_HSERDY);
        SCM_HSE_StartStabilizationTimer();
    } else if (__HAL_RCC_GET_IT(RCC_IT_PLL1RDY)) {
        __HAL_RCC_CLEAR_IT(RCC_IT_PLL1RDY);
        scm_pllrdy_isr();
    }
}

void TIM17_IRQHandler(void)
{
    if (LL_TIM_IsActiveFlag_UPDATE(TIM17)) {
        LL_TIM_ClearFlag_UPDATE(TIM17);
        SCM_HSE_SW_HSERDY_isr();
    }
}

extern void (*radio_callback)(void);  /* linklayer_plat.c */
extern void (*low_isr_callback)(void);
extern volatile uint8_t radio_sw_low_isr_is_running_high_prio;

void RADIO_IRQHandler(void)
{
    if (radio_callback)
        radio_callback();
    LL_RCC_RADIO_DisableSleepTimerClock();
    __ISB();
}

void HASH_IRQHandler(void)  /* the link layer's low interrupt, on the hash block's line */
{
    NVIC_DisableIRQ(RADIO_SW_LOW_INTR_NUM);
    if (low_isr_callback)
        low_isr_callback();
    if (radio_sw_low_isr_is_running_high_prio) {
        NVIC_SetPriority(RADIO_SW_LOW_INTR_NUM, RADIO_INTR_PRIO_LOW);
        radio_sw_low_isr_is_running_high_prio = 0;
    }
    NVIC_EnableIRQ(RADIO_SW_LOW_INTR_NUM);
}

/* The 32 MHz crystal undivided in range 1, as ST's SystemClock_Config sets it for the radio, then
 * ST's clock manager, which keeps it there for the application and brings it back after Stop. */
void radio_clocks(void)
{
    LL_PWR_SetRegulVoltageScaling(LL_PWR_REGU_VOLTAGE_SCALE1);
    while (!LL_PWR_IsActiveFlag_VOS()) {
    }
    LL_RCC_HSE_Enable();
    while (!LL_RCC_HSE_IsReady()) {
    }
    LL_RCC_HSE_DisablePrescaler();
    LL_RCC_SetAHB5Divider(LL_RCC_AHB5_DIVIDER_1);
    LL_RCC_SetSysClkSource(LL_RCC_SYS_CLKSOURCE_HSE);
    while (LL_RCC_GetSysClkSource() != LL_RCC_SYS_CLKSOURCE_STATUS_HSE) {
    }
    LL_RCC_HSI_Disable();
    SystemCoreClockUpdate();
    scm_init();
    scm_setwaitstates(HSE32);
    scm_setsystemclock(SCM_USER_APP, HSE_32MHZ);
    NVIC_SetPriority(RCC_IRQn, RCC_INTR_PRIO);
    NVIC_EnableIRQ(RCC_IRQn);
}

/* --- the low-power modes that the link layer allows, ST's tiny_lpm in short ------------------- */

#define LPM_USERS 8u
static uint8_t lpm_max[LPM_USERS];  /* each user's deepest mode, by CFG_LPM_Id_t */

void UTIL_LPM_SetMaxMode(UTIL_LPM_bm_t ids, uint8_t mode)
{
    UTILS_ENTER_CRITICAL_SECTION();
    for (unsigned k = 0; k < LPM_USERS; k++)
        if (ids >> k & 1u)
            lpm_max[k] = mode;
    UTILS_EXIT_CRITICAL_SECTION();
}

uint8_t UTIL_LPM_GetMaxMode(void)
{
    uint8_t m = UTIL_LPM_MAX_MODE;
    for (unsigned k = 0; k < LPM_USERS; k++)
        if (lpm_max[k] < m)
            m = lpm_max[k];
    return m;
}

bool radio_may_stop(void) { return UTIL_LPM_GetMaxMode() >= UTIL_LPM_STOP1_MODE; }

/* Before the WFI, the interrupts off: ST's UTIL_SEQ_PreIdle and PWR_EnterStopMode, or
 * PWR_EnterSleepMode (stm32_lpm_if.c of Zigbee_TempMeas_Server_SED). The radio stays in its own
 * sleep through Stop 1, as there: ST puts it in deep sleep only before Standby or Stop 2. */
void radio_sleep(bool stop)
{
    LL_PWR_ClearFlag_STOP();
    LINKLAYER_PLAT_NotifyWFIEnter();
    if (stop) {
        scm_setwaitstates(LP);
        while (!LL_PWR_IsActiveFlag_ACTVOS()) {
        }
    }
}

/* After it, the interrupts still off: PWR_ExitStopMode or PWR_ExitSleepMode, then
 * UTIL_SEQ_PostIdle. */
void radio_wake(bool stop)
{
    LINKLAYER_PLAT_NotifyWFIExit();
    if (stop) {
        if (LL_PWR_IsActiveFlag_STOP()) {
            if (isRadioActive() == SCM_RADIO_NOT_ACTIVE)
                SCM_HSE_Clear_SW_HSERDY();
            scm_setup();
        } else
            scm_setwaitstates(RUN);
    }
    LL_AHB5_GRP1_EnableClock(LL_AHB5_GRP1_PERIPH_RADIO);
    (void)ll_sys_dp_slp_exit();
    UTIL_LPM_SetMaxMode(1u << CFG_LPM_LL_DEEPSLEEP, UTIL_LPM_MAX_MODE);
}

/* Out of Stop on the HSI16: the crystal back by the clock manager's interrupts, which the port
 * waits for, its timings being the crystal's. */
void radio_clock_back(void)
{
    while (LL_RCC_GetSysClkSource() != LL_RCC_SYS_CLKSOURCE_STATUS_HSE) {
    }
}

/* --- the flash kept clear of the radio, as ST's Flash Manager keeps it (rf_timing_synchro.c) -- */

/* A time of the radio's own asked of the link layer's scheduler, ST's 0.1 ms to spare added
 * (flash_manager.h); the flash's work done in it, timed by the processor's cycle counter. Its
 * start comes by the link layer's interrupt; one not given in 0.5 s, a bound of the port's own,
 * leaves the work to be done all the same. */
#define WINDOW_SPARE_US 100u
#define WINDOW_WAIT_MS 500u

static ext_evnt_hndl_t window_h;
static volatile bool granted;
static uint32_t window_from, window_cycles;

static uint32_t window_started(ext_evnt_hndl_t h, uint32_t slot, void *priv)
{
    (void)h; (void)slot; (void)priv;
    window_from = DWT->CYCCNT;
    granted = true;
    return 0;
}

void radio_window(uint32_t us)
{
    window_h = NULL;
    if (!ready)
        return;
    extrnl_evnt_st_t e;
    memset(&e, 0, sizeof e);
    e.durn_min = us + WINDOW_SPARE_US;
    e.priority = PRIORITY_DEFAULT;
    e.blocked = STATE_NOT_BLOCKED;
    e.evnt_strtd_cbk = window_started;
    window_cycles = SystemCoreClock / 1000000u * us;
    granted = false;
    window_h = evnt_schdlr_rgstr_gnrc_evnt(&e);
    const uint32_t from = port_ms();
    while (window_h && !granted && port_ms() - from < WINDOW_WAIT_MS) {
    }
    __disable_irq();
    if (window_h && !granted) {
        (void)evnt_schdlr_unrgstr_gnrc_evnt(window_h);
        window_h = NULL;
    }
    __enable_irq();
}

bool radio_window_open(void)
{
    return !window_h || DWT->CYCCNT - window_from < window_cycles;
}

void radio_window_end(void)
{
    if (window_h)
        (void)evnt_schdlr_gnrc_evnt_cmplt(window_h);
    window_h = NULL;
}

/* --- Bluetooth's platform: ST's bleplat.c, host_stack_if.c and ble_timer.c ------------------- */

void BLEPLAT_Init(void) {}
void BLEPLAT_NvmStore(const uint64_t *ptr, uint16_t size) { (void)ptr; (void)size; }  /* no bond */
void BLEPLAT_RngGet(uint8_t n, uint32_t *val) { HW_RNG_Get(n, val); }

void BLEPLAT_AesEcbEncrypt(const uint8_t *key, const uint8_t *input, uint8_t *output)
{
    BAES_EcbCrypt(key, input, output, 1);
}

void BLEPLAT_AesCmacSetKey(const uint8_t *key) { BAES_CmacSetKey(key); }

void BLEPLAT_AesCmacCompute(const uint8_t *input, uint32_t input_length, uint8_t *output_tag)
{
    BAES_CmacCompute(input, input_length, output_tag);
}

int BLEPLAT_AesCcmCrypt(uint8_t mode, const uint8_t *key, uint8_t iv_length, const uint8_t *iv,
                        uint16_t add_length, const uint8_t *add, uint32_t input_length,
                        const uint8_t *input, uint8_t tag_length, uint8_t *tag, uint8_t *output)
{
    return BAES_CcmCrypt(mode, key, iv_length, iv, add_length, add, input_length, input,
                         tag_length, tag, output);
}

/* The P-256 keys serve only the pairing of LE Secure Connections (the library's smp_sc.o asks
 * for them), which the window does not use: its check is the frames' own (FRAMES.md). ST's PKA
 * is left off. */
int BLEPLAT_PkaStartP256Key(const uint32_t *local_private_key)
{
    (void)local_private_key;
    return BLEPLAT_ERROR;
}
void BLEPLAT_PkaReadP256Key(uint32_t *local_public_key) { (void)local_public_key; }
int BLEPLAT_PkaStartDhKey(const uint32_t *local_private_key, const uint32_t *remote_public_key)
{
    (void)local_private_key; (void)remote_public_key;
    return BLEPLAT_ERROR;
}
int BLEPLAT_PkaReadDhKey(uint32_t *dh_key)
{
    (void)dh_key;
    return BLEPLAT_ERROR;
}

void BleStackCB_Process(void) { UTIL_SEQ_SetTask(1u << CFG_TASK_BLE_HOST, CFG_SEQ_PRIO_0); }
void HostStack_Process(void) { BleStackCB_Process(); }

static void ble_host(void)
{
    if (BleStack_Process() == 0u)
        BleStackCB_Process();
}

/* The stack's timers, of milliseconds, on the port's clock; ST takes them from a pool of its own,
 * eight here, a bound of the port's own, the stack told when none is left. */
#define TIMERS 8u
static struct {
    bool on;
    uint16_t id;
    uint32_t at;
} timers[TIMERS];

void BLEPLAT_TimerStop(uint16_t id)
{
    for (unsigned k = 0; k < TIMERS; k++)
        if (timers[k].on && timers[k].id == id)
            timers[k].on = false;
}

uint8_t BLEPLAT_TimerStart(uint16_t id, uint32_t timeout)
{
    BLEPLAT_TimerStop(id);
    for (unsigned k = 0; k < TIMERS; k++)
        if (!timers[k].on) {
            timers[k].on = true;
            timers[k].id = id;
            timers[k].at = port_ms() + timeout;
            return (uint8_t)BLEPLAT_OK;
        }
    return (uint8_t)BLEPLAT_FULL;
}

static void timers_due(void)
{
    const uint32_t now = port_ms();
    for (unsigned k = 0; k < TIMERS; k++)
        if (timers[k].on && (int32_t)(now - timers[k].at) >= 0) {
            timers[k].on = false;
            BLEPLATCB_TimerExpiry(timers[k].id);
            BleStackCB_Process();
        }
}

static uint32_t timers_next(uint32_t now)
{
    uint32_t next = UINT32_MAX;
    for (unsigned k = 0; k < TIMERS; k++)
        if (timers[k].on) {
            const uint32_t d = (int32_t)(timers[k].at - now) > 0 ? timers[k].at - now : 0u;
            next = d < next ? d : next;
        }
    return next;
}

/* --- Bluetooth: the phone's window (FRAMES.md) ---------------------------------------------- */

/* The unit's own service and its two characteristics, d6f3000x-7393-4a87-a84a-d79b32975f20:
 * 1 the service, 2 written to the unit, 3 notified from it; little-endian as the stack takes
 * them. */
#define AGNI_UUID(x) \
    {0x20, 0x5f, 0x97, 0x32, 0x9b, 0xd7, 0x4a, 0xa8, 0x87, 0x4a, 0x93, 0x73, x, 0x00, 0xf3, 0xd6}
#define FRAME_MAX 20u
#define NO_LINK 0xFFFFu
#define ADV_MIN 0x80u  /* 80 to 100 ms by 0.625 ms, ST's fast advertising; tried on the unit */
#define ADV_MAX 0xA0u

static const uint8_t name[] = {AD_TYPE_COMPLETE_LOCAL_NAME, 'A', 'g', 'n', 'i'};
static const uint8_t uuid_list[] = {AD_TYPE_128_BIT_SERV_UUID_CMPLT_LIST, 0x20, 0x5f, 0x97, 0x32,
                                    0x9b, 0xd7, 0x4a, 0xa8, 0x87, 0x4a, 0x93, 0x73, 0x01, 0x00,
                                    0xf3, 0xd6};
static uint16_t svc, to_unit, from_unit, link = NO_LINK;
static bool window, advertising, tx_full;

/* The public address as ST's example takes it, from the unique number (app_ble.c). */
static const uint8_t *address(void)
{
    static uint8_t a[6] = {0x00, 0x00, 0x00, 0xE1, 0x80, 0x00};  /* ST's where none is written */
    const uint32_t udn = LL_FLASH_GetUDN();
    if (udn != 0xFFFFFFFFu) {
        const uint32_t company = LL_FLASH_GetSTCompanyID();
        a[0] = (uint8_t)udn;
        a[1] = (uint8_t)(udn >> 8);
        a[2] = (uint8_t)LL_FLASH_GetDeviceID();
        a[3] = (uint8_t)company;
        a[4] = (uint8_t)(company >> 8);
        a[5] = (uint8_t)(company >> 16);
    }
    return a;
}

static void advertise(bool on)
{
    if (on && !advertising && link == NO_LINK)
        advertising = aci_gap_set_discoverable(ADV_IND, ADV_MIN, ADV_MAX, GAP_PUBLIC_ADDR,
                                               NO_WHITE_LIST_USE, sizeof name, name,
                                               sizeof uuid_list, uuid_list, 0, 0)
                      == BLE_STATUS_SUCCESS;
    else if (!on && advertising) {
        (void)aci_gap_set_non_discoverable();
        advertising = false;
    }
}

/* A Bluetooth listener's advertisement (net.c): not connectable, every 100 ms, stopped by the
 * main loop after 250 ms, which gives three: one at the start and one 100 to 110 ms after each
 * (the interval and the Core Specification's delay of up to 10 ms). The stack starts with its
 * own flags and transmit power as the data (ble_gap_aci.h, ACI_GAP_SET_DISCOVERABLE); the power
 * is taken out and the advertisement put in, its flags for the stack's. Whether the first of the
 * three already carries it is open. Left out while the window is open or its page is linked. */
#define LISTEN_ADV 0xA0u
#define LISTEN_MS 250u

static bool listening;
static uint32_t listen_until;

static void listen_stop(void)
{
    if (listening) {
        (void)aci_gap_set_non_discoverable();
        listening = false;
    }
}

void port_advertise(const uint8_t *ad, unsigned n)
{
    if (!ready || window || advertising || link != NO_LINK || n > 31u)
        return;
    listen_stop();
    if (aci_gap_set_discoverable(ADV_NONCONN_IND, LISTEN_ADV, LISTEN_ADV, GAP_PUBLIC_ADDR,
                                 NO_WHITE_LIST_USE, 0, NULL, 0, NULL, 0, 0)
        != BLE_STATUS_SUCCESS)
        return;
    listening = true;
    listen_until = port_ms() + LISTEN_MS;
    (void)aci_gap_delete_ad_type(AD_TYPE_TX_POWER_LEVEL);
    (void)aci_gap_update_adv_data((uint8_t)n, ad);
}

static void listen_due(void)
{
    if (listening && (int32_t)(port_ms() - listen_until) >= 0)
        listen_stop();
}

static uint32_t listen_left(uint32_t now)
{
    return !listening ? UINT32_MAX : (int32_t)(listen_until - now) > 0 ? listen_until - now : 0u;
}

/* The stack's events that the window takes, kept for the task that follows: no command may be
 * given from within the stack's own processing (blestack.h). A full queue holds the stack back
 * until it is emptied, as ST's memory manager does. */
enum { EV_DISCONNECT, EV_CONNECT, EV_WRITE, EV_TX_READY };
#define EVENTS 8u
static struct {
    uint8_t kind, len;
    uint16_t handle;
    uint8_t data[FRAME_MAX];
} events[EVENTS];
static uint8_t ev_in, ev_out;
static bool held_back;

static bool queue(uint8_t kind, uint16_t handle, const uint8_t *data, uint8_t len)
{
    if ((uint8_t)(ev_in - ev_out) >= EVENTS) {
        held_back = true;
        return false;
    }
    const unsigned k = ev_in % EVENTS;
    events[k].kind = kind;
    events[k].handle = handle;
    events[k].len = len;
    if (len)
        memcpy(events[k].data, data, len);
    ev_in++;
    UTIL_SEQ_SetTask(1u << CFG_TASK_BLE_EVENTS, CFG_SEQ_PRIO_0);
    return true;
}

uint8_t BLECB_Indication(const uint8_t *data, uint16_t length, const uint8_t *ext_data,
                         uint16_t ext_length)
{
    (void)length; (void)ext_data; (void)ext_length;
    if (data[0] != HCI_EVENT_PKT_TYPE)
        return BLE_STATUS_SUCCESS;
    const uint8_t code = data[1], *p = &data[3];
    bool taken = true;
    if (code == HCI_DISCONNECTION_COMPLETE_EVT_CODE)
        taken = queue(EV_DISCONNECT, 0, NULL, 0);
    else if (code == HCI_LE_META_EVT_CODE
             && (p[0] == HCI_LE_CONNECTION_COMPLETE_SUBEVT_CODE
                 || p[0] == HCI_LE_ENHANCED_CONNECTION_COMPLETE_SUBEVT_CODE)) {
        const hci_le_connection_complete_event_rp0 *c = (const void *)&p[1];
        if (c->Status == BLE_STATUS_SUCCESS)
            taken = queue(EV_CONNECT, c->Connection_Handle, NULL, 0);
    } else if (code == HCI_VENDOR_SPECIFIC_DEBUG_EVT_CODE) {
        const uint16_t ecode = (uint16_t)(p[0] | p[1] << 8);
        if (ecode == ACI_GATT_ATTRIBUTE_MODIFIED_VSEVT_CODE) {
            const aci_gatt_attribute_modified_event_rp0 *m = (const void *)&p[2];
            if (m->Attr_Handle == to_unit + 1u && m->Attr_Data_Length <= FRAME_MAX)
                taken = queue(EV_WRITE, 0, m->Attr_Data, (uint8_t)m->Attr_Data_Length);
        } else if (ecode == ACI_GATT_TX_POOL_AVAILABLE_VSEVT_CODE)
            taken = queue(EV_TX_READY, 0, NULL, 0);
    }
    return taken ? BLE_STATUS_SUCCESS : BLE_STATUS_FAILED;
}

static void ble_events(void)
{
    while (ev_out != ev_in) {
        const unsigned k = ev_out % EVENTS;
        switch (events[k].kind) {
        case EV_DISCONNECT:
            link = NO_LINK;
            tx_full = false;
            frames_closed();
            break;
        case EV_CONNECT:
            link = events[k].handle;
            advertising = false;  /* the link ends the advertising */
            break;
        case EV_WRITE: frames_received(events[k].data, events[k].len); break;
        default:
            if (tx_full) {
                tx_full = false;
                frames_ready();
            }
            break;
        }
        ev_out++;
    }
    if (held_back) {
        held_back = false;
        BleStackCB_Process();
    }
}

/* The stack's buffers as ST's app_ble.c sizes them (app_conf.h); no bond kept, so the stack's
 * store is small. */
#define GATT_BUF \
    BLE_TOTAL_BUFFER_SIZE_GATT(CFG_BLE_NUM_GATT_ATTRIBUTES, CFG_BLE_NUM_GATT_SERVICES, \
                               CFG_BLE_ATT_VALUE_ARRAY_SIZE)
#define HOST_BUF BLE_TOTAL_BUFFER_SIZE(CFG_BLE_NUM_LINK, CFG_BLE_MBLOCK_COUNT, 0)
#define LL_BUF BLE_LL_BUFFER_SIZE(CFG_BLE_NUM_STATE_MACHINES, CFG_BLE_OPTIONS, 0)
static uint32_t host_buf[DIVC(HOST_BUF, 4)];
static uint32_t gatt_buf[DIVC(GATT_BUF, 4)];
static uint32_t ll_buf[DIVC(LL_BUF, 4)];
static uint16_t host_events[DIVC(CFG_BLE_HOST_EVENT_BUF_SIZE, 2)];
static uint64_t nvm_cache[CFG_BLE_NVM_U64];

static bool ble_start(void)
{
    UTIL_SEQ_RegTask(1u << CFG_TASK_BLE_HOST, UTIL_SEQ_RFU, ble_host);
    UTIL_SEQ_RegTask(1u << CFG_TASK_BLE_EVENTS, UTIL_SEQ_RFU, ble_events);
    BAES_Reset();
    const BleStack_init_t init = {
        .numAttrRecord = CFG_BLE_NUM_GATT_ATTRIBUTES,
        .numAttrServ = CFG_BLE_NUM_GATT_SERVICES,
        .attrValueArrSize = CFG_BLE_ATT_VALUE_ARRAY_SIZE,
        .prWriteListSize = CFG_BLE_ATTR_PREPARE_WRITE_VALUE_SIZE,
        .attMtu = CFG_BLE_ATT_MTU_MAX,
        .max_coc_nbr = CFG_BLE_COC_NBR_MAX,
        .max_coc_mps = CFG_BLE_COC_MPS_MAX,
        .max_coc_initiator_nbr = CFG_BLE_COC_INITIATOR_NBR_MAX,
        .max_add_eatt_bearers = 0,
        .numOfLinks = CFG_BLE_NUM_LINK,
        .mblockCount = CFG_BLE_MBLOCK_COUNT,
        .bleStartRamAddress = (uint8_t *)host_buf,
        .total_buffer_size = sizeof host_buf,
        .bleStartRamAddress_GATT = (uint8_t *)gatt_buf,
        .total_buffer_size_GATT = sizeof gatt_buf,
        .host_event_fifo_buffer = host_events,
        .host_event_fifo_buffer_size = DIVC(CFG_BLE_HOST_EVENT_BUF_SIZE, 2),
        .nvm_cache_buffer = nvm_cache,
        .nvm_cache_max_size = CFG_BLE_NVM_U64,
        .nvm_cache_size = CFG_BLE_NVM_U64 - 1u,
        .ll_sm_num = CFG_BLE_NUM_STATE_MACHINES,
        .ll_buffer = (uint8_t *)ll_buf,
        .ll_buffer_size = sizeof ll_buf,
        .options = CFG_BLE_OPTIONS,
    };
    if (BleStack_Init(&init) != BLE_STATUS_SUCCESS)
        return false;
    uint16_t gap, name_char, look;
    const Service_UUID_t s = {.Service_UUID_128 = AGNI_UUID(0x01)};
    const Char_UUID_t to = {.Char_UUID_128 = AGNI_UUID(0x02)};
    const Char_UUID_t from = {.Char_UUID_128 = AGNI_UUID(0x03)};
    return aci_hal_write_config_data(CONFIG_DATA_PUBLIC_ADDRESS_OFFSET,
                                     CONFIG_DATA_PUBLIC_ADDRESS_LEN, address())
               == BLE_STATUS_SUCCESS
        && aci_hal_set_tx_power_level(1, CFG_TX_POWER) == BLE_STATUS_SUCCESS
        && aci_gatt_init() == BLE_STATUS_SUCCESS
        && aci_gap_init(GAP_PERIPHERAL_ROLE, CFG_PRIVACY, sizeof name - 1u, &gap, &name_char,
                        &look)
               == BLE_STATUS_SUCCESS
        && aci_gatt_update_char_value(gap, name_char, 0, sizeof name - 1u, &name[1])
               == BLE_STATUS_SUCCESS
        && aci_gap_set_io_capability(IO_CAP_NO_INPUT_NO_OUTPUT) == BLE_STATUS_SUCCESS
        && aci_gatt_add_service(UUID_TYPE_128, &s, PRIMARY_SERVICE, 6, &svc) == BLE_STATUS_SUCCESS
        && aci_gatt_add_char(svc, UUID_TYPE_128, &to, FRAME_MAX,
                             CHAR_PROP_WRITE | CHAR_PROP_WRITE_WITHOUT_RESP, ATTR_PERMISSION_NONE,
                             GATT_NOTIFY_ATTRIBUTE_WRITE, 16, 1, &to_unit)
               == BLE_STATUS_SUCCESS
        && aci_gatt_add_char(svc, UUID_TYPE_128, &from, FRAME_MAX, CHAR_PROP_NOTIFY,
                             ATTR_PERMISSION_NONE, GATT_DONT_NOTIFY_EVENTS, 16, 1, &from_unit)
               == BLE_STATUS_SUCCESS;
}

void port_window(bool open)
{
    window = open;
    if (!ready)
        return;
    listen_stop();
    advertise(open);
    if (!open && link != NO_LINK)
        (void)hci_disconnect(link, HCI_REMOTE_USER_TERMINATED_CONNECTION_ERR_CODE);
}

bool port_frame(const uint8_t *frame, unsigned n)
{
    if (!ready || link == NO_LINK || n > FRAME_MAX)
        return true;  /* no page to take it: the window ends by frames_closed() */
    if (aci_gatt_update_char_value(svc, from_unit, 0, (uint8_t)n, frame)
        == BLE_STATUS_INSUFFICIENT_RESOURCES) {
        tx_full = true;
        return false;
    }
    return true;
}

/* --- Zigbee's platform: ST's zigbee_sys_if.c and zigbee_plat.c of Zigbee_TempMeas_Server_SED - */

void ZigbeeSys_Process(void) { APP_ZIGBEE_Task(); }

void ZigbeeSys_Init(void)
{
    UTIL_SEQ_RegTask(TASK_ZIGBEE_LAYER, UTIL_SEQ_RFU, ZigbeeSys_Process);
    UTIL_SEQ_SetTask(TASK_ZIGBEE_LAYER, TASK_PRIO_ZIGBEE_LAYER);
}

void ZigbeeSys_Resume(void) { UTIL_SEQ_ResumeTask(TASK_ZIGBEE_LAYER); }
void ZigbeeSys_SemaphoreSet(void) { UTIL_SEQ_SetTask(TASK_ZIGBEE_LAYER, TASK_PRIO_ZIGBEE_LAYER); }
void ZigbeeSys_SemaphoreWait(void) {}
void ZigbeeSys_EventSet(void) {}
void ZigbeeSys_EventWait(void) {}

void ZIGBEE_PLAT_Init(void) {}
void ZIGBEE_PLAT_RngInit(void) {}
void ZIGBEE_PLAT_RngProcess(void) { (void)HW_RNG_Process(); }

void ZIGBEE_PLAT_RngGet(uint8_t n, uint8_t *out)
{
    while (n) {
        uint32_t v;
        HW_RNG_Get(1, &v);
        const uint8_t k = n < 4u ? n : 4u;
        memcpy(out, &v, k);
        out += k;
        n = (uint8_t)(n - k);
    }
}

void ZIGBEE_PLAT_AesEcbEncrypt(const uint8_t *key, const uint8_t *in, uint8_t *out)
{
    BAES_EcbCrypt(key, in, out, HW_AES_ENC);
}
void ZIGBEE_PLAT_AesCmacSetKey(const uint8_t *key) { BAES_CmacSetKey(key); }
void ZIGBEE_PLAT_AesCmacSetVector(const uint8_t *iv) { BAES_CmacSetVector(iv); }
void ZIGBEE_PLAT_AesCrypt32(const uint32_t *in, uint32_t *out) { HW_AES_Crypt(in, out); }
void ZIGBEE_PLAT_AesCrypt(const uint8_t *in, uint8_t *out) { HW_AES_Crypt8(in, out); }
void ZIGBEE_PLAT_AesCmacCompute(const uint8_t *in, uint32_t n, uint8_t *tag)
{
    BAES_CmacCompute(in, n, tag);
}

/* The stack's memory from newlib's heap (libc.c), as ST's example takes it from malloc. */
bool ZIGBEE_PLAT_ZbHeapInit(void) { return true; }
void *ZIGBEE_PLAT_ZbHeapMalloc(uint32_t size) { return malloc(size); }
void ZIGBEE_PLAT_ZbHeapFree(void *p) { free(p); }
unsigned int ZIGBEE_PLAT_ZbHeapMallocCurrentSize(void) { return 0; }
bool ZIGBEE_PLAT_HeapInit(void) { return true; }
void *ZIGBEE_PLAT_HeapMalloc(uint32_t size) { return malloc(size); }
void ZIGBEE_PLAT_HeapFree(void *p) { free(p); }
unsigned int ZIGBEE_PLAT_HeapMallocCurrentSize(void) { return 0; }
unsigned long ZIGBEE_PLAT_HeapAvailable(void) { return 0; }
bool ZIGBEE_PLAT_HeapCheckAlloc(uint32_t size) { (void)size; return true; }
unsigned long ZIGBEE_PLAT_HeapUsed(void) { return 0; }
unsigned long ZIGBEE_PLAT_HeapHighWaterMark(void) { return 0; }

/* --- Zigbee: a sleepy end device with a thermostat's clusters (PRINCIPLE.md, The network) ----- */

#define ENDPOINT 1u
#define POLL_MS 7500u      /* the unit asks its parent every 7.5 s */
#define ED_TIMEOUT 8u      /* the parent keeps the unit 60 x 2^8 s, through a change of cells */
#define SYS_MODE_OFF 0x00  /* SystemMode as the ESP Zigbee SDK's ZCL Thermostat lists it */
#define SYS_MODE_COOL 0x03
#define SYS_MODE_HEAT 0x04
#define RUNNING_HEAT 0x0001u
#define RUNNING_COOL 0x0002u
#define INT16_NONE (-0x8000)  /* the ZCL's invalid int16 */
#define UINT16_NONE 0xFFFF

static struct ZigBeeT *zb;
static struct ZbZclClusterT *therm, *therm_ui, *temp, *rh, *timec, *onoff, *power;
static bool joined, joining, dirty;
static bool stopped;    /* the unit left the network: a joining that ends after it is undone */
static bool forget_due; /* the kept copies to erase, from the main loop */
static bool left_told;  /* the network told the unit to leave: the core told from the main loop */
static uint32_t poll_at;
static int32_t held[NET_ITEMS];  /* the core's last report of each item */
static bool held_any[NET_ITEMS];

static enum ZclStatusCodeT written(struct ZbZclClusterT *c, struct ZbZclAttrCbInfoT *i);

#define WRITABLE (ZCL_ATTR_FLAG_WRITABLE | ZCL_ATTR_FLAG_REPORTABLE | ZCL_ATTR_FLAG_CB_WRITE)
#define WRITTEN (ZCL_ATTR_FLAG_WRITABLE | ZCL_ATTR_FLAG_CB_WRITE)  /* written, not reported */
static const struct ZbZclAttrT therm_attrs[] = {
    {ZCL_THERM_SVR_ATTR_OCCUP_COOL_SETPOINT, ZCL_DATATYPE_SIGNED_16BIT, WRITABLE, 0, written,
     {0, 0}, {0, 0}},
    {ZCL_THERM_SVR_ATTR_OCCUP_HEAT_SETPOINT, ZCL_DATATYPE_SIGNED_16BIT, WRITABLE, 0, written,
     {0, 0}, {0, 0}},
    {ZCL_THERM_SVR_ATTR_MIN_HEAT_SETPOINT, ZCL_DATATYPE_SIGNED_16BIT, WRITABLE, 0, written,
     {0, 0}, {0, 0}},
    {ZCL_THERM_SVR_ATTR_MAX_HEAT_SETPOINT, ZCL_DATATYPE_SIGNED_16BIT, WRITABLE, 0, written,
     {0, 0}, {0, 0}},
    {ZCL_THERM_SVR_ATTR_SYSTEM_MODE, ZCL_DATATYPE_ENUMERATION_8BIT, WRITABLE, 0, written, {0, 0},
     {0, 0}},
    {ZCL_THERM_SVR_ATTR_NUM_WEEKLY_TRANSITIONS, ZCL_DATATYPE_UNSIGNED_8BIT, ZCL_ATTR_FLAG_NONE, 0,
     NULL, {0, 0}, {0, 0}},
    {ZCL_THERM_SVR_ATTR_NUM_DAILY_TRANSITIONS, ZCL_DATATYPE_UNSIGNED_8BIT, ZCL_ATTR_FLAG_NONE, 0,
     NULL, {0, 0}, {0, 0}},
    {ZCL_THERM_SVR_ATTR_PROG_OPER_MODE, ZCL_DATATYPE_BITMAP_8BIT, WRITABLE, 0, written, {0, 0},
     {0, 0}},
    /* the raise and the gateway's hold: whether one runs, and its time in minutes */
    {ZCL_THERM_SVR_ATTR_TEMP_SETPOINT_HOLD, ZCL_DATATYPE_ENUMERATION_8BIT, WRITABLE, 0, written,
     {0, 0}, {0, 0}},
    {ZCL_THERM_SVR_ATTR_TEMP_SETPOINT_HOLD_DUR, ZCL_DATATYPE_UNSIGNED_16BIT, WRITABLE, 0, written,
     {0, 0}, {0, 0}},
    {ZCL_THERM_SVR_ATTR_RUNNING_STATE, ZCL_DATATYPE_BITMAP_16BIT, ZCL_ATTR_FLAG_REPORTABLE, 0, NULL,
     {0, 0}, {0, 0}},
    /* the snowflake: its temperature the unoccupied heating setpoint, its mode not occupied */
    {ZCL_THERM_SVR_ATTR_OCCUPANCY, ZCL_DATATYPE_BITMAP_8BIT, ZCL_ATTR_FLAG_NONE, 0, NULL, {0, 0},
     {0, 0}},
    {ZCL_THERM_SVR_ATTR_UNOCCUP_HEAT_SETPOINT, ZCL_DATATYPE_SIGNED_16BIT, WRITTEN, 0, written,
     {0, 0}, {0, 0}},
    {ZCL_THERM_SVR_ATTR_MIN_COOL_SETPOINT, ZCL_DATATYPE_SIGNED_16BIT, WRITTEN, 0, written, {0, 0},
     {0, 0}},
    {ZCL_THERM_SVR_ATTR_MAX_COOL_SETPOINT, ZCL_DATATYPE_SIGNED_16BIT, WRITTEN, 0, written, {0, 0},
     {0, 0}},
    {ZCL_THERM_SVR_ATTR_CONTROL_SEQ_OPER, ZCL_DATATYPE_ENUMERATION_8BIT, ZCL_ATTR_FLAG_NONE, 0,
     NULL, {0, 0}, {0, 0}},
    {ZCL_THERM_SVR_ATTR_START_OF_WEEK, ZCL_DATATYPE_ENUMERATION_8BIT, ZCL_ATTR_FLAG_NONE, 0, NULL,
     {0, 0}, {0, 0}},
};
/* The cells (ZCL revision 6, 3.3.2.2.3 and 3.3.2.2.4): the voltage at rest by 100 mV, the per
 * cent by halves, AA, two of them, and the alarm's state. */
static const struct ZbZclAttrT power_attrs[] = {
    {ZCL_POWER_CONFIG_ATTR_BATTERY_VOLTAGE, ZCL_DATATYPE_UNSIGNED_8BIT, ZCL_ATTR_FLAG_NONE, 0, NULL,
     {0, 0}, {0, 0}},
    {ZCL_POWER_CONFIG_ATTR_BATTERY_PCT, ZCL_DATATYPE_UNSIGNED_8BIT, ZCL_ATTR_FLAG_REPORTABLE, 0,
     NULL, {0, 0}, {0, 0}},
    {ZCL_POWER_CONFIG_ATTR_BATTERY_SIZE, ZCL_DATATYPE_ENUMERATION_8BIT, ZCL_ATTR_FLAG_NONE, 0, NULL,
     {0, 0}, {0, 0}},
    {ZCL_POWER_CONFIG_ATTR_BATTERY_QUANTITY, ZCL_DATATYPE_UNSIGNED_8BIT, ZCL_ATTR_FLAG_NONE, 0,
     NULL, {0, 0}, {0, 0}},
    {ZCL_POWER_CONFIG_ATTR_BATTERY_ALARM_STATE, ZCL_DATATYPE_BITMAP_32BIT,
     ZCL_ATTR_FLAG_REPORTABLE, 0, NULL, {0, 0}, {0, 0}},
};
static const struct ZbZclAttrT ui_attrs[] = {
    {ZCL_THERM_UI_SVR_ATTR_DISPLAY_MODE, ZCL_DATATYPE_ENUMERATION_8BIT, WRITABLE, 0, written,
     {0, 0}, {0, 0}},
    {ZCL_THERM_UI_SVR_ATTR_KEYPAD_LOCKOUT, ZCL_DATATYPE_ENUMERATION_8BIT, WRITABLE, 0, written,
     {0, 0}, {0, 0}},
};
static const struct ZbZclAttrT time_attrs[] = {
    {ZCL_TIME_ATTR_TIME_ZONE, ZCL_DATATYPE_SIGNED_32BIT, WRITABLE, 0, written, {0, 0}, {0, 0}},
};

static void attr(struct ZbZclClusterT *c, uint16_t id, long long v)
{
    if (c)
        (void)ZbZclAttrIntegerWrite(c, id, v);
}

static void on_off(bool on)
{
    if (joined && onoff)
        (void)(on ? ZbZclOnOffClientOnReq(onoff, ZbApsAddrBinding, NULL, NULL)
                  : ZbZclOnOffClientOffReq(onoff, ZbApsAddrBinding, NULL, NULL));
}

/* The core's report into the clusters (PRINCIPLE.md, The network). */
static void apply(net_item_t item, int32_t v)
{
    const bool cooling = held_any[NET_OUTPUT] && held[NET_OUTPUT] == OUTPUT_COOLING;
    switch (item) {
    case NET_ROOM:
        attr(therm, ZCL_THERM_SVR_ATTR_LOCAL_TEMP, v == NET_NONE ? INT16_NONE : v);
        attr(temp, ZCL_TEMP_MEAS_ATTR_MEAS_VAL, v == NET_NONE ? INT16_NONE : v);
        break;
    case NET_HUMIDITY: attr(rh, ZCL_WC_MEAS_ATTR_MEAS_VAL, v == NET_NONE ? UINT16_NONE : v); break;
    case NET_HEATING:
        attr(therm, ZCL_THERM_SVR_ATTR_RUNNING_STATE,
             v ? (cooling ? RUNNING_COOL : RUNNING_HEAT) : 0);
        break;
    case NET_SET:
        attr(therm, cooling ? ZCL_THERM_SVR_ATTR_OCCUP_COOL_SETPOINT
                            : ZCL_THERM_SVR_ATTR_OCCUP_HEAT_SETPOINT, v);
        break;
    case NET_SCHEDULE: attr(therm, ZCL_THERM_SVR_ATTR_PROG_OPER_MODE, v & 1); break;
    case NET_HOLD: attr(therm, ZCL_THERM_SVR_ATTR_TEMP_SETPOINT_HOLD, v & 1); break;
    case NET_HOLD_MIN: attr(therm, ZCL_THERM_SVR_ATTR_TEMP_SETPOINT_HOLD_DUR, v); break;
    case NET_LOWEST:  /* one pair of limits, the heating's and the cooling's alike */
        attr(therm, ZCL_THERM_SVR_ATTR_MIN_HEAT_SETPOINT, v);
        attr(therm, ZCL_THERM_SVR_ATTR_MIN_COOL_SETPOINT, v);
        break;
    case NET_HIGHEST:
        attr(therm, ZCL_THERM_SVR_ATTR_MAX_HEAT_SETPOINT, v);
        attr(therm, ZCL_THERM_SVR_ATTR_MAX_COOL_SETPOINT, v);
        break;
    case NET_SNOWFLAKE: attr(therm, ZCL_THERM_SVR_ATTR_UNOCCUP_HEAT_SETPOINT, v); break;
    case NET_OCCUPIED: attr(therm, ZCL_THERM_SVR_ATTR_OCCUPANCY, v & 1); break;
    case NET_CELLS:  /* the alarm's state: bit 1 from weak down, bit 0 too when empty or bad */
        attr(power, ZCL_POWER_CONFIG_ATTR_BATTERY_ALARM_STATE,
             v >= (int32_t)CELLS_EMPTY ? 3 : v == (int32_t)CELLS_WEAK ? 2 : 0);
        break;
    case NET_CELLS_MV: attr(power, ZCL_POWER_CONFIG_ATTR_BATTERY_VOLTAGE, (v + 50) / 100); break;
    case NET_CELLS_PCT: attr(power, ZCL_POWER_CONFIG_ATTR_BATTERY_PCT, v * 2); break;
    case NET_RIGHTS: attr(therm_ui, ZCL_THERM_UI_SVR_ATTR_KEYPAD_LOCKOUT, v); break;
    case NET_UNITS: attr(therm_ui, ZCL_THERM_UI_SVR_ATTR_DISPLAY_MODE, v); break;
    case NET_ZONE: attr(timec, ZCL_TIME_ATTR_TIME_ZONE, (long long)v * 3600); break;
    case NET_OUTPUT:  /* the thermometer reads Off: its output never switches */
        attr(therm, ZCL_THERM_SVR_ATTR_SYSTEM_MODE,
             v == OUTPUT_HEATING   ? SYS_MODE_HEAT
             : v == OUTPUT_COOLING ? SYS_MODE_COOL
                                   : SYS_MODE_OFF);
        break;
    default: break;
    }
}

void port_report(net_item_t item, int32_t value)
{
    if ((unsigned)item >= NET_ITEMS)
        return;
    const bool was = held_any[item] ? held[item] != 0 : false;
    held[item] = value;
    held_any[item] = true;
    apply(item, value);
    if (item == NET_HEATING && (value != 0) != was)
        on_off(value != 0);  /* to a bound switch, for direct binding */
}

/* A gateway's write: true where the core takes it, so that the stack answers success. */
static bool from_gateway(uint16_t cluster, uint16_t id, int32_t v, int32_t *stored)
{
    const bool cooling = held_any[NET_OUTPUT] && held[NET_OUTPUT] == OUTPUT_COOLING;
    *stored = v;
    if (cluster == ZCL_CLUSTER_HVAC_THERMOSTAT) {
        switch (id) {
        case ZCL_THERM_SVR_ATTR_OCCUP_HEAT_SETPOINT: return !cooling && net_write(NET_SET, v);
        case ZCL_THERM_SVR_ATTR_OCCUP_COOL_SETPOINT: return cooling && net_write(NET_SET, v);
        case ZCL_THERM_SVR_ATTR_MIN_HEAT_SETPOINT:
        case ZCL_THERM_SVR_ATTR_MIN_COOL_SETPOINT: return net_write(NET_LOWEST, v);
        case ZCL_THERM_SVR_ATTR_MAX_HEAT_SETPOINT:
        case ZCL_THERM_SVR_ATTR_MAX_COOL_SETPOINT: return net_write(NET_HIGHEST, v);
        case ZCL_THERM_SVR_ATTR_UNOCCUP_HEAT_SETPOINT: return net_write(NET_SNOWFLAKE, v);
        case ZCL_THERM_SVR_ATTR_SYSTEM_MODE:
            return (v == SYS_MODE_HEAT && net_write(NET_OUTPUT, OUTPUT_HEATING))
                || (v == SYS_MODE_COOL && net_write(NET_OUTPUT, OUTPUT_COOLING));
        case ZCL_THERM_SVR_ATTR_PROG_OPER_MODE:
            *stored = v & 1;  /* bits 1 and 2 not used, read 0 */
            return net_write(NET_SCHEDULE, v & 1);
        case ZCL_THERM_SVR_ATTR_TEMP_SETPOINT_HOLD: return net_write(NET_HOLD, v);
        case ZCL_THERM_SVR_ATTR_TEMP_SETPOINT_HOLD_DUR: return net_write(NET_HOLD_MIN, v);
        default: return false;
        }
    }
    if (cluster == ZCL_CLUSTER_HVAC_THERMOSTAT_UI)
        return net_write(id == ZCL_THERM_UI_SVR_ATTR_DISPLAY_MODE ? NET_UNITS : NET_RIGHTS, v);
    if (cluster == ZCL_CLUSTER_TIME)
        return v % 3600 == 0 && net_write(NET_ZONE, v / 3600);
    return false;
}

static enum ZclStatusCodeT written(struct ZbZclClusterT *c, struct ZbZclAttrCbInfoT *i)
{
    if (i->type != ZCL_ATTR_CB_TYPE_WRITE)
        return ZCL_STATUS_SUCCESS;
    const enum ZclDataTypeT t = i->info->dataType;
    const unsigned n = t == ZCL_DATATYPE_SIGNED_32BIT ? 4u
                     : t == ZCL_DATATYPE_SIGNED_16BIT || t == ZCL_DATATYPE_BITMAP_16BIT
                       || t == ZCL_DATATYPE_UNSIGNED_16BIT ? 2u : 1u;
    if (i->zcl_len < n)
        return ZCL_STATUS_INVALID_VALUE;
    const uint8_t *d = i->zcl_data;
    int32_t v = n == 4u ? (int32_t)((uint32_t)d[0] | (uint32_t)d[1] << 8 | (uint32_t)d[2] << 16
                                    | (uint32_t)d[3] << 24)
              : n == 2u ? (t == ZCL_DATATYPE_SIGNED_16BIT ? (int16_t)(d[0] | d[1] << 8)
                                                          : (int32_t)(d[0] | d[1] << 8))
                        : d[0];
    if (i->src && !(i->write_mode & ZCL_ATTR_WRITE_FLAG_FORCE)) {
        if (i->write_mode & ZCL_ATTR_WRITE_FLAG_TEST)
            return ZCL_STATUS_SUCCESS;
        if (!from_gateway(ZbZclClusterGetClusterId(c), i->info->attributeId, v, &v))
            return ZCL_STATUS_INVALID_VALUE;
    }
    if (i->attr_data) {
        uint8_t *a = i->attr_data;
        for (unsigned k = 0; k < n; k++)
            a[k] = (uint8_t)((uint32_t)v >> (8u * k));
    }
    return ZCL_STATUS_SUCCESS;
}

/* The weekly schedule as Z: a day's transitions, the heating or the cooling setpoint by the
 * output; the ZCL's days from Sunday, the core's from Monday. */
static uint8_t to_core(uint8_t zcl) { return (uint8_t)((zcl >> 1 & 0x3Fu) | (zcl & 1u) << 6); }

static enum ZclStatusCodeT set_weekly(struct ZbZclClusterT *c, void *arg,
                                      struct ZbZclThermWeeklySchedT *req,
                                      struct ZbZclAddrInfoT *src)
{
    (void)c; (void)arg; (void)src;
    const bool heat = req->mode_for_seq & ZCL_THERM_MODE_HEAT_SETPOINT_PRESENT;
    if (req->num_transitions > ZCL_THERM_NUM_TRANSITIONS_MAX
        || !(req->mode_for_seq & (ZCL_THERM_MODE_HEAT_SETPOINT_PRESENT
                                  | ZCL_THERM_MODE_COOL_SETPOINT_PRESENT)))
        return ZCL_STATUS_INVALID_VALUE;
    change_t ch[ZCL_THERM_NUM_TRANSITIONS_MAX];
    for (unsigned k = 0; k < req->num_transitions; k++) {
        ch[k].minute = req->transitions[k].transition_time;
        const struct ZbZclThermTransitionsT *t = &req->transitions[k];
        ch[k].value = heat ? t->heat_set_point : t->cool_set_point;
    }
    return net_schedule(to_core(req->day_of_week_seq), req->num_transitions, ch)
               ? ZCL_STATUS_SUCCESS : ZCL_STATUS_INVALID_VALUE;
}

/* Each day asked answered by itself, its changes ten to a response. */
static enum ZclStatusCodeT get_weekly(struct ZbZclClusterT *c, void *arg,
                                      struct ZbZclThermCliGetWeeklyT *req,
                                      struct ZbZclAddrInfoT *src)
{
    (void)arg;
    const program_t *z = net_z();
    const bool cooling = held_any[NET_OUTPUT] && held[NET_OUTPUT] == OUTPUT_COOLING;
    for (unsigned zd = 0; zd < 7; zd++) {
        if (!(req->days_to_return >> zd & 1u))
            continue;
        const unsigned d = (zd + 6u) % 7u;  /* Sunday is the core's day 6 */
        unsigned k = 0;
        do {
            struct ZbZclThermWeeklySchedT r;
            memset(&r, 0, sizeof r);
            r.day_of_week_seq = (uint8_t)(1u << zd);
            r.mode_for_seq = cooling ? ZCL_THERM_MODE_COOL_SETPOINT_PRESENT
                                     : ZCL_THERM_MODE_HEAT_SETPOINT_PRESENT;
            while (k < PER_DAY && z->day[d][k].minute != CHANGE_NONE
                   && r.num_transitions < ZCL_THERM_NUM_TRANSITIONS_MAX) {
                struct ZbZclThermTransitionsT *t = &r.transitions[r.num_transitions++];
                t->transition_time = z->day[d][k].minute;
                t->heat_set_point = cooling ? 0 : z->day[d][k].value;
                t->cool_set_point = cooling ? z->day[d][k].value : 0;
                k++;
            }
            (void)ZbZclThermServerGetWeeklySchedRsp(c, src, &r);
        } while (k < PER_DAY && z->day[d][k].minute != CHANGE_NONE);
    }
    return ZCL_STATUS_SUCCESS_NO_DEFAULT_RESPONSE;
}

static enum ZclStatusCodeT clear_weekly(struct ZbZclClusterT *c, void *arg,
                                        struct ZbZclAddrInfoT *src)
{
    (void)c; (void)arg; (void)src;
    net_schedule_clear();
    return ZCL_STATUS_SUCCESS;
}

/* Setpoint Raise/Lower (ZCL revision 6, 6.3.2.3.1): the set temperature moved by the amount, in
 * 0.1 C, where the mode names the setpoint in use, 0 heating or 1 cooling, or both, 2; taken as
 * a write of it is, while the gateway's program runs. */
static enum ZclStatusCodeT raise_lower(struct ZbZclClusterT *c, void *arg,
                                       struct ZbZclThermCliSetpointT *req,
                                       struct ZbZclAddrInfoT *src)
{
    (void)c; (void)arg; (void)src;
    const bool cooling = held_any[NET_OUTPUT] && held[NET_OUTPUT] == OUTPUT_COOLING;
    if (!held_any[NET_SET] || req->mode > 2u || (req->mode != 2u && (req->mode == 1u) != cooling))
        return ZCL_STATUS_INVALID_VALUE;
    return net_write(NET_SET, held[NET_SET] + req->amount * 10) ? ZCL_STATUS_SUCCESS
                                                                 : ZCL_STATUS_INVALID_VALUE;
}

static enum ZclStatusCodeT relay_log(struct ZbZclClusterT *c, void *arg, struct ZbZclAddrInfoT *src)
{
    (void)c; (void)arg; (void)src;
    return ZCL_STATUS_UNSUPP_COMMAND;
}

static uint32_t get_time(struct ZbZclClusterT *c, void *arg)
{
    (void)c; (void)arg;
    return port_clock();
}

static void set_time(struct ZbZclClusterT *c, uint32_t t, void *arg)
{
    (void)c; (void)arg;
    (void)net_write(NET_TIME, (int32_t)t);
}

/* The stack's data in the flash, two pages in turn, the newer whole copy counting: a header of
 * its number, length and check, written after the data. ST's example keeps 4 kB at most; the
 * flash writes quad-words, so the data is padded to 16 B. */
#define KEEP_MAX (4096u - 16u)
static uint8_t keep_buf[KEEP_MAX];

struct keep_head {
    uint32_t number, len, crc, spare;
};

static bool kept(unsigned page, struct keep_head *h)
{
    return port_flash_read(REGION_NETWORK, page * 4096u, h, sizeof *h) && h->number != 0xFFFFFFFFu
        && h->len && h->len <= KEEP_MAX
        && port_flash_read(REGION_NETWORK, page * 4096u + 16u, keep_buf, h->len)
        && crc32(0, keep_buf, h->len) == h->crc;
}

static int newest(struct keep_head *h)  /* the page of the newest copy, its data in keep_buf */
{
    struct keep_head a, b;
    const bool ka = kept(0, &a), kb = kept(1, &b) && (!ka || b.number > a.number);
    if (kb) {
        *h = b;
        return 1;
    }
    if (ka && kept(0, &a)) {
        *h = a;
        return 0;
    }
    return -1;
}

static void keep(void)
{
    struct keep_head h;
    const int page = newest(&h);
    const uint32_t number = page < 0 ? 0u : h.number + 1u;
    const unsigned len = ZbPersistGet(zb, keep_buf, KEEP_MAX);
    if (!len || len > KEEP_MAX)
        return;
    const unsigned to = page == 0 ? 1u : 0u, padded = (len + 15u) & ~15u;
    memset(keep_buf + len, 0xFF, padded - len);
    h = (struct keep_head){number, len, crc32(0, keep_buf, len), 0xFFFFFFFFu};
    if (port_flash_erase(REGION_NETWORK, to)
        && port_flash_write(REGION_NETWORK, to * 4096u + 16u, keep_buf, padded)
        && port_flash_write(REGION_NETWORK, to * 4096u, &h, sizeof h))
        dirty = false;
}

void port_network_keep(void)
{
    if (joined && dirty)
        keep();
}

static void persist_changed(struct ZigBeeT *z, void *arg)
{
    (void)z; (void)arg;
    dirty = true;
}

/* Off the network: the kept copies erased, so that no start finds it again. */
static void forget(void)
{
    joined = joining = dirty = false;
    struct keep_head h;
    for (unsigned page = 0; page < 2u; page++)
        if (port_flash_read(REGION_NETWORK, page * 4096u, &h, sizeof h) && h.number != 0xFFFFFFFFu)
            (void)port_flash_erase(REGION_NETWORK, page);
}

static void leave_done(struct ZbNlmeLeaveConfT *conf, void *arg) { (void)conf; (void)arg; }

/* The network's leave, as the gateway sends it when the unit is removed there: Zigbee's
 * NLME-LEAVE.indication names no address where the device itself is the one removed; the unit's
 * own address is taken the same, which of the two ST's stack gives **not read**. A leave that
 * asks for a rejoin keeps the network. Only noted here, inside the stack's call. */
static enum zb_msg_filter_rc leave_seen(struct ZigBeeT *z, uint32_t id, void *msg, void *arg)
{
    const struct ZbNlmeLeaveIndT *i = msg;
    (void)arg;
    if (id == ZB_MSG_FILTER_LEAVE_IND && !i->rejoin
        && (i->deviceAddr == 0u || i->deviceAddr == ZbExtendedAddress(z)))
        left_told = true;
    return ZB_MSG_CONTINUE;
}

static void started(enum ZbStatusCodeT status, void *arg)
{
    (void)arg;
    joining = false;
    joined = status == ZB_STATUS_SUCCESS;
    if (joined && stopped) {  /* left meanwhile: off it again */
        const enum ZbStatusCodeT asked = ZbLeaveReq(zb, leave_done, NULL);
        (void)asked;
        joined = false;
        return;
    }
    if (joined) {
        poll_at = port_ms() + POLL_MS;
        dirty = true;
        keep();  /* at once: the unit rejoins after a change of cells without pairing */
        for (unsigned k = 0; k < NET_ITEMS; k++)
            if (held_any[k])
                apply((net_item_t)k, held[k]);
    }
}

/* The gateway's Identify: the display blinks for IdentifyTime, and stops where the stack stops it
 * (ui_identify). */
static void identify(struct ZbZclClusterT *cluster, enum ZbZclIdentifyServerStateT state, void *arg)
{
    enum ZclDataTypeT type;
    enum ZclStatusCodeT status;
    (void)arg;
    const long long t = state == ZCL_IDENTIFY_START
                      ? ZbZclAttrIntegerRead(cluster, ZCL_IDENTIFY_ATTR_TIME, &type, &status) : 0;
    (void)net_write(NET_IDENTIFY, t > 0 && t <= UINT16_MAX ? (int32_t)t : 0);
}

static const struct zcl_identify_server_callbacks_t identify_cb = {identify, NULL};

static struct ZbZclClusterT *with(struct ZbZclClusterT *c)
{
    if (c)
        (void)ZbZclClusterEndpointRegister(c);
    return c;
}

static void text(uint16_t id, const char *s)  /* a ZCL character string: its length first */
{
    uint8_t b[16];
    const unsigned n = (unsigned)strlen(s);
    b[0] = (uint8_t)n;
    memcpy(&b[1], s, n);
    (void)ZbZclBasicWriteDirect(zb, id, b, n + 1u);
}

/* As ST's APP_ZIGBEE_ApplicationInit: the stack's own start, then the stack with the MAC's own
 * address (ZbInit's 0), the endpoint and its clusters. */
static bool zigbee_start(void)
{
    APP_ZIGBEE_Init();
    if (!(zb = ZbInit(0, NULL, NULL)))
        return false;
    struct ZbApsmeAddEndpointReqT req;
    struct ZbApsmeAddEndpointConfT conf;
    memset(&req, 0, sizeof req);
    req.profileId = ZCL_PROFILE_HOME_AUTOMATION;
    req.deviceId = ZCL_DEVICE_THERMOSTAT;
    req.endpoint = ENDPOINT;
    ZbZclAddEndpoint(zb, &req, &conf);
    if (conf.status != ZB_STATUS_SUCCESS)
        return false;
    text(ZCL_BASIC_ATTR_MFR_NAME, "Project-NIC");
    text(ZCL_BASIC_ATTR_MODEL_NAME, "NIC-Agni");
    static const uint8_t battery = ZCL_BASIC_POWER_BATTERY;
    (void)ZbZclBasicWriteDirect(zb, ZCL_BASIC_ATTR_POWER_SOURCE, &battery, 1u);

    static struct ZbZclThermServerCallbacksT therm_cb = {raise_lower, set_weekly, get_weekly,
                                                        clear_weekly, relay_log};
    static struct ZbZclTimeServerCallbacks time_cb = {get_time, set_time};
    therm = with(ZbZclThermServerAlloc(zb, ENDPOINT, &therm_cb, NULL));
    therm_ui = with(ZbZclThermUiServerAlloc(zb, ENDPOINT));
    timec = with(ZbZclTimeServerAlloc(zb, ENDPOINT, &time_cb, NULL));
    /* the sensor's range, −40 to 125 °C and 0 to 100 % (Sensirion SHT4x V7.3) */
    temp = with(ZbZclTempMeasServerAlloc(zb, ENDPOINT, -4000, 12500, 0));
    rh = with(ZbZclWaterContentMeasServerAlloc(zb, ENDPOINT, ZCL_CLUSTER_MEAS_HUMIDITY, 0, 10000));
    power = with(ZbZclPowerConfigServerAlloc(zb, ENDPOINT));
    (void)with(ZbZclIdentifyServerAlloc(zb, ENDPOINT, &identify_cb, NULL));
    onoff = with(ZbZclOnOffClientAlloc(zb, ENDPOINT));
    if (!therm || !therm_ui || !timec)
        return false;
    (void)ZbZclAttrAppendList(therm, therm_attrs, ZCL_ATTR_LIST_LEN(therm_attrs));
    (void)ZbZclAttrAppendList(therm_ui, ui_attrs, ZCL_ATTR_LIST_LEN(ui_attrs));
    (void)ZbZclAttrAppendList(timec, time_attrs, ZCL_ATTR_LIST_LEN(time_attrs));
    if (power)
        (void)ZbZclAttrAppendList(power, power_attrs, ZCL_ATTR_LIST_LEN(power_attrs));
    attr(power, ZCL_POWER_CONFIG_ATTR_BATTERY_SIZE, ZCL_POWER_CONFIG_BATTERY_SIZE_AA);
    attr(power, ZCL_POWER_CONFIG_ATTR_BATTERY_QUANTITY, 2);
    /* heating and cooling both, the output choosing; the week from Monday */
    attr(therm, ZCL_THERM_SVR_ATTR_CONTROL_SEQ_OPER, ZCL_THERM_CONTROL_OPERCOOL_HEAT);
    attr(therm, ZCL_THERM_SVR_ATTR_START_OF_WEEK, 1);
    attr(therm, ZCL_THERM_SVR_ATTR_NUM_DAILY_TRANSITIONS, PER_DAY);
    attr(therm, ZCL_THERM_SVR_ATTR_NUM_WEEKLY_TRANSITIONS, 254);  /* PRINCIPLE.md, The counts */
    for (unsigned k = 0; k < NET_ITEMS; k++)
        if (held_any[k])
            apply((net_item_t)k, held[k]);

    (void)ZbPersistNotifyRegister(zb, persist_changed, NULL);
    (void)ZbMsgFilterRegister(zb, ZB_MSG_FILTER_LEAVE_IND, ZB_MSG_DEFAULT_PRIO, leave_seen, NULL);
    struct keep_head h;
    if (newest(&h) < 0)
        return true;
    if (agni_settings()[S_NETWORK] != NETWORK_ZIGBEE || stopped) {
        forget_due = true;  /* a network kept that the settings no longer name */
        return true;
    }
    joining = true;
    if (ZbStartupPersist(zb, keep_buf, h.len, NULL, started, NULL) != ZB_STATUS_SUCCESS)
        joining = false;
    return true;
}

bool port_network_joined(void) { return joined; }

/* Zigbee joins with its default link key (PRINCIPLE.md): no setup code. */
bool port_network_code(const char **qr, const char **manual)
{
    (void)qr;
    (void)manual;
    return false;
}

/* The menu's joining: any channel, the Home Automation link key, an end device asleep between its
 * polls, on cells (the capability's bits, ST's zigbee.h). */
void port_network_join(void)
{
    if (!ready || !zb || joining)
        return;
    struct ZbStartupT cfg;
    ZbStartupConfigGetProDefaults(&cfg);
    cfg.startupControl = ZbStartTypeJoin;
    memcpy(cfg.security.preconfiguredLinkKey, sec_key_ha, ZB_SEC_KEYSIZE);
    cfg.channelList.count = 1;
    cfg.channelList.list[0].page = 0;
    cfg.channelList.list[0].channelMask = WPAN_CHANNELMASK_2400MHZ;
    cfg.capability &= (uint8_t)~(MCP_ASSOC_CAP_RXONIDLE | MCP_ASSOC_CAP_DEV_TYPE
                                 | MCP_ASSOC_CAP_ALT_COORD | MCP_ASSOC_CAP_PWR_SRC);
    cfg.endDeviceTimeout = ED_TIMEOUT;
    joined = false;
    stopped = false;
    joining = ZbStartup(zb, &cfg, started, NULL) == ZB_STATUS_SUCCESS;
}

/* The unit leaves: the network told where the unit is on it, the leave's answer not waited for,
 * and the kept copies erased. Before the radio is started, as at a factory reset with the front
 * off (port.c, reset_asleep), the erase alone: the network is not told. */
void port_network_leave(void)
{
    stopped = true;
    if (ready && zb && joined) {
        const enum ZbStatusCodeT asked = ZbLeaveReq(zb, leave_done, NULL);
        (void)asked;
    }
    forget();
}

static void polled(struct ZbNlmeSyncConfT *conf, void *arg) { (void)conf; (void)arg; }

/* --- the port's calls ---------------------------------------------------------------------- */

/* As ST's MX_APPE_Init: the generator, then Bluetooth, the link layer's MAC, then Zigbee. The
 * radio's sleep timer on the LSE and its interrupt at ST's priority (stm32wbaxx_hal_msp.c). */
void radio_start(void)
{
    for (unsigned k = 0; k < NET_ITEMS; k++)
        held[k] = NET_NONE;
    memset(lpm_max, UTIL_LPM_MAX_MODE, sizeof lpm_max);
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;  /* the cycle counter for the flash's windows */
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    LL_RCC_RADIO_SetSleepTimerClockSource(LL_RCC_RADIOSLEEPSOURCE_LSE);
    LL_RCC_SetRNGClockSource(LL_RCC_RNG_CLKSOURCE_HSI);
    NVIC_SetPriority(RADIO_IRQn, RADIO_INTR_PRIO_LOW);
    NVIC_EnableIRQ(RADIO_IRQn);
    UTIL_SEQ_Init();
    UTIL_SEQ_RegTask(1u << CFG_TASK_HW_RNG, UTIL_SEQ_RFU, rng_task);
    HW_RNG_SetPoolThreshold(CFG_HW_RNG_POOL_THRESHOLD);
    HW_RNG_Start();
    const bool ble = ble_start();
    ll_sys_mac_cntrl_init();
    const bool zigbee = zigbee_start();
    ready = ble || zigbee;
    if (ready && window)
        advertise(true);
}

void radio_poll(void)
{
    timers_due();
    UTIL_SEQ_Run(UTIL_SEQ_DEFAULT);
    listen_due();
    if (forget_due) {
        forget_due = false;
        forget();
    }
    if (left_told) {
        left_told = false;
        forget();
        net_left();
    }
    if (joined && (int32_t)(port_ms() - poll_at) >= 0) {
        poll_at += POLL_MS;
        if ((int32_t)(port_ms() - poll_at) >= 0)
            poll_at = port_ms() + POLL_MS;  /* a long stop */
        struct ZbNlmeSyncReqT r = {.track = false};
        const enum ZbStatusCodeT asked = ZbNlmeSyncReq(zb, &r, polled, NULL);
        (void)asked;
        UTIL_SEQ_Run(UTIL_SEQ_DEFAULT);
    }
}

uint32_t radio_due(uint32_t now)
{
    const uint32_t poll = joined ? ((int32_t)(poll_at - now) > 0 ? poll_at - now : 0u)
                                 : UINT32_MAX;
    const uint32_t t = timers_next(now), listen = listen_left(now);
    return listen < t && listen < poll ? listen : t < poll ? t : poll;
}

/* Before Standby, where the main loop would not stop it: a listener's advertisement still going
 * is waited out, the link layer's tasks run meanwhile, and stopped. */
void radio_listen_end(void)
{
    while (listening)
        radio_poll();
}

/* A task of the sequencer waiting, or the link layer wanting the processor running. */
bool radio_busy(void)
{
    for (unsigned k = 0; k < CFG_TASK_NBR; k++)
        if (UTIL_SEQ_IsSchedulableTask(1u << k))
            return true;
    return UTIL_LPM_GetMaxMode() == UTIL_LPM_IDLE_MODE;
}

/* A carrier on Bluetooth's channel 19 (2440 MHz), outside a window; whether the link layer gives
 * it while Zigbee holds the radio is open. */
void radio_tone(bool on)
{
    if (!ready || link != NO_LINK || advertising || listening)
        return;
    (void)(on ? aci_hal_tone_start(19, 0) : aci_hal_tone_stop());
}
