/* The radio of the BM20E's Thread program: Matter over a sleepy Thread device, commissioned over
 * Bluetooth, on the nRF Connect SDK v3.4.2 and its Matter SDK, as Nordic's Matter thermostat and
 * temperature sensor run on the nRF54LM20 DK (samples/matter: thermostat, temperature_sensor);
 * beside it the phone's window (window.c), whose advertising goes through Matter's arbiter, as
 * Nordic's DFU over SMP sets its own beside Matter's (samples/matter/common/src/dfu/smp).
 *
 * Built, not run (BM20E.md, The radio): the data model (agni.zap) is Nordic's thermostat's with the
 * thermostat's user interface, and a humidity sensor on endpoint 2, as Nordic's weather station
 * has it, and the root's Time Synchronization with the time zone, as Matter's light switch has it;
 * to the thermostat added its running state, and the setpoint's hold and its duration, which carry
 * the function button's raise and the gateway's hold as Zigbee's program carries them (radio.c);
 * the arbiter's cancelling is not in Nordic's samples. The schedule T is not filled over Matter:
 * Matter's SDK keeps neither of the thermostat's schedules, and no gateway is known to send one
 * (BM20E.md). Identify blinks the display, on both endpoints; the setup code, made from the
 * factory data, is shown at the menu's joining (ui.c). On or Off goes to the bound devices whenever
 * the output switches, as Zigbee's program sends it, by the Matter SDK's binding manager as
 * Nordic's light switch sends its own (samples/matter/light_switch, common/src/binding).
 *
 * The stacks run in Zephyr's threads of their own. The attributes are written in Matter's thread
 * alone, the core's reports handed to it by ScheduleWork(); a gateway's write is checked by the
 * core in Matter's thread, which takes the core from the main loop for it (radio_core), and is set
 * back where the core refuses it. The main loop never waits for Matter's lock while it holds the
 * core. Matter keeps its own data in its partitions (boards/), so the port keeps none of it. */

#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/bluetooth/bluetooth.h>

#include "app/matter_event_handler.h"
#include "app/matter_init.h"

#include <app-common/zap-generated/attributes/Accessors.h>
#include <app-common/zap-generated/ids/Attributes.h>
#include <app-common/zap-generated/ids/Clusters.h>
#include <app/ConcreteAttributePath.h>
#include <app/DefaultTimerDelegate.h>
#include <app/clusters/bindings/BindingManager.h>
#include <app/clusters/bindings/binding-table.h>
#include <app/clusters/identify-server/IdentifyCluster.h>
#include <app/clusters/time-synchronization-server/DefaultTimeSyncDelegate.h>
#include <app/clusters/time-synchronization-server/time-synchronization-cluster.h>
#include <app/server/Server.h>
#include <app/server-cluster/ServerClusterInterfaceRegistry.h>
#include <controller/InvokeInteraction.h>
#include <data-model-providers/codegen/CodegenDataModelProvider.h>
#include <platform/CHIPDeviceLayer.h>
#include <platform/Zephyr/BLEAdvertisingArbiter.h>
#include <setup_payload/OnboardingCodesUtil.h>

extern "C" {
#include "../port.h"
#include "../../core/net.h"
#include "../../core/settings.h"
}
#include "radio.h"

using namespace chip;
using namespace chip::app::Clusters;
using namespace chip::DeviceLayer;

namespace
{

constexpr EndpointId kThermostat = 1;  /* the thermostat, as in Nordic's */
constexpr EndpointId kHumidity = 2;    /* a humidity sensor, as in Nordic's weather station */

int32_t held[NET_ITEMS];    /* the core's last reports */
bool held_any[NET_ITEMS];
atomic_t pending;           /* the items reported and not yet in the attributes */
atomic_t apply_queued;
atomic_t up;                /* Matter's server started */
bool own;                   /* Matter's thread writing the core's values: not a gateway's write */
volatile bool commissioned; /* a fabric kept: the unit on its network */
volatile bool provisioned;  /* Thread's network kept, with a fabric or without */
volatile bool known;        /* both read once, after Matter's start */
volatile bool leaving;      /* Matter's factory reset asked: it ends with a restart */
volatile bool joining;      /* the menu's joining asked since the start */
volatile bool left_told;    /* the last fabric removed by the app: the core told by the loop */
uint32_t leave_until;
constexpr uint32_t kKnownMs = 5000;   /* Matter's start and its reset waited for no longer: the */
constexpr uint32_t kLeaveMs = 10000;  /* port's own bounds */

bool cooling() { return held_any[NET_OUTPUT] && held[NET_OUTPUT] == OUTPUT_COOLING; }

/* --- the core's reports into the attributes, in Matter's thread ------------------------------- */

void apply(net_item_t item, int32_t v)
{
    namespace T = Thermostat::Attributes;
    namespace U = ThermostatUserInterfaceConfiguration::Attributes;

    switch (item) {
    case NET_ROOM:
        if (v == NET_NONE)
            (void)T::LocalTemperature::SetNull(kThermostat);
        else
            (void)T::LocalTemperature::Set(kThermostat, static_cast<int16_t>(v));
        break;
    case NET_HUMIDITY:
        if (v == NET_NONE)
            (void)RelativeHumidityMeasurement::Attributes::MeasuredValue::SetNull(kHumidity);
        else
            (void)RelativeHumidityMeasurement::Attributes::MeasuredValue::Set(
                kHumidity, static_cast<uint16_t>(v));
        break;
    case NET_HEATING: {
        BitMask<Thermostat::RelayStateBitmap> state;
        if (v)
            state.Set(cooling() ? Thermostat::RelayStateBitmap::kCool
                                : Thermostat::RelayStateBitmap::kHeat);
        (void)T::ThermostatRunningState::Set(kThermostat, state);
        break;
    }
    case NET_SET:
        if (cooling())
            (void)T::OccupiedCoolingSetpoint::Set(kThermostat, static_cast<int16_t>(v));
        else
            (void)T::OccupiedHeatingSetpoint::Set(kThermostat, static_cast<int16_t>(v));
        break;
    case NET_HOLD: {  /* a raise or a hold running */
        using H = Thermostat::TemperatureSetpointHoldEnum;
        (void)T::TemperatureSetpointHold::Set(kThermostat,
                                              v ? H::kSetpointHoldOn : H::kSetpointHoldOff);
        break;
    }
    case NET_HOLD_MIN:
        (void)T::TemperatureSetpointHoldDuration::Set(kThermostat, static_cast<uint16_t>(v));
        break;
    case NET_LOWEST:
        (void)T::MinHeatSetpointLimit::Set(kThermostat, static_cast<int16_t>(v));
        break;
    case NET_HIGHEST:
        (void)T::MaxHeatSetpointLimit::Set(kThermostat, static_cast<int16_t>(v));
        break;
    case NET_RIGHTS:
        (void)U::KeypadLockout::Set(
            kThermostat, static_cast<ThermostatUserInterfaceConfiguration::KeypadLockoutEnum>(v));
        break;
    case NET_UNITS:
        (void)U::TemperatureDisplayMode::Set(
            kThermostat,
            static_cast<ThermostatUserInterfaceConfiguration::TemperatureDisplayModeEnum>(v));
        break;
    case NET_OUTPUT: {  /* the thermometer reads Off: its output never switches */
        using M = Thermostat::SystemModeEnum;
        (void)T::SystemMode::Set(kThermostat, v == OUTPUT_HEATING   ? M::kHeat
                                              : v == OUTPUT_COOLING ? M::kCool
                                                                    : M::kOff);
        break;
    }
    default: break;  /* the schedule: none; the zone and the time come from the gateway */
    }
}

/* --- On or Off to the bound devices, for direct binding, in Matter's thread ------------------- */

atomic_t switch_to;         /* 2 on, 1 off: the output switched, not yet sent */
bool switched_on;           /* the output as last sent */
const bool kFirst = false;  /* the binding manager's context: whether sent again after a timeout */
const bool kAgain = true;

void notify(const bool *again)
{
    if (Binding::Table::GetInstance().Size() != 0)
        (void)Binding::Manager::GetInstance().NotifyBoundClusterChanged(
            kThermostat, OnOff::Id, const_cast<bool *>(again));
}

/* To a group without an answer; to a device with one, sent once more over a new session after a
 * timeout, as Nordic's light switch does. Each time the output as it is then, never a stale one. */
template <typename Command>
void send(const Binding::TableEntry &b, OperationalDeviceProxy *peer, bool again)
{
    const Command command;
    if (b.type == Binding::MATTER_MULTICAST_BINDING) {
        (void)Controller::InvokeGroupCommandRequest(&Server::GetInstance().GetExchangeManager(),
                                                    b.fabricIndex, b.groupId, command);
        return;
    }
    if (b.type != Binding::MATTER_UNICAST_BINDING || !peer || !peer->ConnectionReady())
        return;
    auto done = [](const app::ConcreteCommandPath &, const app::StatusIB &, const auto &) {};
    auto failed = [again](CHIP_ERROR e) {
        if (e == CHIP_ERROR_TIMEOUT && !again)
            notify(&kAgain);
    };
    (void)Controller::InvokeCommandRequest(peer->GetExchangeManager(),
                                           peer->GetSecureSession().Value(), b.remote, command,
                                           done, failed);
}

void bound(const Binding::TableEntry &b, OperationalDeviceProxy *peer, void *context)
{
    const bool again = *static_cast<const bool *>(context);
    if (switched_on)
        send<OnOff::Commands::On::Type>(b, peer, again);
    else
        send<OnOff::Commands::Off::Type>(b, peer, again);
}

void apply_pending(intptr_t)
{
    (void)atomic_clear(&apply_queued);
    const atomic_val_t p = atomic_clear(&pending);
    own = true;
    for (unsigned k = 0; k < NET_ITEMS; k++)
        if (p >> k & 1)
            apply(static_cast<net_item_t>(k), held[k]);
    own = false;
    const atomic_val_t s = atomic_clear(&switch_to);
    if (s && commissioned) {
        switched_on = s == 2;
        notify(&kFirst);
    }
}

void schedule_apply()
{
    if (atomic_get(&up) && atomic_cas(&apply_queued, 0, 1)
        && PlatformMgr().ScheduleWork(apply_pending) != CHIP_NO_ERROR)
        (void)atomic_clear(&apply_queued);
}

/* --- a gateway's write, in Matter's thread ---------------------------------------------------- */

/* The item a written attribute stands for, and the core's word on it, as on Zigbee (radio.c). */
bool from_gateway(ClusterId cluster, AttributeId id, int32_t v, net_item_t *item)
{
    if (cluster == Thermostat::Id) {
        switch (id) {
        case Thermostat::Attributes::OccupiedHeatingSetpoint::Id:
            *item = NET_SET;
            return !cooling() && net_write(NET_SET, v);
        case Thermostat::Attributes::OccupiedCoolingSetpoint::Id:
            *item = NET_SET;
            return cooling() && net_write(NET_SET, v);
        case Thermostat::Attributes::MinHeatSetpointLimit::Id:
            *item = NET_LOWEST;
            return net_write(NET_LOWEST, v);
        case Thermostat::Attributes::MaxHeatSetpointLimit::Id:
            *item = NET_HIGHEST;
            return net_write(NET_HIGHEST, v);
        case Thermostat::Attributes::TemperatureSetpointHold::Id:
            *item = NET_HOLD;
            return net_write(NET_HOLD, v);
        case Thermostat::Attributes::TemperatureSetpointHoldDuration::Id:
            *item = NET_HOLD_MIN;  /* null, read as -1, is refused */
            return net_write(NET_HOLD_MIN, v);
        case Thermostat::Attributes::SystemMode::Id:
            *item = NET_OUTPUT;
            return (v == static_cast<int32_t>(Thermostat::SystemModeEnum::kHeat)
                    && net_write(NET_OUTPUT, OUTPUT_HEATING))
                || (v == static_cast<int32_t>(Thermostat::SystemModeEnum::kCool)
                    && net_write(NET_OUTPUT, OUTPUT_COOLING));
        default: return true;  /* the rest left to Matter */
        }
    }
    if (cluster == ThermostatUserInterfaceConfiguration::Id) {
        *item = id == ThermostatUserInterfaceConfiguration::Attributes::TemperatureDisplayMode::Id
                    ? NET_UNITS : NET_RIGHTS;
        return net_write(*item, v);
    }
    return true;
}

/* --- the time and the time zone from the gateway, in Matter's thread -------------------------- */

/* The gateway's SetUTCTime and SetTimeZone given to the core's one clock, as Zigbee's Time cluster
 * is (radio.c): the time by microseconds from 2000-01-01 UTC, Matter's epoch, taken by seconds; the
 * zone by whole hours, its first entry, the one in force. Summer time stays the core's, by the
 * EU's rule; Matter's DST offsets are not read. */
class TimeFromGateway : public TimeSynchronization::DefaultTimeSyncDelegate
{
public:
    void UTCTimeAvailabilityChanged(uint64_t time) override
    {
        radio_core(true);
        (void)net_write(NET_TIME, static_cast<int32_t>(time / 1000000u));
        radio_core(false);
    }

    void TimeZoneListChanged(const Span<TimeSyncDataProvider::TimeZoneStore> list) override
    {
        if (list.empty() || list[0].timeZone.offset % 3600 != 0)
            return;
        radio_core(true);
        (void)net_write(NET_ZONE, list[0].timeZone.offset / 3600);
        radio_core(false);
    }
};

TimeFromGateway time_from_gateway;

/* --- Identify and the setup code -------------------------------------------------------------- */

/* The gateway's Identify: the display blinks for IdentifyTime and stops at Matter's stop
 * (ui_identify). Registered on both endpoints as Nordic's thermostat registers its own on one
 * (samples/matter/common/src/clusters/identify.h), of the type Display; no trigger effects, as
 * Nordic's default has none. */
class IdentifyOnDisplay : public IdentifyDelegate
{
public:
    void OnIdentifyStart(IdentifyCluster &cluster) override { give(cluster.GetIdentifyTime()); }
    void OnIdentifyStop(IdentifyCluster &) override { give(0); }
    void OnTriggerEffect(IdentifyCluster &) override {}
    bool IsTriggerEffectEnabled() const override { return false; }

private:
    static void give(uint16_t seconds)
    {
        radio_core(true);
        (void)net_write(NET_IDENTIFY, seconds);
        radio_core(false);
        port_kick();
    }
};

IdentifyOnDisplay identify_delegate;
app::DefaultTimerDelegate identify_timer;
app::RegisteredServerCluster<IdentifyCluster> identify_clusters[] = {
    IdentifyCluster::Config(kThermostat, identify_timer)
        .WithIdentifyType(Identify::IdentifyTypeEnum::kDisplay)
        .WithDelegate(&identify_delegate),
    IdentifyCluster::Config(kHumidity, identify_timer)
        .WithIdentifyType(Identify::IdentifyTypeEnum::kDisplay)
        .WithDelegate(&identify_delegate),
};

/* The QR code's text and the manual pairing code, made once in Matter's thread from the factory
 * data, for Bluetooth's commissioning, as Nordic's samples print them. */
char qr_text[64], manual_text[24];
volatile bool codes;

void make_codes()
{
    const RendezvousInformationFlags ble(RendezvousInformationFlag::kBLE);
    MutableCharSpan q(qr_text, sizeof qr_text - 1), m(manual_text, sizeof manual_text - 1);
    if (GetQRCode(q, ble) != CHIP_NO_ERROR || GetManualPairingCode(m, ble) != CHIP_NO_ERROR)
        return;
    qr_text[q.size()] = '\0';
    manual_text[m.size()] = '\0';
    codes = true;
}

} /* namespace */

/* Matter's call after an attribute changed (Nordic's thermostat, zcl_callbacks.cpp): a gateway's
 * write given to the core, and set back to the core's value where the core refuses it. */
void MatterPostAttributeChangeCallback(const chip::app::ConcreteAttributePath &path, uint8_t type,
                                       uint16_t size, uint8_t *value)
{
    (void)type;
    if (own || path.mEndpointId != kThermostat)
        return;
    int32_t v;
    if (size == 1)
        v = value[0];
    else if (size == 2) {
        int16_t x;
        memcpy(&x, value, sizeof x);
        v = x;
    } else
        return;
    net_item_t item = NET_ITEMS;
    radio_core(true);
    const bool taken = from_gateway(path.mClusterId, path.mAttributeId, v, &item);
    radio_core(false);
    if (!taken && item < NET_ITEMS && held_any[item]) {
        own = true;
        apply(item, held[item]);
        own = false;
    }
}

namespace
{

/* Matter's events: the unit on its network while a fabric is kept (Nordic's board.cpp counts the
 * fabrics so). */
void on_event(const ChipDeviceEvent *event, intptr_t)
{
    (void)event;
    const bool was = commissioned;
    commissioned = Server::GetInstance().GetFabricTable().FabricCount() != 0;
    provisioned = ConnectivityMgr().IsThreadProvisioned();
    if (was && !commissioned && !leaving) {
        left_told = true;
        port_kick();
    }
}

/* Matter's own factory reset: the fabrics deleted, which tells those that listen of the leave,
 * its kept data and Thread's erased, then a restart (Server.h, ScheduleFactoryReset). Where
 * nothing is kept, nothing is done. */
void leave_work(intptr_t)
{
    auto &server = Server::GetInstance();
    if (server.GetFabricTable().FabricCount() == 0 && !ConnectivityMgr().IsThreadProvisioned()) {
        commissioned = provisioned = false;
        leaving = false;
        return;
    }
    server.ScheduleFactoryReset();
}

/* --- Bluetooth: the advertising of the phone's window through Matter's arbiter ---------------- */

/* As Nordic's DFU over SMP asks for its own, its lowest priority and 80 to 100 ms by 0.625 ms;
 * in Matter's thread, so that the main loop never waits for Matter's lock. */
BLEAdvertisingArbiter::Request request;
bt_data items[4];
size_t item_count;
volatile bool wanted;
bool inserted;

void advertise_work(intptr_t)
{
    if (inserted) {  /* asked again, a link having ended the advertising: started anew */
        BLEAdvertisingArbiter::CancelRequest(request);
        inserted = false;
    }
    if (wanted) {
        request.priority = UINT8_MAX;
        request.options = BT_LE_ADV_OPT_CONN;
        request.minInterval = 0x80;
        request.maxInterval = 0xA0;
        request.advertisingData = Span<bt_data>(items, item_count);
        BLEAdvertisingArbiter::InsertRequest(request);
        inserted = true;
    }
}

void open_window(intptr_t)
{
    if (Server::GetInstance().GetFabricTable().FabricCount() == 0)
        (void)Server::GetInstance().GetCommissioningWindowManager().OpenBasicCommissioningWindow();
}

} /* namespace */

void radio_advertise(bool on, const struct bt_data *ad, size_t n)
{
    if (!item_count) {
        item_count = n < ARRAY_SIZE(items) ? n : ARRAY_SIZE(items);
        memcpy(items, ad, item_count * sizeof items[0]);
    }
    wanted = on;
    if (atomic_get(&up))
        (void)PlatformMgr().ScheduleWork(advertise_work);
}

/* Matter's commissioning over Bluetooth is opened by the menu's joining alone, while no fabric is
 * kept (open_window). */
bool radio_own_links(void) { return joining && !commissioned; }

/* No listener's advertisement from Thread's program: where the settings name a listener the
 * main loop goes to the other program (port.c, programs_check). */
void radio_listener(const uint8_t *, unsigned) {}
void radio_listen_end(void) {}

/* --- the port's calls ------------------------------------------------------------------------- */

void port_report(net_item_t item, int32_t value)
{
    if ((unsigned)item >= NET_ITEMS)
        return;
    const bool was = held_any[item] && held[item] != 0;
    held[item] = value;
    held_any[item] = true;
    atomic_or(&pending, (atomic_val_t)1 << item);
    if (item == NET_HEATING && (value != 0) != was)
        atomic_set(&switch_to, value ? 2 : 1);
    schedule_apply();
}

bool port_network_joined(void) { return commissioned; }

bool port_network_code(const char **qr, const char **manual)
{
    *qr = qr_text;
    *manual = manual_text;
    return codes;
}

/* The menu's joining: Matter's commissioning window over Bluetooth, where no fabric is kept. */
void port_network_join(void)
{
    joining = true;
    if (atomic_get(&up))
        (void)PlatformMgr().ScheduleWork(open_window);
}

/* Matter writes its own data to its partition as it changes; nothing is kept by the port. */
void port_network_keep(void) {}

/* The unit leaves: Matter's factory reset, in its thread. Before Matter is up nothing is done
 * here: a network it then tells of is left by the main loop (port.c, programs_check), as after a
 * factory reset with the front off. */
void port_network_leave(void)
{
    if (!atomic_get(&up) || leaving)
        return;
    leaving = true;
    leave_until = port_ms() + kLeaveMs;
    if (PlatformMgr().ScheduleWork(leave_work) != CHIP_NO_ERROR)
        leaving = false;
}

enum radio_net radio_net(void)
{
    const uint32_t now = port_ms();
    if (leaving && static_cast<int32_t>(now - leave_until) >= 0)
        leaving = false;  /* no restart came: what is kept is told again */
    if (leaving || (!known && now < kKnownMs))
        return RADIO_NET_WAIT;
    return commissioned || provisioned ? RADIO_NET_KEPT : RADIO_NET_NONE;
}

/* Matter's server prepared and started as Nordic's samples start it, its thread running; the
 * window's Bluetooth enabled by Matter's own start. */
void radio_start(void)
{
    for (unsigned k = 0; k < NET_ITEMS; k++)
        held[k] = NET_NONE;
    TimeSynchronization::SetDefaultDelegate(&time_from_gateway);
    if (Nrf::Matter::PrepareServer() != CHIP_NO_ERROR
        || Nrf::Matter::RegisterEventHandler(on_event, 0) != CHIP_NO_ERROR)
        return;
    for (auto &c : identify_clusters)  /* before the server starts, as Nordic's thermostat */
        (void)app::CodegenDataModelProvider::Instance().Registry().Register(c.Registration());
    if (Nrf::Matter::StartServer() != CHIP_NO_ERROR)
        return;
    (void)PlatformMgr().ScheduleWork([](intptr_t) {  /* before any report is applied */
        auto &server = Server::GetInstance();
        commissioned = server.GetFabricTable().FabricCount() != 0;
        provisioned = ConnectivityMgr().IsThreadProvisioned();
        known = true;
        make_codes();
        (void)Binding::Manager::GetInstance().Init({&server.GetFabricTable(),
                                                    server.GetCASESessionManager(),
                                                    &server.GetPersistentStorage()});
        Binding::Manager::GetInstance().RegisterBoundDeviceChangedHandler(bound);
    });
    atomic_set(&up, 1);
    window_start();
    schedule_apply();
}

/* The phone's events; Matter's own work runs in its threads. */
void radio_poll(void)
{
    window_events();
    if (left_told) {
        left_told = false;
        net_left();
    }
}

uint32_t radio_due(uint32_t now)
{
    (void)now;
    return UINT32_MAX;
}

/* No carrier: OpenThread holds the 802.15.4 radio, as ZBOSS on Zigbee's program (BM20E.md). */
void radio_tone(bool on) { (void)on; }
