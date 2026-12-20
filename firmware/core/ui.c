/* The display's screens, the menu and the buttons (PRINCIPLE.md, The display, The buttons). The
 * menus below the main one are open in the page; they are built here as a proposal. */
#include "ui.h"

#include <string.h>

#include "agni.h"
#include "alarms.h"
#include "cells.h"
#include "clock.h"
#include "draw.h"
#include "events.h"
#include "frames.h"
#include "net.h"
#include "programs.h"
#include "qr.h"
#include "regulate.h"
#include "settings.h"
#include "../port/port.h"

/* The times, ms: the holds, the menu's 30 s and the blink's half second are the page's; how fast a
 * held arrow repeats is chosen here. */
#define HOLD_PHONE 5000u
#define HOLD_OFF 10000u
#define HOLD_FUNCTION 2000u
#define HOLD_VALUES 5000u  /* the function button held on: its values in the menu */
#define HOLD_RESET 5000u  /* the reset button behind the cells' cover: a factory reset */
#define HOLD_STOP 2000u   /* any button held while the alarm is snoozed: stopped */
#define PREVIEW 2000u     /* the alarm's sound or volume played while it is chosen */
#define IDLE 30000u
#define BLINK 500u
#define BT_BLINK 1000u
#define IDENTIFY 500u   /* Identify: the picture turned over every half second */
#define SET_SHOW 5000u  /* the set temperature shown after the last press of an arrow */
#define REPEAT_FIRST 500u
#define REPEAT_SLOW 200u
#define REPEAT_FAST 50u
#define REPEAT_FAST_AFTER 2000u

#define DEG "\x7f"  /* the signs' places in the fonts (font.h) */
#define PM "\x80"
#define OHM "\x81"
#define SUN "\x01"  /* the symbols in a text (draw.h) */
#define MOON "\x02"
#define SNOW "\x03"
#define UNIX_2000 946684800u
#define ARROWS (BUTTON_UP | BUTTON_DOWN)
#define KEYS (ARROWS | BUTTON_OK | BUTTON_ESC)
#define ROWS 5      /* the menu's rows at once */
#define ROW_H 34
#define TOP 36      /* the first row, below the title */
#define BOTTOM (TOP + ROWS * ROW_H)
#define TEXT_DY ((ROW_H - 24) / 2)  /* the text's place in its row */
#define TICK 6      /* the program's day: a tick's dots across */
#define TICKS_X ((LCD_W - PER_DAY * TICK) / 2)

enum kind {
    K_MENU, K_CHOICE, K_TEMP, K_HYST, K_OFFSET, K_NUMBER, K_PERCENT, K_ZONE, K_TIME, K_CLOCK,
    K_DATE, K_DAYS, K_PROGRAM, K_DAY, K_HOLIDAY, K_RAISE, K_SHOW, K_LIST, K_JOIN, K_RESET
};
enum { SHOW_FIRMWARE, SHOW_STATE, SHOW_REST, SHOW_COIL, SHOW_MOHM, SHOW_NOW, SHOW_HEADROOM };
enum { LIST_EVENTS, LIST_DIPS, LIST_GATEWAY };

typedef struct {
    const char *label;
    uint8_t kind, at;   /* the setting's byte, the day, the program, the list or what is shown */
    int16_t lo, hi;
    const void *more;   /* the submenu, the choice's words or the number's unit */
    uint8_t need;       /* what must be fitted, FITTED_* */
} row_t;

typedef struct menu {
    const char *title;  /* NULL: the program's name */
    const row_t *rows;
    uint8_t n;
} menu_t;
#define MENU(title, rows) {title, rows, sizeof rows / sizeof rows[0]}

static const char *const off_on[] = {"off", "on"};
static const char *const modes[] = {"program", SUN, MOON, SNOW, "holiday"};
static const char *const names[PROGRAMS] = {"P1", "P2", "P3", "P4", "P5", "P6", "P7", "P8"};
static const char *const running[] = {"week", "Z", "T"};
static const char *const hours[] = {"24 h", "12 h"};
static const char *const summer[] = {"off", "auto"};
static const char *const steps[] = {"0.1", "0.25", "0.5", "1"};
static const char *const units[] = {DEG "C", DEG "F"};
static const char *const lights[] = {"off", "press", "dark"};
static const char *const outputs[] = {"heating", "thermometer", "cooling"};
static const char *const when_off[] = {"nothing", SNOW};
static const char *const networks[] = {"none", "Zigbee", "Bluetooth", "Thread"};
static const char *const sounds[] = {"1", "2", "3", "4", "5", "6", "7", "8"};
static const char *const volumes[] = {"", "1", "2", "3", "4", "rising"};
static const char *const ring_lights[] = {"off", "blinks", "lit"};
static const char *const snoozes[] = {"off", "5 min", "10 min", "15 min"};  /* by 5 min */
static const char *const states[] = {"strong", "medium", "weak", "empty", "bad"};
static const char *const days[] = {"Monday", "Tuesday", "Wednesday", "Thursday", "Friday",
                                   "Saturday", "Sunday"};
static const char *const targets[] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
static const char letters[] = "MTWTFSS";
static const char *const happened[EVENT_COUNT] = {  /* the events' words on the screen */
    "lid open", "output off", "output on", "function", "rights", "network", "cells",
    "cells weak", "cells empty", "cells bad", "pulse cut", "clock lost", "reset"
};

static const row_t temps_rows[] = {
    {SUN, K_TEMP, S_SUN, 10, 60, NULL, 0},
    {MOON, K_TEMP, S_MOON, 10, 60, NULL, 0},
    {SNOW, K_TEMP, S_SNOW, 10, 34, NULL, 0},
    {"Hysteresis", K_HYST, S_HYST, 1, 50, NULL, 0},
    {"Offset", K_OFFSET, S_OFFSET, -30, 30, NULL, 0},
};
static const row_t clock_rows[] = {
    {"Time", K_CLOCK, 0, 0, 0, NULL, 0},
    {"Date", K_DATE, 0, 0, 0, NULL, 0},
    {"Hours", K_CHOICE, S_HOURS, 0, 1, hours, 0},
    {"Zone", K_ZONE, S_ZONE, -12, 14, NULL, 0},
    {"Summer time", K_CHOICE, S_SUMMER, 0, 1, summer, 0},
    {"DCF77", K_CHOICE, S_DCF77, 0, 1, off_on, FITTED_DCF77},
};
static const row_t alarm1_rows[] = {
    {"Alarm 1", K_CHOICE, S_ALARM1, 0, 1, off_on, 0},
    {"Days", K_DAYS, S_ALARM1_DAYS, 0, 1, NULL, 0},
    {"Time", K_TIME, S_ALARM1_HOUR, 0, 0, NULL, 0},
};
static const row_t alarm2_rows[] = {
    {"Alarm 2", K_CHOICE, S_ALARM2, 0, 1, off_on, 0},
    {"Days", K_DAYS, S_ALARM2_DAYS, 0, 1, NULL, 0},
    {"Time", K_TIME, S_ALARM2_HOUR, 0, 0, NULL, 0},
};
static const menu_t alarm1 = MENU("Alarm 1", alarm1_rows), alarm2 = MENU("Alarm 2", alarm2_rows);
static const row_t alarms_rows[] = {
    {"Alarm 1", K_MENU, 0, 0, 0, &alarm1, 0},
    {"Alarm 2", K_MENU, 0, 0, 0, &alarm2, 0},
    {"Sound", K_CHOICE, S_SOUND, 0, 7, sounds, 0},
    {"Volume", K_CHOICE, S_VOLUME, 1, VOLUME_RISING, volumes, 0},
    {"Light", K_CHOICE, S_RING_LIGHT, 0, 2, ring_lights, FITTED_LIGHT},
    {"Snooze", K_CHOICE, S_SNOOZE, 0, 3, snoozes, 0},
};
static const row_t display_rows[] = {
    {"Step", K_CHOICE, S_SHOWN, 0, 3, steps, 0},
    {"Units", K_CHOICE, S_UNITS, 0, 1, units, 0},
    {"Blink", K_CHOICE, S_BLINK, 0, 1, off_on, 0},
    {"Light", K_CHOICE, S_LIGHT, 0, 2, lights, FITTED_LIGHT},
    {"Brightness", K_PERCENT, S_BRIGHT, 1, 10, NULL, FITTED_LIGHT},
    {"Dynamic", K_CHOICE, S_DYNAMIC, 0, 1, off_on, FITTED_LIGHT | FITTED_LIGHT_SENSOR},
    {"Threshold", K_NUMBER, S_THRESHOLD, 0, 255, " lx", FITTED_LIGHT | FITTED_LIGHT_SENSOR},
    {"Lit for", K_NUMBER, S_LIGHT_S, 1, 255, " s", FITTED_LIGHT},
};
static const row_t program_rows[] = {
    {"Runs", K_CHOICE, S_PROGRAM, 0, RUNS_Z, running, 0},  /* the week, or the gateway's */
    {"Week", K_DAY, 0, 0, 0, NULL, 0},
    {"Z", K_PROGRAM, RUNS_Z, 0, 0, NULL, 0}, {"T", K_PROGRAM, RUNS_T, 0, 0, NULL, 0},
};
static const row_t function_rows[] = {
    {"Button", K_CHOICE, S_FUNCTION, 0, 1, off_on, 0},
    {"Raise by", K_RAISE, S_RAISE, 1, 10, NULL, 0},
    {"For", K_NUMBER, S_RAISE_HOURS, 1, 24, " h", 0},
};
static const row_t network_rows[] = {
    {"Network", K_CHOICE, S_NETWORK, 0, 3, networks, 0},
    {"Join", K_JOIN, 0, 0, 0, NULL, 0},
};
static const row_t cells_rows[] = {
    {"State", K_SHOW, SHOW_STATE, 0, 0, NULL, 0},
    {"New, rest", K_SHOW, SHOW_REST, 0, 0, NULL, 0},
    {"New, coil", K_SHOW, SHOW_COIL, 0, 0, NULL, 0},
    {"Resistance", K_SHOW, SHOW_MOHM, 0, 0, NULL, 0},
    {"Rest now", K_SHOW, SHOW_NOW, 0, 0, NULL, 0},
    {"Headroom", K_SHOW, SHOW_HEADROOM, 0, 0, NULL, 0},
    {"Dips", K_LIST, LIST_DIPS, 0, 0, NULL, 0},
};
static const menu_t temps = MENU("Temperatures", temps_rows), clock_ = MENU("Clock", clock_rows),
                    alarms = MENU("Alarms", alarms_rows), display = MENU("Display", display_rows),
                    program = MENU("Program", program_rows),
                    network = MENU("Network", network_rows),
                    cells = MENU("Cells", cells_rows),
                    function = MENU("Function button", function_rows);
static const row_t info_rows[] = {
    {"Firmware", K_SHOW, SHOW_FIRMWARE, 0, 0, NULL, 0},
    {"Cells", K_MENU, 0, 0, 0, &cells, 0},
    {"Events", K_LIST, LIST_EVENTS, 0, 0, NULL, 0},
};
static const menu_t info = MENU("Information", info_rows);
static const row_t main_rows[] = {
    {"Mode", K_CHOICE, S_MODE, 0, MODE_HOLIDAY, modes, 0},
    {"Holiday", K_HOLIDAY, 0, 0, 0, NULL, 0},
    {"Program", K_MENU, 0, 0, 0, &program, 0},
    {"Temperatures", K_MENU, 0, 0, 0, &temps, 0},
    {"Clock", K_MENU, 0, 0, 0, &clock_, 0},
    {"Alarms", K_MENU, 0, 0, 0, &alarms, 0},
    {"Display", K_MENU, 0, 0, 0, &display, 0},
    {"Open window", K_CHOICE, S_WINDOW, 0, 1, off_on, 0},
    {"Function button", K_MENU, 0, 0, 0, &function, FITTED_FUNCTION},
    {"Use", K_CHOICE, S_OUTPUT, 0, 2, outputs, 0},
    {"When off", K_CHOICE, S_WHEN_OFF, 0, 1, when_off, 0},
    {"Network", K_MENU, 0, 0, 0, &network, 0},
    {"Information", K_MENU, 0, 0, 0, &info, 0},
    {"Factory reset", K_RESET, 0, 0, 0, NULL, 0},
};
static const menu_t main_menu = MENU("Menu", main_rows);

enum screen { MAIN, MENU, DAY, LIST, CODE };
static enum screen screen;
typedef struct {
    const menu_t *m;
    uint8_t sel, top;
} level_t;
static level_t stack[4];
static uint8_t depth;
static bool editing;
static uint8_t field, fields;
static int16_t val[7];
enum { F_DAY, F_PROGRAM, F_CHANGE, F_HOUR, F_MINUTE, F_MARK };
static uint8_t prog, weekday;          /* the gateway's list: Z or T, and the day shown */
static uint8_t days_sel, change, part; /* the week's screen: its day or days, change and part */
static uint8_t ws[SETTINGS_SIZE];      /* the settings with the week and P5 to P8 as changed */
static program_t work;                 /* the week they make, for the day's bar */
static bool changed;
static uint8_t list;
static uint16_t list_sel, list_top;
static uint8_t copy[SETTINGS_SIZE];    /* the settings changed, to be written */

static bool asleep, lit, blinking, bt_run, bt_on, function_done, hush, identify_on;
static bool snoozed, previewing;  /* the ring snoozed by the press now held; the piezo played */
static bool time_first;      /* the time set while the clock is lost: kept until the date */
static int16_t time_kept[2];
static uint32_t time_at;
static uint32_t identify_until, identify_at;  /* 0 none */
static uint8_t held, menu_hold;  /* 0 none, 1 held, 2 past 5 s, 3 past 10 s */
static uint32_t reset_from;
static bool reset_done;
static uint32_t menu_from, function_from, arrow_from, repeat_at, last_press, light_until,
    blink_until, bt_at, minute_shown, set_until, hush_from, preview_until;

static const uint8_t *st(void) { return agni_settings(); }
static bool due(uint32_t t, uint32_t ms) { return (int32_t)(ms - t) >= 0; }

/* A line of text with where each field of a value starts and ends. */
typedef struct {
    char s[40];
    uint8_t n, from[7], to[7];
} text_t;

static void tc(text_t *t, char c)
{
    if (t->n < sizeof t->s - 1)
        t->s[t->n++] = c;
    t->s[t->n] = '\0';
}

static void ts(text_t *t, const char *s)
{
    while (*s)
        tc(t, *s++);
}

static void tu(text_t *t, uint32_t v, unsigned width)
{
    char b[10];
    unsigned k = 0;
    do
        b[k++] = (char)('0' + v % 10);
    while ((v /= 10) || k < width);
    while (k)
        tc(t, b[--k]);
}

static int32_t round_to(int32_t v, int32_t step)
{
    return (v >= 0 ? v + step / 2 : v - step / 2) / step * step;
}

static void fixed(text_t *t, int32_t centi, unsigned decimals, bool plus)
{
    const uint32_t a = (uint32_t)(centi < 0 ? -centi : centi);
    if (centi < 0)
        tc(t, '-');
    else if (plus)
        tc(t, '+');
    tu(t, a / 100, 1);
    if (decimals) {
        tc(t, '.');
        tu(t, decimals == 1 ? a % 100 / 10 : a % 100, decimals);
    }
}

static bool fahrenheit(void) { return st()[S_UNITS] == 1; }
static int32_t in_unit(int32_t centi, bool delta)
{
    return fahrenheit() ? centi * 9 / 5 + (delta ? 0 : 3200) : centi;
}
static void unit(text_t *t) { ts(t, fahrenheit() ? DEG "F" : DEG "C"); }

static void temp(text_t *t, int32_t centi)
{
    fixed(t, round_to(in_unit(centi, false), 10), 1, false);
    unit(t);
}

static void volts(text_t *t, uint16_t mv)
{
    if (!mv) {
        tc(t, '-');
        return;
    }
    fixed(t, mv / 10, 2, false);
    ts(t, " V");
}

/* The local time from 2000: its date and its time of day, as the screen's text. */
static uint32_t local(uint32_t utc)
{
    return clock_local_s(utc, (int8_t)st()[S_ZONE], st()[S_SUMMER]);
}

static void date(text_t *t, uint32_t utc)
{
    uint16_t y;
    uint8_t m, d;
    clock_date(local(utc), &y, &m, &d);
    tu(t, d, 1);
    tc(t, '.');
    tu(t, m, 1);
    tc(t, '.');
    tu(t, y, 4);
}

/* A local instant's day and month, as the screen's text. */
static void day_month(text_t *t, uint32_t local_s)
{
    uint16_t y;
    uint8_t m, d;
    clock_date(local_s, &y, &m, &d);
    tu(t, d, 1);
    tc(t, '.');
    tu(t, m, 1);
    tc(t, '.');
}

static void hm(text_t *t, uint32_t utc)
{
    const uint32_t l = local(utc);
    tu(t, l % 86400u / 3600u, 2);
    tc(t, ':');
    tu(t, l % 3600u / 60u, 2);
}

/* The menu's rows: those whose parts are fitted; of Z and T the chosen network's alone. */
static bool shown_row(const row_t *r)
{
    if (r->kind == K_PROGRAM && r->at != net_program())
        return false;
    if (r->kind == K_HOLIDAY && st()[S_OUTPUT] == OUTPUT_COOLING)
        return false;  /* no holiday while it cools */
    return (port_fitted() & r->need) == r->need;
}

static uint8_t count(const menu_t *m)
{
    uint8_t n = 0;
    for (uint8_t i = 0; i < m->n; i++)
        n += shown_row(&m->rows[i]);
    return n;
}

static const row_t *row_at(const menu_t *m, uint8_t k)
{
    for (uint8_t i = 0; i < m->n; i++)
        if (shown_row(&m->rows[i]) && k-- == 0)
            return &m->rows[i];
    return &m->rows[0];
}

/* A row's values as its fields: the settings' bytes, the clock or the days. */
static uint8_t load(const row_t *r, int16_t *v)
{
    const uint8_t *s = st();
    const uint32_t l = local(port_clock());
    uint16_t y;
    uint8_t m, d;

    switch (r->kind) {
    case K_OFFSET: case K_ZONE: v[0] = (int8_t)s[r->at]; return 1;
    case K_TIME: v[0] = s[r->at]; v[1] = s[r->at + 1]; return 2;
    case K_CLOCK: v[0] = (int16_t)(l % 86400u / 3600u); v[1] = (int16_t)(l % 3600u / 60u); return 2;
    case K_DATE:
        clock_date(l, &y, &m, &d);
        v[0] = d; v[1] = m; v[2] = (int16_t)(y < 2020 ? 2020 : y);  /* a lost clock is at 2000 */
        return 3;
    case K_DAYS:
        for (unsigned k = 0; k < 7; k++)
            v[k] = s[r->at] >> k & 1;
        return 7;
    case K_HOLIDAY: v[0] = s[S_HOLIDAY_DAYS]; v[1] = s[S_HOLIDAY_TEMP]; return 2;
    case K_RESET: v[0] = 0; return 1;
    case K_CHOICE: case K_TEMP: case K_HYST: case K_NUMBER: case K_PERCENT: case K_RAISE:
        v[0] = s[r->at];
        if (r->at == S_SNOOZE)
            v[0] /= 5;
        if (r->kind == K_CHOICE && r->at == S_PROGRAM && v[0] > RUNS_Z)
            v[0] = RUNS_Z;  /* the last choice is the gateway's program, Z or T */
        return 1;
    default: return 0;
    }
}

static void range(const row_t *r, int16_t *lo, int16_t *hi)
{
    *lo = r->lo;
    *hi = r->hi;
    switch (r->kind) {
    case K_TIME: case K_CLOCK: *lo = 0; *hi = field ? 59 : 23; break;
    case K_DATE: *lo = field == 2 ? 2020 : 1; *hi = field == 0 ? 31 : field == 1 ? 12 : 2099;
        break;
    case K_HOLIDAY: *lo = field ? 10 : 1; *hi = field ? 60 : 99; break;
    case K_CHOICE:
        if (r->at == S_LIGHT && !(port_fitted() & FITTED_LIGHT_SENSOR))
            *hi = 1;  /* below the threshold needs the light sensor */
        if (r->at == S_MODE)  /* a holiday starts in its own row; no snowflake while it cools */
            *hi = st()[S_OUTPUT] == OUTPUT_COOLING ? MODE_MOON : MODE_SNOWFLAKE;
        if (r->at == S_NETWORK && !(port_fitted() & FITTED_THREAD))
            *hi = NETWORK_LISTENER;  /* Thread where the port carries it */
        break;
    default: break;
    }
}

/* The words, the days and the clock go round; the numbers stop at their ends. */
static bool wraps(const row_t *r)
{
    switch (r->kind) {
    case K_TEMP: case K_HYST: case K_OFFSET: case K_NUMBER: case K_PERCENT: case K_ZONE:
    case K_RAISE: case K_HOLIDAY:
        return false;
    default: return true;
    }
}

static void info_value(uint8_t what, text_t *t)
{
    static const uint8_t firmware[3] = AGNI_FIRMWARE;
    const cells_own_t own = cells_own();
    switch (what) {
    case SHOW_FIRMWARE:
        for (unsigned k = 0; k < 3; k++) {
            if (k)
                tc(t, '.');
            tu(t, firmware[k], 1);
        }
        break;
    case SHOW_STATE: ts(t, states[cells_state()]); break;
    case SHOW_REST: volts(t, own.rest_mv); break;
    case SHOW_COIL: volts(t, own.coil_mv); break;
    case SHOW_MOHM:
        if (own.rest_mv) {
            fixed(t, own.mohm / 10, 2, false);
            ts(t, " " OHM);
        } else
            tc(t, '-');
        break;
    case SHOW_NOW: volts(t, cells_rest_mv()); break;
    default: {
        const int16_t h = cells_headroom_mv();
        if (h < 0)
            tc(t, '-');
        tu(t, (uint32_t)(h < 0 ? -h : h), 1);
        ts(t, " mV");
        break;
    }
    }
}

static void value(const row_t *r, const int16_t *v, text_t *t)
{
    t->n = 0;
    t->s[0] = '\0';
    t->from[0] = 0;
    switch (r->kind) {
    case K_CHOICE:
        if (r->at == S_PROGRAM && v[0] == RUNS_Z)
            ts(t, running[net_program()]);
        else
            ts(t, v[0] >= 0 && v[0] <= r->hi ? ((const char *const *)r->more)[v[0]] : "?");
        break;
    case K_TEMP: temp(t, v[0] * 50); break;
    case K_HYST:
        ts(t, PM); fixed(t, round_to(in_unit(v[0] * 10, true), 10), 1, false); ts(t, DEG);
        break;
    case K_OFFSET: fixed(t, round_to(in_unit(v[0] * 10, true), 10), 1, true); unit(t); break;
    case K_RAISE: fixed(t, round_to(in_unit(v[0] * 50, true), 10), 1, true); unit(t); break;
    case K_NUMBER: tu(t, (uint16_t)v[0], 1); ts(t, r->more); break;
    case K_PERCENT: tu(t, (uint16_t)v[0] * 10u, 1); tc(t, '%'); break;
    case K_ZONE:
        ts(t, "UTC");
        if (v[0]) {
            tc(t, v[0] > 0 ? '+' : '-');
            tu(t, (uint16_t)(v[0] > 0 ? v[0] : -v[0]), 1);
        }
        break;
    case K_TIME: case K_CLOCK: case K_DATE:
        for (unsigned k = 0; k < (r->kind == K_DATE ? 3u : 2u); k++) {
            if (k)
                tc(t, r->kind == K_DATE ? '.' : ':');
            t->from[k] = t->n;
            tu(t, (uint16_t)v[k], 2);
            t->to[k] = t->n;
        }
        return;
    case K_DAYS:
        for (unsigned k = 0; k < 7; k++) {
            t->from[k] = t->n;
            tc(t, v[k] ? letters[k] : '-');
            t->to[k] = t->n;
        }
        return;
    case K_HOLIDAY:  /* its days and its temperature */
        if (!clock_known()) {
            ts(t, "no clock");
            break;
        }
        tu(t, (uint16_t)v[0], 1);
        t->to[0] = t->n;
        ts(t, " d ");
        t->from[1] = t->n;
        temp(t, v[1] * 50);
        t->to[1] = t->n;
        return;
    case K_SHOW: info_value(r->at, t); break;
    case K_JOIN:
        if (port_network_joined())
            ts(t, "joined");
        break;
    case K_RESET:
        if (editing)
            ts(t, "yes?");
        break;
    default: tc(t, '>'); break;
    }
    t->to[0] = t->n;
}

static void go_main(void)
{
    screen = MAIN;
    depth = 0;
    editing = false;
}

static void push(const menu_t *m)
{
    if (depth < sizeof stack / sizeof stack[0])
        stack[depth++] = (level_t){m, 0, 0};
    screen = MENU;
}

static void back(void)
{
    if (screen != MENU)
        screen = MENU;
    else if (depth > 1)
        depth--;
    else
        go_main();
}

/* The kept value: a setting's byte through the core, the clock, a holiday or the reset. */
static void store(const row_t *r)
{
    const uint8_t *s = st();
    int16_t now[3];

    memcpy(copy, s, SETTINGS_SIZE);
    switch (r->kind) {
    case K_CLOCK: case K_DATE: {
        int16_t hm[2];
        const row_t clock_row = {"", K_CLOCK, 0, 0, 0, NULL, 0}, date_row = {"", K_DATE, 0, 0, 0,
                                                                             NULL, 0};
        load(&clock_row, hm);
        load(&date_row, now);
        if (r->kind == K_CLOCK)
            memcpy(hm, val, sizeof hm);
        else
            memcpy(now, val, sizeof now);
        if (r->kind == K_CLOCK && !clock_known()) {  /* the date follows, and confirms the clock */
            memcpy(time_kept, val, sizeof time_kept);
            time_at = port_ms();
            time_first = true;
            return;
        }
        uint32_t since = 0;
        if (r->kind == K_DATE && time_first) {
            memcpy(hm, time_kept, sizeof hm);
            since = (port_ms() - time_at) / 1000u;
        }
        time_first = false;
        static const uint8_t length[] = {31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        const bool leap = now[2] % 4 == 0;  /* 2020 to 2099 */
        const int16_t most = now[1] == 2 && !leap ? 28 : length[now[1] - 1];
        clock_set(clock_utc((uint16_t)now[2], (uint8_t)now[1],
                            (uint8_t)(now[0] > most ? most : now[0]), (uint8_t)hm[0],
                            (uint8_t)hm[1], (int8_t)s[S_ZONE], s[S_SUMMER]) + since);
        return;
    }
    case K_TIME: copy[r->at] = (uint8_t)val[0]; copy[r->at + 1] = (uint8_t)val[1]; break;
    case K_DAYS:
        copy[r->at] = 0;
        for (unsigned k = 0; k < 7; k++)
            copy[r->at] |= (uint8_t)(val[k] << k);
        break;
    case K_HOLIDAY:  /* it starts now: the main screen shows it */
        if (agni_holiday((uint8_t)val[0], (uint8_t)val[1]))
            go_main();
        return;
    case K_RESET: agni_factory_reset(); go_main(); return;
    default:
        copy[r->at] = (uint8_t)(r->at == S_SNOOZE ? val[0] * 5 : val[0]);
        if (r->at == S_PROGRAM && val[0] == RUNS_Z)
            copy[r->at] = net_program();
        /* neither the snowflake nor a holiday is offered while cooling: the moon in its place */
        if (r->at == S_OUTPUT && val[0] == OUTPUT_COOLING && copy[S_MODE] >= MODE_SNOWFLAKE)
            copy[S_MODE] = MODE_MOON;
        break;
    }
    agni_settings_write(copy);
}

static void open_day(void)
{
    days_sel = change = 0;
    part = F_DAY;
    changed = false;
    memcpy(ws, st(), SETTINGS_SIZE);
    screen = DAY;
}

static void open_list(uint8_t which)
{
    list = which;
    list_sel = list_top = 0;
    screen = LIST;
}

/* The alarm's sound or volume being chosen plays for a while, never over a ring; the light gives
 * 10 % at most meanwhile, so that the piezo and the light at its full never draw at once. */
static void preview(const row_t *r)
{
    const uint8_t *s = st();
    if (r->kind != K_CHOICE || (r->at != S_SOUND && r->at != S_VOLUME) || alarms_ringing())
        return;
    port_piezo(r->at == S_SOUND ? (uint8_t)val[0] : s[S_SOUND],
               r->at == S_VOLUME ? (uint8_t)val[0] : s[S_VOLUME], PORT_LIGHT_CAPPED);
    previewing = true;
    preview_until = port_ms() + PREVIEW;
}

static void menu_key(uint8_t b)
{
    level_t *l = &stack[depth - 1];
    const uint8_t n = count(l->m);
    const row_t *r = row_at(l->m, l->sel);

    if (editing) {
        int16_t lo, hi;
        range(r, &lo, &hi);
        if (b & ARROWS) {
            int16_t v = (int16_t)(val[field] + (b == BUTTON_UP ? 1 : -1));
            if (v > hi)
                v = wraps(r) ? lo : hi;
            if (v < lo)
                v = wraps(r) ? hi : lo;
            val[field] = v;
            preview(r);
        } else if (b == BUTTON_OK && ++field >= fields) {
            editing = false;
            store(r);
            if (r->kind == K_CLOCK && time_first) {  /* the clock lost: the date, the next row */
                l->sel++;
                fields = load(row_at(l->m, l->sel), val);
                field = 0;
                editing = true;
            }
        } else if (b == BUTTON_ESC) {
            editing = false;
            time_first = false;
        }
        return;
    }
    switch (b) {
    case BUTTON_UP: l->sel = (uint8_t)(l->sel ? l->sel - 1 : n - 1); break;
    case BUTTON_DOWN: l->sel = (uint8_t)((l->sel + 1) % n); break;
    case BUTTON_ESC: back(); break;
    default:
        switch (r->kind) {
        case K_MENU: push(r->more); break;
        case K_PROGRAM:
            prog = r->at;
            weekday = 0;
            open_list(LIST_GATEWAY);
            break;
        case K_DAY: open_day(); break;
        case K_LIST: open_list(r->at); break;
        case K_JOIN: {
            const char *qr, *manual;
            const uint8_t net = st()[S_NETWORK];
            if (net != NETWORK_ZIGBEE && net != NETWORK_THREAD)
                break;  /* no network chosen: nothing to join */
            port_network_join();
            if (!port_network_joined() && port_network_code(&qr, &manual))
                screen = CODE;  /* the setup code while the phone pairs */
            break;
        }
        case K_SHOW: break;
        default:
            if (r->kind == K_HOLIDAY && !clock_known())
                break;  /* its days are counted from the date */
            fields = load(r, val);
            field = 0;
            editing = true;
            preview(r);
            break;
        }
    }
}

/* The days chosen on the week's screen: one, or Monday to Friday, Saturday and Sunday, or all. */
static uint8_t days_first(void) { return days_sel < 7 ? days_sel : days_sel == 8 ? 5 : 0; }

static uint8_t days_count(void)
{
    return days_sel < 7 ? 1 : days_sel == 7 ? 5 : days_sel == 8 ? 2 : 7;
}

/* The week's screen: OK goes to the next part and the arrows change it: the day or the days,
 * their program, the change, and in P5 to P8 the change's hour, its half hour and its sun or
 * moon, or none; Esc keeps what was changed. An unused change starts at 0:00. */
static void day_key(uint8_t b)
{
    const uint8_t first = days_first(), p = ws[S_WEEK + first];
    const bool mine = p >= PROGRAM_P5;
    const int dir = b == BUTTON_UP ? 1 : -1;

    if (b == BUTTON_OK)
        part = (uint8_t)((part + 1) % (mine ? 6 : 3));
    else if (b == BUTTON_ESC) {
        if (changed) {  /* into the settings as they are now, P5 to P8 in time order */
            memcpy(copy, st(), SETTINGS_SIZE);
            memcpy(&copy[S_WEEK], &ws[S_WEEK], 7);
            for (uint8_t own = PROGRAM_P5; own <= PROGRAM_P8; own++) {
                change_t day[OWN_PER_DAY];
                programs_day(ws, own, day);
                programs_own_put(copy, own, day);
            }
            agni_settings_write(copy);
        }
        back();
    } else if (!(b & ARROWS))
        return;
    else if (part == F_DAY) {
        days_sel = (uint8_t)((days_sel + 10 + dir) % 10);
        change = 0;
    } else if (part == F_PROGRAM) {
        memset(&ws[S_WEEK + first], (int)((p + PROGRAMS + dir) % PROGRAMS), days_count());
        change = 0;
        changed = true;
    } else if (part == F_CHANGE)
        change = (uint8_t)((change + OWN_PER_DAY + dir) % OWN_PER_DAY);
    else {
        change_t c = programs_own_at(ws, p, change);
        changed = true;
        if (c.minute == CHANGE_NONE) {
            c.minute = 0;
            c.value = part == F_MARK && dir < 0 ? VALUE_MOON : VALUE_SUN;
        } else if (part == F_HOUR)
            c.minute = (uint16_t)((c.minute + 1440 + dir * 60) % 1440);
        else if (part == F_MINUTE)
            c.minute = (uint16_t)(c.minute / 60u * 60u + (c.minute % 60u ? 0u : 30u));
        else if (c.value == (dir > 0 ? VALUE_SUN : VALUE_MOON))
            c.value = dir > 0 ? VALUE_MOON : VALUE_SUN;
        else {
            c.minute = CHANGE_NONE;
            c.value = 0;
        }
        programs_own_set(ws, p, change, c);
    }
}

static unsigned gateway_count(void)
{
    const program_t *gw = agni_gateway();
    unsigned n = 0;
    while (n < PER_DAY && gw->day[weekday][n].minute != CHANGE_NONE)
        n++;
    return n;
}

static cells_dip_t dips[CELLS_DIPS];

static unsigned list_count(void)
{
    switch (list) {
    case LIST_EVENTS: return events_count();
    case LIST_DIPS: return cells_dips(dips);
    default: return gateway_count();
    }
}

/* A row of the list, and its time from 2000 where it has one (0 none). */
static uint32_t list_row(unsigned i, unsigned n, text_t *t)
{
    uint32_t utc = 0;
    uint8_t e;

    t->n = 0;
    t->s[0] = '\0';
    if (list == LIST_EVENTS) {  /* the newest first */
        if (!events_get(n - 1 - i, &utc, &e))
            return 0;
        utc = utc >= UNIX_2000 ? utc - UNIX_2000 : 0;
        if (utc)
            hm(t, utc);
        else
            ts(t, "--:--");  /* the clock was lost */
        tc(t, ' ');
        ts(t, e < EVENT_COUNT ? happened[e] : "?");
    } else if (list == LIST_DIPS) {
        cells_dips(dips);
        const cells_dip_t *d = &dips[n - 1 - i];
        utc = d->time;
        hm(t, utc);
        tc(t, ' ');
        volts(t, d->bottom_mv);
    } else {
        const change_t *c = &agni_gateway()->day[weekday][i];
        tu(t, c->minute / 60u, 2);
        tc(t, ':');
        tu(t, c->minute % 60u, 2);
        ts(t, "  ");
        if (c->value != SET_HOLD)
            temp(t, c->value);
    }
    return utc;
}

static void list_key(uint8_t b)
{
    const unsigned n = list_count();
    if (b == BUTTON_UP && list_sel)
        list_sel--;
    else if (b == BUTTON_DOWN && list_sel + 1u < n)
        list_sel++;
    else if (b == BUTTON_OK && list == LIST_GATEWAY) {
        weekday = (uint8_t)((weekday + 1) % 7);
        list_sel = list_top = 0;
    } else if (b == BUTTON_ESC)
        back();
}

static void key(uint8_t b)
{
    const uint8_t rights = st()[S_RIGHTS];
    switch (screen) {
    case MAIN:  /* a first press shows the set temperature, the next ones change it */
        if (b & ARROWS) {
            const uint32_t ms = port_ms();
            if (set_until && !due(set_until, ms) && rights != RIGHTS_LOCKED)
                agni_step(b == BUTTON_UP ? 1 : -1);
            set_until = (ms + SET_SHOW) | 1u;
        }
        break;
    case MENU: menu_key(b); break;
    case DAY: day_key(b); break;
    case CODE:
        if (b == BUTTON_ESC)
            back();
        break;
    default: list_key(b); break;
    }
}

/* The front light at a press, as it is set (PRINCIPLE.md, The display); how it rises from the
 * threshold to the dark is open: a straight line here, 10 % at least. */
static void light(uint32_t ms)
{
    const uint8_t *s = st(), fit = port_fitted();
    unsigned percent = s[S_BRIGHT] * 10u;
    uint16_t lux;

    if (!(fit & FITTED_LIGHT) || !s[S_LIGHT] || cells_state() >= CELLS_WEAK)
        return;  /* weak cells save the light */
    if (!lit && s[S_LIGHT] == 2 && (fit & FITTED_LIGHT_SENSOR) && port_opt3001(&lux)) {
        if (lux >= s[S_THRESHOLD])
            return;
        if (s[S_DYNAMIC])
            percent = percent * (s[S_THRESHOLD] - lux) / s[S_THRESHOLD];
        if (percent < 10)
            percent = 10;
    }
    if (!lit)
        port_light((uint8_t)percent);
    lit = true;
    light_until = ms + s[S_LIGHT_S] * 1000u;
}

/* The drawing. */
static int width_n(const font_t *f, const char *s, unsigned n)
{
    char b[40];
    memcpy(b, s, n);
    b[n] = '\0';
    return draw_width(f, b);
}

/* The main screen (PRINCIPLE.md, The display): the date and the time on top; the room's
 * temperature, a line, the room's humidity a size smaller, all their digits one size, a size down
 * where the temperature is wider; a line, and below it the mode's symbol and the signs that hold
 * on the left, the cell on the right. A first press of an arrow shows the set temperature in the
 * room's place, until 5 s after the last. */
#define TOP_Y 4
#define LOW_Y (LCD_H - 2 - SYMBOL_SIZE)
#define BAR_Y (LOW_Y - 6)  /* the line above the signs */

/* What the main screen drew where, for the test that nothing touches. */
#define BOXES 16
static int16_t boxes[BOXES][4];
static unsigned boxes_n;

static void note(int x, int y, int w, int h)
{
    if (boxes_n < BOXES && w) {
        const int16_t box[4] = {(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h};
        memcpy(boxes[boxes_n++], box, sizeof box);
    }
}

static int put(const font_t *f, int x, int y, const char *s)
{
    note(x, y, draw_width(f, s), f->height);
    return draw_text(f, x, y, s);
}

static void sign(int *x, enum symbol sym)
{
    draw_symbol(*x, LOW_Y, sym);
    note(*x, LOW_Y, SYMBOL_SIZE, SYMBOL_SIZE);
    *x += SYMBOL_SIZE + 2;
}

unsigned ui_boxes(int16_t out[][4], unsigned room)
{
    const unsigned n = boxes_n < room ? boxes_n : room;
    memcpy(out, boxes, n * sizeof boxes[0]);
    return n;
}

/* The largest of the sizes from the first that the text fits, centred between top and bottom. */
static void fit(const char *s, unsigned first, int top, int bottom)
{
    static const font_t *const sizes[] = {&font_room, &font_room2};
    const unsigned n = sizeof sizes / sizeof sizes[0];
    unsigned i = first;
    while (i + 1 < n && draw_width(sizes[i], s) > LCD_W - 8)
        i++;
    const font_t *f = sizes[i];
    put(f, (LCD_W - draw_width(f, s)) / 2, top + (bottom - top - f->height) / 2, s);
}

/* The line between the temperature and the humidity, the gaps about them even. */
#define SPLIT_Y (TOP_Y + font_row.height + font_room.height                                      \
                 + (BAR_Y - TOP_Y - font_row.height - font_room.height - 2 - font_room2.height) / 2)

static void middle(const char *s) { fit(s, 0, TOP_Y + font_row.height, SPLIT_Y); }

/* The room's temperature, rounded to the step shown; E1 or OFF in its place. */
static void room(void)
{
    static const uint8_t step[] = {10, 25, 50, 100};
    const uint8_t by = step[st()[S_SHOWN] & 3];
    int16_t c;
    text_t t = {0};

    if (!agni_room(&c)) {
        middle("E1");
        return;
    }
    if (regulate_is_off()) {
        middle("OFF");
        return;
    }
    const int32_t r = round_to(in_unit(c, false), by);
    const uint32_t a = (uint32_t)(r < 0 ? -r : r);
    if (r < 0)
        tc(&t, '-');
    tu(&t, a / 100, 1);
    if (by != 100) {
        tc(&t, '.');
        tu(&t, by == 25 ? a % 100 : a % 100 / 10, by == 25 ? 2 : 1);
    }
    ts(&t, DEG);
    middle(t.s);
}

/* The symbol of what the set temperature follows: the mode's, or the sun's or the moon's
 * temperature while the program holds it; none for Z's own. */
static int mode_symbol(int16_t set)
{
    static const enum symbol mode[] = {SYM_SUN, SYM_SUN, SYM_MOON, SYM_SNOW, SYM_HOLIDAY};
    const uint8_t *s = st();
    if (s[S_MODE] != MODE_PROGRAM)
        return mode[s[S_MODE] <= MODE_HOLIDAY ? s[S_MODE] : 0];
    return set == s[S_SUN] * 50 ? SYM_SUN : set == s[S_MOON] * 50 ? SYM_MOON : -1;
}

/* The row below: the signs that hold, from the left; the humidity and the cell on the right. */
static void low(int16_t set, bool setting)
{
    const uint8_t *s = st();
    int sym = mode_symbol(set), x = 2;

    if (regulate_is_off() && !setting)  /* the snowflake where it still heats against frost */
        sym = s[S_OUTPUT] == OUTPUT_HEATING && s[S_WHEN_OFF] ? SYM_SNOW : -1;
    if (sym >= 0)
        sign(&x, (enum symbol)sym);
    if (sym == SYM_HOLIDAY && !setting) {  /* the day the program comes back */
        text_t t = {0};
        tu(&t, s[S_HOLIDAY_DAY], 1);
        tc(&t, '.');
        tu(&t, s[S_HOLIDAY_MONTH], 1);
        tc(&t, '.');
        x = put(&font_row, x + 2, LOW_Y + (SYMBOL_SIZE - font_row.height) / 2, t.s) + 6;
    }
    if (setting)
        put(&font_row, x + 2, LOW_Y + (SYMBOL_SIZE - font_row.height) / 2, "set");
    else {
        if (regulate_heating() && s[S_OUTPUT] != OUTPUT_THERMOMETER)
            sign(&x, s[S_OUTPUT] == OUTPUT_COOLING ? SYM_SNOW : SYM_FLAME);
        if (regulate_window())
            sign(&x, SYM_WINDOW);
        if (s[S_RIGHTS] == RIGHTS_LOCKED)
            sign(&x, SYM_LOCK);
        if (bt_run ? bt_on : menu_hold == 2 || s[S_NETWORK] == NETWORK_LISTENER)
            sign(&x, SYM_BLUETOOTH);
        else if (!bt_run && s[S_NETWORK] == NETWORK_ZIGBEE && port_network_joined())
            sign(&x, SYM_ZIGBEE);
        else if (bt_run)
            x += SYMBOL_SIZE + 2;  /* the blinking sign keeps its place */
        if (s[S_ALARM1] || s[S_ALARM2])
            sign(&x, SYM_ALARM);
        if (!clock_known())
            sign(&x, SYM_CLOCK);
    }
    static const enum symbol cell[] = {SYM_CELL, SYM_CELL_HALF, SYM_CELL_EMPTY, SYM_CELL_CROSSED,
                                       SYM_CELL_BAD};
    int right = LCD_W - 2 - SYMBOL_SIZE;
    sign(&right, cell[cells_state()]);
}

static void main_screen(void)
{
    const uint8_t *s = st();
    const int16_t set = agni_set();
    const bool known = clock_known(), setting = set_until && !due(set_until, port_ms());
    const uint32_t lt = local(port_clock());
    const unsigned h = lt % 86400u / 3600u;
    text_t time = {0}, date = {0};

    boxes_n = 0;
    if (known) {
        tu(&time, s[S_HOURS] ? (h % 12 ? h % 12 : 12) : h, s[S_HOURS] ? 1 : 2);
        tc(&time, ':');
        tu(&time, lt % 3600u / 60u, 2);
        uint16_t y, minute;
        uint8_t m, d, wd;
        clock_date(lt, &y, &m, &d);
        clock_local(port_clock(), (int8_t)s[S_ZONE], s[S_SUMMER], &wd, &minute);
        ts(&date, targets[wd]);
        tc(&date, ' ');
        tu(&date, d, 1);
        tc(&date, '.');
        tu(&date, m, 1);
        tc(&date, '.');
        put(&font_row, 4, TOP_Y, date.s);
    } else
        ts(&time, "--:--");
    int tx = LCD_W - 4;
    if (known && s[S_HOURS]) {  /* AM or PM smaller, on the same baseline */
        const char *half = h < 12 ? "AM" : "PM";
        tx -= draw_width(&font_text, half);
        put(&font_text, tx, TOP_Y + font_row.baseline - font_text.baseline, half);
        tx -= 4;
    }
    put(&font_time, tx - draw_width(&font_time, time.s), TOP_Y + font_row.baseline
        - font_time.baseline, time.s);  /* a little smaller than the date, for AM or PM */
    if (setting) {
        text_t t = {0};
        fixed(&t, round_to(in_unit(set, false), 10), 1, false);
        ts(&t, DEG);
        middle(t.s);
    } else
        room();
    draw_fill(8, SPLIT_Y, LCD_W - 16, 2, true);
    note(8, SPLIT_Y, LCD_W - 16, 2);
    uint8_t rh;
    if (agni_humidity(&rh)) {
        text_t t = {0};
        tu(&t, rh, 1);
        ts(&t, " %");
        fit(t.s, 1, SPLIT_Y + 2, BAR_Y);
    }
    draw_fill(0, BAR_Y, LCD_W, 2, true);
    note(0, BAR_Y, LCD_W, 2);
    low(set, setting);
}

/* The title, and the bottom line: what Esc does on the left, what OK does on the right, as the
 * buttons lie. */
static void frame(const char *title, const char *esc, const char *ok)
{
    draw_text(&font_text, 6, 4, title);
    draw_fill(0, 32, LCD_W, 2, true);
    draw_fill(0, BOTTOM, LCD_W, 2, true);
    draw_text(&font_text, 6, BOTTOM + 8, esc);
    if (ok)
        draw_text(&font_text, LCD_W - 6 - draw_width(&font_text, ok), BOTTOM + 8, ok);
}

static void menu_screen(void)
{
    level_t *l = &stack[depth - 1];
    const uint8_t n = count(l->m);
    const row_t *chosen = row_at(l->m, l->sel);
    const char *ok;

    if (l->sel < l->top)
        l->top = l->sel;
    if (l->sel >= l->top + ROWS)
        l->top = (uint8_t)(l->sel - ROWS + 1);
    for (uint8_t i = 0; i < ROWS && l->top + i < n; i++) {
        const row_t *r = row_at(l->m, (uint8_t)(l->top + i));
        const int y = TOP + i * ROW_H;
        int16_t v[7];
        text_t t;
        const bool mine = r == chosen;
        if (mine && editing)
            memcpy(v, val, sizeof v);
        else
            load(r, v);
        value(r, v, &t);
        draw_text(&font_text, 6, y + TEXT_DY, r->label);
        const int x = LCD_W - 6 - draw_width(&font_text, t.s);
        draw_text(&font_text, x, y + TEXT_DY, t.s);
        if (mine && !editing)
            draw_invert(0, y, LCD_W, ROW_H);
        if (mine && editing) {
            const int a = x + width_n(&font_text, t.s, t.from[field]);
            const int b = x + width_n(&font_text, t.s, t.to[field]);
            draw_invert(a - 2, y + 2, b - a + 4, ROW_H - 4);
        }
    }
    text_t title = {0};
    if (editing && chosen->kind == K_HOLIDAY) {  /* the day it ends, as its days are changed */
        const uint32_t end = local(port_clock()) / 86400u + (uint32_t)val[0];
        ts(&title, "to ");
        ts(&title, targets[(end + 5u) % 7u]);  /* 1 January 2000 was a Saturday */
        tc(&title, ' ');
        day_month(&title, end * 86400u);
    }
    if (editing)
        ok = chosen->kind == K_RESET ? "OK reset" : field + 1 < fields ? "OK next"
           : chosen->kind == K_HOLIDAY ? "OK start" : "OK keep";
    else if (chosen->kind == K_SHOW || (chosen->kind == K_HOLIDAY && !clock_known()))
        ok = NULL;
    else if (chosen->kind == K_JOIN)
        ok = "OK join";
    else if (chosen->kind == K_RESET)
        ok = "OK reset";
    else if (chosen->kind == K_MENU || chosen->kind == K_PROGRAM || chosen->kind == K_DAY
             || chosen->kind == K_LIST)
        ok = "OK open";
    else
        ok = "OK set";
    frame(title.n ? title.s : l->m->title, "Esc back", ok);
}

/* The week's screen (PRINCIPLE.md, The display): the days on top with each day's program under
 * it, the day or the days chosen framed; the program, the change's number, its time and its sun
 * or moon, large; and the day under its hours, a column from each half hour the sun holds and a
 * dash from each the moon does, the change's own half hour marked below. The part the arrows
 * change is turned over. */
#define DAY_W (LCD_W / 7)
#define DAYS_X ((LCD_W - 7 * DAY_W) / 2)
#define NAMES_Y 32
#define UNDER_Y 61
#define CHANGE_Y 73
#define HOURS_Y 138
#define COLUMN_Y 166
#define COLUMN_H 30
#define DASH_H 4

static void day_screen(void)
{
    static const char *const h24[] = {"0", "6", "12", "18", "24"};
    static const char *const h12[] = {"12", "6AM", "12PM", "6PM", "12"};
    const bool twelve = st()[S_HOURS] != 0;
    const uint8_t first = days_first(), p = ws[S_WEEK + first];
    change_t day[OWN_PER_DAY];
    programs_day(ws, p, day);
    const change_t *c = &day[change];
    const bool used = c->minute != CHANGE_NONE;
    const unsigned hour = used ? c->minute / 60u : 0;
    const font_t *f = &font_change;
    const int two = 2 * draw_width(f, "0"), half = draw_width(&font_text, "AM");
    const char n[2] = {(char)('1' + change), '\0'};
    text_t name = {0}, hh = {0}, mm = {0};
    const int gap = twelve ? 10 : 18, before = twelve ? 6 : 12;  /* AM and PM take the room */
    int at[6][2] = {{0}};  /* each part's place across: from, and its width */

    const int dx = DAYS_X + first * DAY_W + 3, dw = days_count() * DAY_W - 6;
    draw_fill(dx, 1, dw, 28, true);  /* the frame of the day or the days chosen */
    draw_fill(dx + 2, 3, dw - 4, 24, false);
    for (uint8_t d = 0; d < 7; d++) {
        const char s[2] = {(char)('1' + d), '\0'};
        const char *of = names[ws[S_WEEK + d]];
        const int x = DAYS_X + d * DAY_W;
        draw_text(&font_row, x + (DAY_W - draw_width(&font_row, s)) / 2, 5, s);
        draw_text(&font_text, x + (DAY_W - draw_width(&font_text, of)) / 2, NAMES_Y, of);
    }
    draw_fill(0, UNDER_Y, LCD_W, 2, true);

    ts(&name, names[p]);
    tc(&name, '-');
    if (used) {
        tu(&hh, twelve ? (hour % 12 ? hour % 12 : 12) : hour, twelve ? 1 : 2);
        tu(&mm, c->minute % 60u, 2);
    } else {
        ts(&hh, "--");
        ts(&mm, "--");
    }
    int x = (LCD_W - draw_width(f, name.s) - draw_width(f, n) - gap - two - draw_width(f, ":")
             - two - (twelve ? 3 + half : 0) - before - SYMBOL_SIZE) / 2;
    x = draw_text(f, x, CHANGE_Y, name.s);
    at[F_CHANGE][0] = x;
    at[F_CHANGE][1] = draw_width(f, n);
    x = draw_text(f, x, CHANGE_Y, n) + gap;
    at[F_HOUR][0] = x;  /* the hours end at the colon, the dashes stand in the middle */
    draw_text(f, x + (two - draw_width(f, hh.s)) / (used ? 1 : 2), CHANGE_Y, hh.s);
    x = draw_text(f, x + two, CHANGE_Y, ":");
    at[F_MINUTE][0] = x;
    draw_text(f, x + (two - draw_width(f, mm.s)) / 2, CHANGE_Y, mm.s);
    x += two;
    at[F_HOUR][1] = at[F_MINUTE][1] = two;
    if (twelve) {  /* AM or PM smaller, on the same baseline, as by the clock */
        if (used)
            draw_text(&font_text, x + 3, CHANGE_Y + f->baseline - font_text.baseline,
                      hour < 12 ? "AM" : "PM");
        x += 3 + half;
    }
    at[F_MARK][0] = x + before;
    at[F_MARK][1] = SYMBOL_SIZE;
    if (used)
        draw_symbol(x + before, CHANGE_Y + (f->height - SYMBOL_SIZE) / 2,
                    c->value == VALUE_SUN ? SYM_SUN : SYM_MOON);
    if (part == F_DAY)
        draw_invert(dx + 3, 4, dw - 6, 22);
    else if (part == F_PROGRAM)
        draw_invert(dx, NAMES_Y, dw, UNDER_Y - NAMES_Y - 2);
    else
        draw_invert(at[part][0] - 2, CHANGE_Y - 4, at[part][1] + 4, f->height + 8);

    for (int k = 0; k < 5; k++) {  /* the hours: the ends at the day's ends, the rest centred */
        const char *s = (twelve ? h12 : h24)[k];
        const int w = draw_width(&font_text, s), mid = TICKS_X + k * 12 * TICK;
        draw_text(&font_text, k == 0 ? mid : k == 4 ? mid - w : mid - w / 2, HOURS_Y, s);
    }
    programs_week(ws, &work);
    for (uint8_t h = 0; h < PER_DAY; h++) {
        if (programs_sun(&work, first, h))
            draw_fill(TICKS_X + h * TICK, COLUMN_Y, TICK - 1, COLUMN_H, true);
        else
            draw_fill(TICKS_X + h * TICK, COLUMN_Y + COLUMN_H - DASH_H, TICK - 1, DASH_H, true);
    }
    if (used)
        draw_fill(TICKS_X + c->minute / 30 * TICK, COLUMN_Y + COLUMN_H + 3, TICK - 1, 3, true);
    draw_fill(0, BOTTOM, LCD_W, 2, true);
    draw_text(&font_text, 6, BOTTOM + 8, changed ? "Esc keep" : "Esc back");
    draw_text(&font_text, LCD_W - 6 - draw_width(&font_text, "OK next"), BOTTOM + 8, "OK next");
}

static void list_screen(void)
{
    static const char *const titles[] = {"Events ", "Dips "};
    const unsigned n = list_count();
    text_t title = {0}, t;

    if (list_sel < list_top)
        list_top = list_sel;
    if (list_sel >= list_top + ROWS)
        list_top = (uint16_t)(list_sel - ROWS + 1);
    if (!n) {
        const bool none = list == LIST_GATEWAY && programs_empty(agni_gateway());
        draw_text(&font_text, 6, TOP + TEXT_DY, none ? (prog == RUNS_Z ? "Z empty" : "T empty")
                                          : list == LIST_GATEWAY ? "no changes" : "none");
    }
    for (unsigned i = 0; i < ROWS && list_top + i < n; i++) {
        const int y = TOP + (int)i * ROW_H;
        list_row(list_top + i, n, &t);
        draw_text(&font_text, 6, y + TEXT_DY, t.s);
        if (list_top + i == list_sel)
            draw_invert(0, y, LCD_W, ROW_H);
    }
    if (list == LIST_GATEWAY) {
        ts(&title, running[prog]);
        tc(&title, ' ');
        ts(&title, days[weekday]);
    } else {
        ts(&title, titles[list]);
        const uint32_t utc = n ? list_row(list_sel, n, &t) : 0;
        if (utc)
            date(&title, utc);  /* the chosen row's date */
    }
    frame(title.s, "Esc back", list == LIST_GATEWAY ? "OK next" : NULL);
}

/* The network's setup code, Matter's, as phones scan it: its QR code at 5 dots a module with
 * four modules of light around it, and its 11 digits in groups of 4, 3 and 4. */
#define QR_PX 5
#define QR_X (4 * QR_PX)
#define QR_Y (TOP + (BOTTOM - TOP - QR_SIZE * QR_PX) / 2)
#define CODE_X (QR_X + QR_SIZE * QR_PX + 4 * QR_PX)

static void code_screen(void)
{
    static const uint8_t groups[3][2] = {{0, 4}, {4, 3}, {7, 4}};
    const char *qr, *manual;
    uint8_t m[QR_SIZE][QR_ROW];

    if (port_network_code(&qr, &manual)) {
        if (qr_make(qr, m))
            for (int y = 0; y < QR_SIZE; y++)
                for (int x = 0; x < QR_SIZE; x++)
                    if (m[y][x / 8] >> x % 8 & 1u)
                        draw_fill(QR_X + x * QR_PX, QR_Y + y * QR_PX, QR_PX, QR_PX, true);
        if (strlen(manual) == 11u)
            for (int g = 0; g < 3; g++) {
                char s[6];
                memcpy(s, manual + groups[g][0], groups[g][1]);
                s[groups[g][1]] = g < 2 ? '-' : '\0';
                s[groups[g][1] + 1] = '\0';
                draw_text(&font_text, CODE_X + (LCD_W - CODE_X - draw_width(&font_text, s)) / 2,
                          TOP + (BOTTOM - TOP) / 2 - ROW_H * 3 / 2 + g * ROW_H + TEXT_DY, s);
            }
    }
    frame("Join", "Esc back", NULL);
}

static void redraw(void)
{
    draw_clear();
    switch (screen) {
    case MAIN: main_screen(); break;
    case MENU: menu_screen(); break;
    case DAY: day_screen(); break;
    case CODE: code_screen(); break;
    default: list_screen(); break;
    }
    draw_flush(blinking || identify_on);
}

/* What ends with time: the light, the menu after 30 s, the blink, the window's sign. */
static void expire(uint32_t ms)
{
    if (lit && due(light_until, ms)) {
        lit = false;
        port_light(0);
    }
    if (previewing && due(preview_until, ms)) {
        previewing = false;
        if (!alarms_ringing())
            port_piezo(0, 0, RING_LIGHT_OFF);
    }
    if (screen != MAIN && ((screen != CODE && due(last_press + IDLE, ms))
                           || st()[S_RIGHTS] != RIGHTS_FREE))
        go_main();  /* the setup code stays until the unit joins or Esc */
    if (blinking && due(blink_until, ms))
        blinking = false;
    if (identify_until && due(identify_until, ms))
        identify_until = 0;
    if (!identify_until)
        identify_on = false;
    else if (due(identify_at, ms)) {
        identify_on = !identify_on;
        identify_at = ms + IDENTIFY;
    }
    if (screen == CODE && port_network_joined())
        screen = MENU;  /* the row shows the network joined */
    if (set_until && (due(set_until, ms) || screen != MAIN))
        set_until = 0;
    if (!frames_window())
        bt_run = false;
    else if (!bt_run || due(bt_at, ms)) {
        bt_on = !bt_run || !bt_on;
        bt_run = true;
        bt_at = ms + BT_BLINK;
    }
}

static void soonest(uint32_t t, uint32_t ms, uint32_t *best)
{
    int32_t d = (int32_t)(t - ms);
    if (d < 1)
        d = 1;
    if (!*best || (uint32_t)d < *best)
        *best = (uint32_t)d;
}

static void schedule(uint32_t ms)
{
    uint32_t best = 0;
    if ((held & BUTTON_MENU) && menu_hold == 1)
        soonest(menu_from + HOLD_PHONE, ms, &best);
    if ((held & BUTTON_MENU) && menu_hold == 2)
        soonest(menu_from + HOLD_OFF, ms, &best);
    if ((held & BUTTON_FUNCTION) && !function_done)
        soonest(function_from + HOLD_VALUES, ms, &best);
    if ((held & BUTTON_RESET) && !reset_done)
        soonest(reset_from + HOLD_RESET, ms, &best);
    if (held & ARROWS)
        soonest(repeat_at, ms, &best);
    if (lit)
        soonest(light_until, ms, &best);
    if (blinking)
        soonest(blink_until, ms, &best);
    if (identify_until) {
        soonest(identify_at, ms, &best);
        soonest(identify_until, ms, &best);
    }
    if (screen != MAIN && screen != CODE)
        soonest(last_press + IDLE, ms, &best);
    if (bt_run)
        soonest(bt_at, ms, &best);
    if (set_until)
        soonest(set_until, ms, &best);
    if (previewing)
        soonest(preview_until, ms, &best);
    if (hush && snoozed)
        soonest(hush_from + HOLD_STOP, ms, &best);
    port_wake_in(best);
}

void ui_start(void)
{
    asleep = editing = lit = blinking = bt_run = identify_on = false;
    identify_until = 0;
    held = menu_hold = 0;
    set_until = 0;
    hush = snoozed = previewing = false;
    screen = MAIN;
    depth = 0;
    minute_shown = port_clock() / 60u;
    port_light(0);
    draw_start();
    redraw();
    schedule(port_ms());
}

void ui_buttons(uint8_t now)
{
    const uint32_t ms = port_ms();
    const uint8_t *s = st();
    const uint8_t down = (uint8_t)(now & ~held), up = (uint8_t)(held & ~now);

    if (asleep) {  /* the front off: the reset button alone, which lies behind the cells' cover */
        held = (uint8_t)(now & BUTTON_RESET);
        if (down & BUTTON_RESET) {
            reset_from = ms;
            reset_done = false;
        }
        if (held && !reset_done && due(reset_from + HOLD_RESET, ms)) {
            reset_done = true;
            agni_factory_reset();
        }
        port_wake_in(held && !reset_done ? reset_from + HOLD_RESET - ms : 0);
        return;
    }
    if (down && alarms_ringing()) {  /* a press snoozes the alarm, or stops it, and nothing else */
        snoozed = alarms_snooze();
        hush_from = ms;
        hush = true;
    }
    if (hush) {
        held = now;
        hush = now != 0;
        if (snoozed && (!hush || due(hush_from + HOLD_STOP, ms))) {
            if (hush)
                alarms_stop();  /* held 2 s: no snooze */
            snoozed = false;
        }
        if (down)
            light(ms);
        expire(ms);
        redraw();
        schedule(ms);
        return;
    }
    held = now;
    if (down) {
        last_press = ms;
        light(ms);
    }
    if (down & BUTTON_MENU) {
        menu_hold = 1;
        menu_from = ms;
    }
    if ((held & BUTTON_MENU) && menu_hold == 1 && due(menu_from + HOLD_PHONE, ms))
        menu_hold = 2;  /* the Bluetooth sign shows */
    if ((held & BUTTON_MENU) && menu_hold == 2 && due(menu_from + HOLD_OFF, ms)) {
        menu_hold = 3;
        regulate_off(!regulate_is_off());
        go_main();
    }
    if (up & BUTTON_MENU) {
        if (menu_hold == 1) {  /* a short press */
            if (screen != MAIN)
                go_main();
            else if (s[S_RIGHTS] == RIGHTS_FREE)
                push(&main_menu);
        } else if (menu_hold == 2)
            frames_open();
        menu_hold = 0;
    }
    if (down & BUTTON_FUNCTION) {
        function_from = ms;
        function_done = false;
    }
    /* held 5 s: its values in the menu, where the buttons are free; let go after 2 s: the raise,
     * with the buttons locked too */
    if ((held & BUTTON_FUNCTION) && !function_done && due(function_from + HOLD_VALUES, ms)
        && (port_fitted() & FITTED_FUNCTION) && s[S_RIGHTS] == RIGHTS_FREE) {
        function_done = true;
        go_main();
        push(&function);
    }
    if ((up & BUTTON_FUNCTION) && !function_done && due(function_from + HOLD_FUNCTION, ms)) {
        function_done = true;
        if ((port_fitted() & FITTED_FUNCTION) && s[S_FUNCTION]) {
            agni_raise();
            if (screen == MAIN)
                set_until = (ms + SET_SHOW) | 1u;  /* the raised temperature shown */
        }
    }
    if (down & BUTTON_RESET) {
        reset_from = ms;
        reset_done = false;
    }
    if ((held & BUTTON_RESET) && !reset_done && due(reset_from + HOLD_RESET, ms)) {
        reset_done = true;
        agni_factory_reset();
        go_main();
    }
    const uint8_t k = (uint8_t)(down & KEYS);
    if (k) {
        key((uint8_t)(k & -k));  /* one at a time, the lowest */
        if (k & ARROWS) {
            arrow_from = ms;
            repeat_at = ms + REPEAT_FIRST;
        }
    } else if ((held & ARROWS) && due(repeat_at, ms)) {
        key(held & BUTTON_UP ? BUTTON_UP : BUTTON_DOWN);
        repeat_at = ms + (due(arrow_from + REPEAT_FAST_AFTER, ms) ? REPEAT_FAST : REPEAT_SLOW);
    }
    expire(ms);
    redraw();
    schedule(ms);
}

void ui_tick(void)
{
    const uint32_t ms = port_ms(), minute = port_clock() / 60u;

    if (asleep)
        return;
    expire(ms);
    if (minute != minute_shown) {  /* the blink's second rewrite is the minute's own */
        minute_shown = minute;
        /* weak cells save the blink */
        if (st()[S_BLINK] && screen == MAIN && cells_state() < CELLS_WEAK) {
            blinking = true;
            blink_until = ms + BLINK;
        }
    }
    redraw();
    schedule(ms);
}

void ui_identify(uint16_t seconds)
{
    const uint32_t ms = port_ms();
    identify_until = seconds ? (ms + seconds * 1000u) | 1u : 0u;
    identify_at = ms;
    if (!asleep)
        port_wake_in(1);  /* drawn at once */
}

void ui_sleep(void)
{
    asleep = true;
    lit = false;
    port_light(0);
    port_wake_in(0);
    draw_clear();
    draw_flush(false);
}
