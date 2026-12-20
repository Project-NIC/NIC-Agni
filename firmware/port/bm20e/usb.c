/* The BM20E's USB cable: Zephyr's device stack (subsys/usb/device_next) with one CDC ACM port, as
 * the SDK's samples set it up (samples/subsys/usb/common/sample_usbd_init.c,
 * samples/subsys/usb/cdc_acm), the same in both programs. The driver waits for VBUS before it
 * enables the device, so it is enabled on the stack's message of VBUS alone and disabled on its
 * removal. The numbers, the names and the serial number, the processor's own from HWINFO, are
 * MCUboot's (sysbuild/mcuboot.conf), so that the browser knows the loader as the same device. The
 * phone's frames go on the port as SLIP sends them (RFC 1055; FRAMES.md, Over the cable). */

#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/ring_buffer.h>
#include <zephyr/usb/usbd.h>

#include "../../core/frames.h"
#include "radio.h"
#include "usb.h"

/* --- the device ------------------------------------------------------------------------------ */

USBD_DEVICE_DEFINE(agni_usbd, DEVICE_DT_GET(DT_NODELABEL(zephyr_udc0)), 0x1915, 0x8523);
USBD_DESC_LANG_DEFINE(agni_lang);
USBD_DESC_MANUFACTURER_DEFINE(agni_mfr, "NIC");
USBD_DESC_PRODUCT_DEFINE(agni_product, "Agni");
USBD_DESC_SERIAL_NUMBER_DEFINE(agni_sn);
USBD_DESC_CONFIG_DEFINE(agni_cfg_desc, "Agni");
/* Powered from the bus, 250 mA named in units of 2 mA, as MCUboot names them
 * (Kconfig.serial_recovery, BOOT_SERIAL_CDC_ACM_MAX_POWER). */
USBD_CONFIGURATION_DEFINE(agni_fs_config, 0, 125, &agni_cfg_desc);
USBD_CONFIGURATION_DEFINE(agni_hs_config, 0, 125, &agni_cfg_desc);

static atomic_t vbus;
static bool enabled;  /* the stack's messages' alone */
static K_SEM_DEFINE(told, 0, 1);

static void message(struct usbd_context *const ctx, const struct usbd_msg *msg)
{
    ARG_UNUSED(ctx);
    if (msg->type == USBD_MSG_VBUS_READY) {
        if (!enabled && usbd_enable(&agni_usbd) == 0)
            enabled = true;
        atomic_set(&vbus, 1);
    } else if (msg->type == USBD_MSG_VBUS_REMOVED) {
        if (enabled && usbd_disable(&agni_usbd) == 0)
            enabled = false;
        atomic_set(&vbus, 0);
    } else
        return;
    k_sem_give(&told);
    port_kick();
}

static int add_config(enum usbd_speed speed, struct usbd_config_node *cfg)
{
    const int rc = usbd_add_configuration(&agni_usbd, speed, cfg);
    if (rc)
        return rc;
    /* CDC ACM's interface association: the device's class triple says so, as the SDK's sample
     * sets it, which Windows needs to bind it */
    usbd_device_set_code_triple(&agni_usbd, speed, USB_BCC_MISCELLANEOUS, 0x02, 0x01);
    return usbd_register_all_classes(&agni_usbd, speed, 1, NULL);
}

#define CDC DEVICE_DT_GET(DT_NODELABEL(cdc_acm_uart))
static void on_cdc(const struct device *dev, void *user_data);

void usb_start(void)
{
    if (usbd_add_descriptor(&agni_usbd, &agni_lang) || usbd_add_descriptor(&agni_usbd, &agni_mfr)
        || usbd_add_descriptor(&agni_usbd, &agni_product)
        || usbd_add_descriptor(&agni_usbd, &agni_sn) || add_config(USBD_SPEED_FS, &agni_fs_config)
        || (usbd_caps_speed(&agni_usbd) == USBD_SPEED_HS
            && add_config(USBD_SPEED_HS, &agni_hs_config)))
        return;  /* no cable then: the unit runs on without it */
    usbd_msg_register_cb(&agni_usbd, message);
    (void)uart_irq_callback_set(CDC, on_cdc);
    uart_irq_rx_enable(CDC);
    (void)usbd_init(&agni_usbd);  /* the driver finds VBUS, the stack says so: enabled then */
}

bool usb_wait(uint32_t ms)
{
    if (!atomic_get(&vbus))
        (void)k_sem_take(&told, K_MSEC(ms));
    return atomic_get(&vbus) != 0;
}

bool usb_cable(void) { return atomic_get(&vbus) != 0; }

/* --- the frames on the port, as SLIP sends them ---------------------------------------------- */

#define END 0xC0u
#define ESC 0xDBu
#define ESC_END 0xDCu
#define ESC_ESC 0xDDu

struct frame {
    uint8_t len;
    uint8_t data[FRAME_SIZE];
};
K_MSGQ_DEFINE(received, sizeof(struct frame), 8, 1);  /* for the main loop */
RING_BUF_DECLARE(tx, 256);  /* the main loop puts, the port's callback takes */
static atomic_t tx_full;    /* a frame refused for want of room: frames_ready() once there is */

static struct frame in;     /* the frame being taken, the port's callback's alone */
static bool escaped, spoilt;

static void take(uint8_t b)
{
    if (b == END) {  /* a frame of 3 to 20 B ends; anything else is dropped */
        if (!spoilt && !escaped && in.len >= 3)
            (void)k_msgq_put(&received, &in, K_NO_WAIT);
        in.len = 0;
        escaped = spoilt = false;
    } else if (b == ESC)
        escaped = true;
    else {
        if (escaped)
            b = b == ESC_END ? END : b == ESC_ESC ? ESC : b;
        escaped = false;
        if (in.len < FRAME_SIZE)
            in.data[in.len++] = b;
        else
            spoilt = true;
    }
}

/* The CDC ACM class calls it from a work item, never from an interrupt (usbd_cdc_acm.c). */
static void on_cdc(const struct device *dev, void *user_data)
{
    ARG_UNUSED(user_data);
    bool kick = false;
    while (uart_irq_update(dev) && uart_irq_is_pending(dev)) {
        if (uart_irq_rx_ready(dev)) {
            uint8_t buf[64];
            const int n = uart_fifo_read(dev, buf, sizeof buf);
            for (int k = 0; k < n; k++)
                take(buf[k]);
            kick = kick || n > 0;
        }
        if (uart_irq_tx_ready(dev)) {
            uint8_t *p;
            const uint32_t n = ring_buf_get_claim(&tx, &p, 64);
            const int sent = n ? uart_fifo_fill(dev, p, (int)n) : 0;
            (void)ring_buf_get_finish(&tx, sent > 0 ? (uint32_t)sent : 0u);
            if (!n)
                uart_irq_tx_disable(dev);
            kick = kick || sent > 0;
        }
    }
    if (kick)
        port_kick();
}

void usb_events(void)
{
    struct frame f;
    while (k_msgq_get(&received, &f, K_NO_WAIT) == 0)
        frames_received(f.data, f.len);
    if (atomic_get(&tx_full) && ring_buf_space_get(&tx) >= 2u + 2u * FRAME_SIZE) {
        atomic_set(&tx_full, 0);
        frames_ready();
    }
}

bool usb_frame(const uint8_t *frame, unsigned n)
{
    uint8_t out[2u + 2u * FRAME_SIZE];
    unsigned k = 0;
    if (n > FRAME_SIZE)
        return true;
    out[k++] = END;
    for (unsigned i = 0; i < n; i++) {
        if (frame[i] == END || frame[i] == ESC) {
            out[k++] = ESC;
            out[k++] = frame[i] == END ? ESC_END : ESC_ESC;
        } else
            out[k++] = frame[i];
    }
    out[k++] = END;
    if (ring_buf_space_get(&tx) < k) {
        atomic_set(&tx_full, 1);
        return false;
    }
    (void)ring_buf_put(&tx, out, k);
    uart_irq_tx_enable(CDC);
    return true;
}
