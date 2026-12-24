/* The BM20E's window for the phone (FRAMES.md) over Bluetooth, the same in both programs, on
 * Zephyr's host and Nordic's SoftDevice Controller, or on the USB cable while it is in (usb.c);
 * and the core, one thread's at a time. The advertising is each program's own (radio_advertise):
 * Zephyr's on Zigbee's, Matter's arbiter on Thread's, as Matter's own advertising goes through it.
 * The host's events are queued for the main loop. */

#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>

#include "../port.h"
#include "../../core/frames.h"
#include "radio.h"
#include "usb.h"

/* --- the core, one thread's at a time -------------------------------------------------------- */

static K_MUTEX_DEFINE(core);

void radio_core(bool held)
{
    if (held)
        (void)k_mutex_lock(&core, K_FOREVER);
    else
        (void)k_mutex_unlock(&core);
}

/* --- Bluetooth: the phone's window (FRAMES.md) ---------------------------------------------- */

/* The unit's own service and its two characteristics, d6f3000x-7393-4a87-a84a-d79b32975f20:
 * 1 the service, 2 written to the unit, 3 notified from it. */
#define AGNI_UUID(x) \
    BT_UUID_128_ENCODE(0xd6f30000u + (x), 0x7393, 0x4a87, 0xa84a, 0xd79b32975f20ull)
#define FRAME_MAX 20u
#define IN_FLIGHT 2u    /* notifications given and not yet sent: a bound of the port's own, below
                         * the host's buffers, so that a notification never waits for one */

static const struct bt_uuid_128 svc_uuid = BT_UUID_INIT_128(AGNI_UUID(1));
static const struct bt_uuid_128 to_uuid = BT_UUID_INIT_128(AGNI_UUID(2));
static const struct bt_uuid_128 from_uuid = BT_UUID_INIT_128(AGNI_UUID(3));

/* The host's events that the window takes, kept for the main loop: the host's thread waits while
 * the queue is full. */
enum { EV_CONNECT, EV_DISCONNECT, EV_WRITE };
struct event {
    struct bt_conn *conn;
    uint8_t kind, len;
    uint8_t data[FRAME_MAX];
};
K_MSGQ_DEFINE(events, sizeof(struct event), 8, 4);

static struct bt_conn *link, *guest;  /* the page's, and a phone that has written nothing yet: the
                                       * main loop's alone */
static bool ready, window, tx_full;  /* ready: Bluetooth's host up */
static atomic_t in_flight, freed;

static void queue(uint8_t kind, struct bt_conn *conn, const void *data, uint16_t len)
{
    struct event e = {.conn = conn, .kind = kind, .len = (uint8_t)len};
    if (len)
        memcpy(e.data, data, len);
    (void)k_msgq_put(&events, &e, K_FOREVER);
    port_kick();
}

static ssize_t from_phone(struct bt_conn *conn, const struct bt_gatt_attr *attr, const void *buf,
                          uint16_t len, uint16_t offset, uint8_t flags)
{
    (void)attr;
    (void)flags;
    if (offset || len > FRAME_MAX)
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
    queue(EV_WRITE, bt_conn_ref(conn), buf, len);
    return len;
}

BT_GATT_SERVICE_DEFINE(agni_svc,
    BT_GATT_PRIMARY_SERVICE(&svc_uuid.uuid),
    BT_GATT_CHARACTERISTIC(&to_uuid.uuid, BT_GATT_CHRC_WRITE | BT_GATT_CHRC_WRITE_WITHOUT_RESP,
                           BT_GATT_PERM_WRITE, NULL, from_phone, NULL),
    BT_GATT_CHARACTERISTIC(&from_uuid.uuid, BT_GATT_CHRC_NOTIFY, BT_GATT_PERM_NONE, NULL, NULL,
                           NULL),
    BT_GATT_CCC(NULL, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE));
#define FROM_UNIT (&agni_svc.attrs[4])  /* the third characteristic's value */

/* The page's link is the one that writes to the unit first. A phone that writes nothing is let go
 * with the window, as it would draw from the cells and hold the one link for as long as it likes;
 * Matter's own links, which come beside the page's while Matter joins, are left alone. */
static void connected(struct bt_conn *conn, uint8_t err)
{
    if (err == 0 && !radio_own_links())
        queue(EV_CONNECT, bt_conn_ref(conn), NULL, 0);
}

static void disconnected(struct bt_conn *conn, uint8_t reason)
{
    (void)reason;
    queue(EV_DISCONNECT, conn, NULL, 0);
}

/* The last reference to a link let go: only now can the host advertise for the next one
 * (Zephyr's bt_conn_cb). */
static void recycled(void)
{
    atomic_set(&freed, 1);
    port_kick();
}

BT_CONN_CB_DEFINE(conn_callbacks) = {
    .connected = connected,
    .disconnected = disconnected,
    .recycled = recycled,
};

/* The name Agni and the service in the advertising; the address is the identity Zephyr takes from
 * the processor's FICR, a static random address. */
static const struct bt_data ad[] = {
    BT_DATA_BYTES(BT_DATA_FLAGS, BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR),
    BT_DATA(BT_DATA_NAME_COMPLETE, "Agni", 4),
    BT_DATA_BYTES(BT_DATA_UUID128_ALL, AGNI_UUID(1)),
};

static void advertise(bool on) { radio_advertise(on && !link, ad, ARRAY_SIZE(ad)); }

static void sent(struct bt_conn *conn, void *user_data)
{
    (void)conn;
    (void)user_data;
    atomic_dec(&in_flight);
    port_kick();
}

void window_start(void)
{
    ready = true;
    if (window)
        advertise(true);
}

void window_events(void)
{
    struct event e;
    while (k_msgq_get(&events, &e, K_NO_WAIT) == 0) {
        switch (e.kind) {
        case EV_CONNECT:
            if (window && !link && !guest) {
                guest = e.conn;  /* its reference kept */
            } else {  /* come as the window ended, or a second one */
                (void)bt_conn_disconnect(e.conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
                bt_conn_unref(e.conn);
            }
            break;
        case EV_DISCONNECT:
            if (e.conn == guest) {
                bt_conn_unref(guest);
                guest = NULL;
            } else if (e.conn == link) {
                bt_conn_unref(link);
                link = NULL;
                tx_full = false;
                frames_closed();
            }
            break;
        default:
            if (!link && window) {
                link = e.conn;  /* one link at a time, its reference kept */
                if (guest == link) {
                    bt_conn_unref(guest);
                    guest = NULL;
                }
                advertise(false);
            } else
                bt_conn_unref(e.conn);
            if (e.conn == link)
                frames_received(e.data, e.len);
            break;
        }
    }
    if (atomic_clear(&freed) && window)
        advertise(true);  /* the link ended the advertising */
    if (tx_full && atomic_get(&in_flight) < (atomic_val_t)IN_FLIGHT) {
        tx_full = false;
        frames_ready();
    }
}

void port_window(bool open)
{
    window = open;
    if (!ready)
        return;
    radio_listener(NULL, 0);  /* the host refuses a second start */
    advertise(open);
    if (!open && link)
        (void)bt_conn_disconnect(link, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
    if (!open && guest)
        (void)bt_conn_disconnect(guest, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
}

/* A Bluetooth listener's advertisement, left out while the window is open. */
void port_advertise(const uint8_t *ad, unsigned n)
{
    if (ready && !window && !link)
        radio_listener(ad, n);
}

bool port_frame(const uint8_t *frame, unsigned n)
{
    if (port_cable())
        return usb_frame(frame, n);
    if (!ready || !link || n > FRAME_MAX)
        return true;  /* no page to take it: the window ends by frames_closed() */
    if (atomic_get(&in_flight) >= (atomic_val_t)IN_FLIGHT) {
        tx_full = true;
        return false;
    }
    struct bt_gatt_notify_params p = {.attr = FROM_UNIT, .data = frame, .len = (uint16_t)n,
                                      .func = sent};
    atomic_inc(&in_flight);
    if (bt_gatt_notify_cb(link, &p) != 0)
        atomic_dec(&in_flight);  /* not taken: the page not listening, or the link going */
    return true;
}
