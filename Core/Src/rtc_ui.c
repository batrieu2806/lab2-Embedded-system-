#include "rtc_ui.h"

#include "stm32f4xx_hal.h"
#include "lcd.h"
#include "button.h"
#include "ds3231.h"
#include "utils.h" 

#include <string.h>


#define BLINK_PERIOD_MS       500u   
#define READ_PERIOD_MS        200u   
#define AUTO_REPEAT_DELAY_MS  2000u  
#define AUTO_REPEAT_RATE_MS    200u  
#define VIEW_REFRESH_MS        200u  
#define RING_DEFAULT_MS       5000u  


extern uint16_t button_count[16];

static inline uint8_t pressed(uint8_t idx) {
    if (idx > 15) return 0;
    return (button_count[idx] == 1);
}


__attribute__((weak)) int button_is_down(uint8_t idx) {
    (void)idx;
    return 0; /* no hold info by default */
}


typedef enum {
    MODE_VIEW = 0,
    MODE_SET,
    MODE_ALARM
} UiMode;

typedef enum {
    FLD_YEAR = 0,
    FLD_MONTH,
    FLD_DATE,
    FLD_DAY,
    FLD_HOUR,
    FLD_MIN,
    FLD_SEC,
    FLD__COUNT
} Field;

typedef struct {
    uint8_t year;   
    uint8_t month;
    uint8_t date; 
    uint8_t day;
    uint8_t hour;
    uint8_t min;
    uint8_t sec;
} TimeFields;

static UiMode   g_mode = MODE_VIEW;
static Field    g_field = FLD_YEAR;

static uint32_t g_last_blink = 0;
static uint8_t  g_blink_on   = 1;

static uint32_t g_last_read  = 0;
static uint32_t g_last_view  = 0;

static uint32_t g_up_hold_start = 0;
static uint32_t g_up_last_repeat = 0;

static uint32_t g_ring_ms = RING_DEFAULT_MS;

static struct {
    uint8_t enable;
    uint8_t hour, min, sec;
    uint8_t active;     
    uint32_t ring_until;  
} g_alarm = { .enable = 1, .hour = 7, .min = 0, .sec = 0, .active = 0 };

static TimeFields g_edit;

static inline uint32_t now_ms(void) { return HAL_GetTick(); }

static void clamp_time(TimeFields* t) {
    if (t->month < 1) t->month = 1; if (t->month > 12) t->month = 12;
    if (t->date  < 1) t->date  = 1; if (t->date  > 31) t->date  = 31;
    if (t->day   < 1) t->day   = 1; if (t->day   > 7 ) t->day   = 7;
    if (t->hour  > 23) t->hour = 0;
    if (t->min   > 59) t->min  = 0;
    if (t->sec   > 59) t->sec  = 0;
}

static void snapshot_from_ds(TimeFields* t) {
    t->year  = ds3231_year;
    t->month = ds3231_month;
    t->date  = ds3231_date;
    t->day   = ds3231_day;
    t->hour  = ds3231_hours;
    t->min   = ds3231_min;
    t->sec   = ds3231_sec;
    clamp_time(t);
}

static void write_to_ds(const TimeFields* t) {
    ds3231_Write(ADDRESS_YEAR , t->year  );
    ds3231_Write(ADDRESS_MONTH, t->month );
    ds3231_Write(ADDRESS_DATE , t->date  );
    ds3231_Write(ADDRESS_DAY  , t->day   );
    ds3231_Write(ADDRESS_HOUR , t->hour  );
    ds3231_Write(ADDRESS_MIN  , t->min   );
    ds3231_Write(ADDRESS_SEC  , t->sec   );
}

static void draw_header(void) {
    lcd_Fill(0, 0, 239, 22, BLACK);
    const char* title = (g_mode == MODE_VIEW) ? "Clock - VIEW"
                        : (g_mode == MODE_SET) ? "Clock - SET"
                        : "Clock - ALARM";
    lcd_ShowStr(6, 4, (char*)title, GREEN, BLACK, 16, 1);
}

static void draw_footer(void) {
    lcd_Fill(0, 210, 239, 319, BLACK);
    char line[40];

    /* Alarm status line */
    snprintf(line, sizeof(line), "Alarm %s %02u:%02u:%02u",
             g_alarm.enable ? "ON " : "OFF",
             (unsigned)g_alarm.hour, (unsigned)g_alarm.min, (unsigned)g_alarm.sec);
    lcd_ShowStr(8, 220, line, YELLOW, BLACK, 16, 1);

    /* Help */
    if (g_mode == MODE_VIEW) {
        lcd_ShowStr(8, 240, "MODE: switch  SET: MODE->", GRAY, BLACK, 16, 1);
        lcd_ShowStr(8, 260, "Alarm at match -> flash", GRAY, BLACK, 16, 1);
    } else if (g_mode == MODE_SET) {
        lcd_ShowStr(8, 240, "UP:+1  SAVE:next  MODE:done", GRAY, BLACK, 16, 1);
    } else { /* MODE_ALARM */
        lcd_ShowStr(8, 240, "UP:+1  SAVE:next  MODE:toggle", GRAY, BLACK, 16, 1);
    }
}

static void show2(uint16_t x, uint16_t y, uint8_t v, uint16_t fc, uint16_t bc, uint8_t size) {
    lcd_ShowIntNum(x, y, v, 2, fc, bc, size);
}

static void draw_view(const TimeFields* t) {
    lcd_Fill(0, 22, 239, 210, BLACK);

    lcd_ShowStr(20, 40,  "DD", CYAN,  BLACK, 24, 1); show2(60,  40, t->date , WHITE, BLACK, 24);
    lcd_ShowStr(100, 40, "MM", CYAN,  BLACK, 24, 1); show2(140, 40, t->month, WHITE, BLACK, 24);
    lcd_ShowStr(180, 40, "YY", CYAN,  BLACK, 24, 1); show2(208, 40, t->year , WHITE, BLACK, 24);

    lcd_ShowStr(20, 80, "DAY", MAGENTA, BLACK, 24, 1); show2(70, 80, t->day, WHITE, BLACK, 24);

    show2(40,  120, t->hour,  GREEN, BLACK, 32);
    lcd_ShowStr(72, 120, ":",  GREEN, BLACK, 32, 1);
    show2(88,  120, t->min,   GREEN, BLACK, 32);
    lcd_ShowStr(120,120, ":",  GREEN, BLACK, 32, 1);
    show2(136, 120, t->sec,   GREEN, BLACK, 32);

    if (g_alarm.active) {
        uint16_t c = (now_ms() / 200) & 1 ? RED : YELLOW;
        lcd_Fill(10, 170, 229, 200, c);
        lcd_ShowStr(60, 176, "ALARM!", BLACK, c, 24, 1);
    }
}

static void draw_edit(const TimeFields* t, uint8_t blink_field) {
    lcd_Fill(0, 22, 239, 210, BLACK);

    lcd_ShowStr(20, 40,  "DD", CYAN,  BLACK, 24, 1);
    lcd_ShowStr(100, 40, "MM", CYAN,  BLACK, 24, 1);
    lcd_ShowStr(180, 40, "YY", CYAN,  BLACK, 24, 1);

    lcd_ShowStr(20, 80, "DAY", MAGENTA, BLACK, 24, 1);

    lcd_ShowStr(72, 120, ":",  GREEN, BLACK, 32, 1);
    lcd_ShowStr(120,120, ":",  GREEN, BLACK, 32, 1);

    uint8_t on = g_blink_on || (blink_field == 0xFF);


    if (on || blink_field != FLD_DATE)  show2(60,  40, t->date , WHITE, BLACK, 24);
    if (on || blink_field != FLD_MONTH) show2(140, 40, t->month, WHITE, BLACK, 24);
    if (on || blink_field != FLD_YEAR)  show2(208, 40, t->year , WHITE, BLACK, 24);
    if (on || blink_field != FLD_DAY)   show2(70,  80, t->day  , WHITE, BLACK, 24);

    if (on || blink_field != FLD_HOUR)  show2(40,  120, t->hour, GREEN, BLACK, 32);
    if (on || blink_field != FLD_MIN)   show2(88,  120, t->min , GREEN, BLACK, 32);
    if (on || blink_field != FLD_SEC)   show2(136, 120, t->sec , GREEN, BLACK, 32);
}

static void inc_field(TimeFields* t, Field f) {
    switch (f) {
    case FLD_YEAR:  t->year  = (t->year + 1) % 100; break;
    case FLD_MONTH: t->month = (t->month % 12) + 1; break;
    case FLD_DATE:  t->date  = (t->date  % 31) + 1; break;
    case FLD_DAY:   t->day   = (t->day   % 7 ) + 1; break;
    case FLD_HOUR:  t->hour  = (t->hour  + 1) % 24; break;
    case FLD_MIN:   t->min   = (t->min   + 1) % 60; break;
    case FLD_SEC:   t->sec   = (t->sec   + 1) % 60; break;
    default: break;
    }
}

static void next_field(void) {
    g_field = (Field)((g_field + 1) % FLD__COUNT);
}

void RTCUI_SetAlarmRingMs(uint32_t ms) { g_ring_ms = (ms ? ms : 1); }
void RTCUI_SetAlarmEnable(uint8_t enable) { g_alarm.enable = (enable ? 1 : 0); }
void RTCUI_SetAlarmHMS(uint8_t h, uint8_t m, uint8_t s) {
    g_alarm.hour = (h % 24);
    g_alarm.min  = (m % 60);
    g_alarm.sec  = (s % 60);
}

void RTCUI_Init(void) {
    g_mode  = MODE_VIEW;
    g_field = FLD_YEAR;

    g_last_blink = g_last_read = g_last_view = now_ms();

    draw_header();
    draw_footer();

    ds3231_ReadTime();
    TimeFields t; snapshot_from_ds(&t);
    draw_view(&t);
}

static void handle_blink(void) {
    uint32_t t = now_ms();
    if (t - g_last_blink >= BLINK_PERIOD_MS) {
        g_last_blink = t;
        g_blink_on = !g_blink_on;
    }
}

static void handle_buttons_mode_switch(void) {
    if (pressed(BTN_MODE)) {
        if (g_mode == MODE_VIEW) {
            g_mode = MODE_SET;
            ds3231_ReadTime();
            snapshot_from_ds(&g_edit);
            g_field = FLD_YEAR;
        }
        else if (g_mode == MODE_SET) {
            g_mode = MODE_ALARM;
            g_edit.year  = ds3231_year;
            g_edit.month = ds3231_month;
            g_edit.date  = ds3231_date;
            g_edit.day   = ds3231_day;
            g_edit.hour  = g_alarm.hour;
            g_edit.min   = g_alarm.min;
            g_edit.sec   = g_alarm.sec;
            g_field = FLD_HOUR;
        }
        else {
            g_alarm.enable = !g_alarm.enable;
            g_mode = MODE_VIEW;
        }
        draw_header();
        draw_footer();
        g_last_view = 0;
    }
}

static void handle_up_repeat_start_stop(void) {
    uint32_t t = now_ms();
    int down = button_is_down(BTN_UP);

    if (down) {
        if (g_up_hold_start == 0) {
            g_up_hold_start = t;
            g_up_last_repeat = t;
        }
    } else {
        g_up_hold_start = 0;
        g_up_last_repeat = 0;
    }
}

static uint8_t up_should_step_now(void) {
    if (pressed(BTN_UP)) return 1;

    if (g_up_hold_start) {
        uint32_t t = now_ms();
        if (t - g_up_hold_start >= AUTO_REPEAT_DELAY_MS) {
            if (t - g_up_last_repeat >= AUTO_REPEAT_RATE_MS) {
                g_up_last_repeat = t;
                return 1;
            }
        }
    }
    return 0;
}

static void maybe_ring_alarm_check(void) {
    if (!g_alarm.enable) return;
    if (g_alarm.active) {
        if ((int32_t)(now_ms() - g_alarm.ring_until) >= 0) {
            g_alarm.active = 0;
        }
        return;
    }
    if (ds3231_hours == g_alarm.hour &&
        ds3231_min   == g_alarm.min  &&
        ds3231_sec   == g_alarm.sec) {
        g_alarm.active = 1;
        g_alarm.ring_until = now_ms() + g_ring_ms;
    }
}

void RTCUI_Tick(void)
{
    button_Scan();

    handle_blink();
    handle_buttons_mode_switch();
    handle_up_repeat_start_stop();

    if ((now_ms() - g_last_read) >= READ_PERIOD_MS) {
        g_last_read = now_ms();
        ds3231_ReadTime();
        maybe_ring_alarm_check();
    }

    /* FSM per-mode */
    if (g_mode == MODE_VIEW) {
        if (now_ms() - g_last_view >= VIEW_REFRESH_MS) {
            g_last_view = now_ms();
            TimeFields t; snapshot_from_ds(&t);
            draw_view(&t);
        }
        return;
    }

    if (g_mode == MODE_SET) {
        if (up_should_step_now()) {
            inc_field(&g_edit, g_field);
        }
        if (pressed(BTN_SAVE)) {
            write_to_ds(&g_edit);
            next_field();
        }

        draw_edit(&g_edit, g_field);
        return;
    }

    if (g_mode == MODE_ALARM) {
        if (up_should_step_now()) {
            if (g_field < FLD_HOUR) g_field = FLD_HOUR;
            if (g_field > FLD_SEC)  g_field = FLD_HOUR;
            inc_field(&g_edit, g_field);
        }
        if (pressed(BTN_SAVE)) {
            g_alarm.hour = g_edit.hour % 24;
            g_alarm.min  = g_edit.min  % 60;
            g_alarm.sec  = g_edit.sec  % 60;

            if (g_field == FLD_HOUR) g_field = FLD_MIN;
            else if (g_field == FLD_MIN) g_field = FLD_SEC;
            else g_field = FLD_HOUR;
        }

        TimeFields t; snapshot_from_ds(&t);
        t.hour = g_edit.hour; t.min = g_edit.min; t.sec = g_edit.sec;
        draw_edit(&t, g_field);
        return;
    }
}
