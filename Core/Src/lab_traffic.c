#include "lab_traffic.h"
#include "lcd.h"
#include "button.h"
#include "stm32f4xx_hal.h"
#include <stdio.h>
#include <string.h>

/* ----------------------- Button mapping -----------------------
 * Change these indices to match your matrix (0..15).
 * BTN_MODE : cycle Mode 1->2->3->4->1
 * BTN_UP   : increase selected timing (1..99)
 * BTN_OK   : confirm timing and return to NORMAL
 */
#define BTN_MODE   0
#define BTN_UP     1
#define BTN_OK     2

/* ----------------------- Modes ----------------------- */
typedef enum {
    MODE_NORMAL = 1,
    MODE_EDIT_RED = 2,
    MODE_EDIT_GREEN = 3,
    MODE_EDIT_YEL = 4
} Mode;

typedef enum {
    A_RED__B_GREEN = 0,
    A_RED__B_YELLOW,
    A_GREEN__B_RED,
    A_YELLOW__B_RED
} State;


volatile uint8_t TRAF_T_RED   = 5; 
volatile uint8_t TRAF_T_GREEN = 5;
volatile uint8_t TRAF_T_YEL   = 2; 

static Mode  mode = MODE_NORMAL;
static State state = A_RED__B_GREEN;

static uint32_t phase_start_ms = 0;
static uint8_t  seconds_left   = 0; 
static uint8_t  phase_duration = 0;

extern uint16_t button_count[16]; 

static const int AX = 60;
static const int BX = 180;
static const int RY = 60;
static const int YY = 110;
static const int GY = 160;
static const int RAD = 16;

static void draw_header(void);
static void draw_scene(void);
static void draw_timer(void);
static void draw_edit_screen(const char* label, uint8_t value, uint8_t blink_on);
static void next_phase(void);
static void set_phase(State s, uint8_t duration_sec);
static uint8_t pressed(uint8_t idx);


static uint8_t pressed(uint8_t idx)
{
    if (idx > 15) return 0;
    if (button_count[idx] == 1) {
        return 1;
    }
    return 0;
}

static void set_phase(State s, uint8_t duration_sec)
{
    state = s;
    phase_duration = duration_sec;
    seconds_left   = duration_sec;
    phase_start_ms = HAL_GetTick();
    draw_scene();
    draw_timer();
}

static void next_phase(void)
{
    switch (state) {
    case A_RED__B_GREEN:
        set_phase(A_RED__B_YELLOW, TRAF_T_YEL);
        break;
    case A_RED__B_YELLOW:
        set_phase(A_GREEN__B_RED,  TRAF_T_GREEN);
        break;
    case A_GREEN__B_RED:
        set_phase(A_YELLOW__B_RED, TRAF_T_YEL);
        break;
    case A_YELLOW__B_RED:
    default:
        set_phase(A_RED__B_GREEN,  TRAF_T_GREEN);
        break;
    }
}


static void draw_header(void)
{
    lcd_Fill(0, 0, 239, 30, WHITE);
    char line[32];

    const char* m =
        (mode == MODE_NORMAL)    ? "Mode: NORMAL" :
        (mode == MODE_EDIT_RED)  ? "Mode: EDIT RED" :
        (mode == MODE_EDIT_GREEN)? "Mode: EDIT GREEN" :
                                   "Mode: EDIT YELLOW";

    snprintf(line, sizeof(line), "%s", m);
    lcd_ShowStr(8, 8, line, BLUE, WHITE, 16, 1);
}

static void draw_light(int x, int y, uint16_t on_color, int on)
{
    // Off: outline gray, filled WHITE
    if (on) {
        lcd_DrawCircle(x, y, on_color, RAD, 1);
        lcd_DrawCircle(x, y, BLACK, RAD, 0);
    } else {
        lcd_DrawCircle(x, y, WHITE, RAD, 1);
        lcd_DrawCircle(x, y, LGRAY, RAD, 0);
    }
}

static void draw_scene(void)
{
    // Clear the light area
    lcd_Fill(0, 30, 239, 210, WHITE);

    lcd_ShowStr(AX - 20, 35, "A", BLACK, WHITE, 16, 1);
    lcd_ShowStr(BX - 20, 35, "B", BLACK, WHITE, 16, 1);

    int a_r=0,a_y=0,a_g=0,b_r=0,b_y=0,b_g=0;

    switch (state) {
    case A_RED__B_GREEN:  a_r=1; b_g=1; break;
    case A_RED__B_YELLOW: a_r=1; b_y=1; break;
    case A_GREEN__B_RED:  a_g=1; b_r=1; break;
    case A_YELLOW__B_RED: a_y=1; b_r=1; break;
    }

    draw_light(AX, RY, RED,    a_r);
    draw_light(AX, YY, YELLOW, a_y);
    draw_light(AX, GY, GREEN,  a_g);

    draw_light(BX, RY, RED,    b_r);
    draw_light(BX, YY, YELLOW, b_y);
    draw_light(BX, GY, GREEN,  b_g);
}

static void draw_timer(void)
{
    lcd_Fill(0, 210, 239, 319, WHITE);

    char line[32];
    const char* sname =
        (state == A_RED__B_GREEN)  ? "A:R  B:G" :
        (state == A_RED__B_YELLOW) ? "A:R  B:Y" :
        (state == A_GREEN__B_RED)  ? "A:G  B:R" :
                                     "A:Y  B:R";

    snprintf(line, sizeof(line), "%s  |  %2us left", sname, (unsigned)seconds_left);
    lcd_ShowStr(8, 220, line, BLACK, WHITE, 16, 1);

    snprintf(line, sizeof(line), "Cfg G=%u Y=%u R=%u",
             (unsigned)TRAF_T_GREEN, (unsigned)TRAF_T_YEL, (unsigned)TRAF_T_RED);
    lcd_ShowStr(8, 240, line, GRAY, WHITE, 16, 1);
}

static void draw_edit_screen(const char* label, uint8_t value, uint8_t blink_on){

    lcd_Clear(WHITE);
    lcd_StrCenter(0, 10, label, BLUE, WHITE, 16, 1);

    lcd_StrCenter(0, 70, "Use UP to increase", BLACK, WHITE, 16, 1);
    lcd_StrCenter(0, 90, "Press OK to confirm", BLACK, WHITE, 16, 1);

    lcd_Fill(40, 130, 200, 180, LGRAY);
    char buf[32];
    snprintf(buf, sizeof(buf), "%s = %02u s", label, (unsigned)value);
    if (blink_on) {
        lcd_StrCenter(0, 145, buf, BLACK, LGRAY, 16, 1);
    }
}

void Traffic_init(void)
{
    mode = MODE_NORMAL;

    set_phase(A_RED__B_GREEN, TRAF_T_GREEN);

    draw_header();
    draw_scene();
    draw_timer();
}

void Traffic_loop(void)
{
    button_Scan();

    // Mode cycling
    if (pressed(BTN_MODE)) {
        if (mode == MODE_NORMAL)      mode = MODE_EDIT_RED;
        else if (mode == MODE_EDIT_RED)   mode = MODE_EDIT_GREEN;
        else if (mode == MODE_EDIT_GREEN) mode = MODE_EDIT_YEL;
        else                               mode = MODE_NORMAL;

        draw_header();
        if (mode == MODE_NORMAL) {
            draw_scene();
            draw_timer();
        }
    }

    if (mode == MODE_NORMAL) {
        uint32_t now = HAL_GetTick();
        uint32_t elapsed_ms = now - phase_start_ms;

        uint8_t remain = 0;
        if (elapsed_ms < (uint32_t)phase_duration * 1000U) {
            uint32_t remaining_ms = (uint32_t)phase_duration * 1000U - elapsed_ms;
            remain = (remaining_ms + 999U) / 1000U;  // ceil
        } else {
            remain = 0;
        }

        if (remain != seconds_left) {
            seconds_left = remain;
            draw_timer();
        }

        if (elapsed_ms >= (uint32_t)phase_duration * 1000U) {
            next_phase();
            draw_header();
        }

        return;
    }

    static uint32_t last_blink = 0;
    static uint8_t  blink_on   = 1;
    uint32_t now = HAL_GetTick();
    if (now - last_blink >= 500) { // 2Hz
        last_blink = now;
        blink_on = !blink_on;
    }

    if (mode == MODE_EDIT_RED) {

        if (pressed(BTN_UP)) {
            if (TRAF_T_RED < 99) {
                if (TRAF_T_GREEN > 1) {
                    TRAF_T_GREEN--;
                    TRAF_T_RED++;
                } else if (TRAF_T_YEL > 1) {
                    TRAF_T_YEL--;
                    TRAF_T_RED++;
                }
            }
        }
        draw_edit_screen("RED", TRAF_T_RED, blink_on);
        if (pressed(BTN_OK)) {
            if (state == A_GREEN__B_RED) {
                set_phase(A_GREEN__B_RED,  TRAF_T_GREEN);
            } else if (state == A_RED__B_GREEN) {
                set_phase(A_RED__B_GREEN,  TRAF_T_GREEN);
            } else if (state == A_YELLOW__B_RED) {
                set_phase(A_YELLOW__B_RED, TRAF_T_YEL);
            } else if (state == A_RED__B_YELLOW) {
                set_phase(A_RED__B_YELLOW, TRAF_T_YEL);
            }
            mode = MODE_NORMAL;
            draw_header();
            draw_scene();
            draw_timer();
        }
    }
    else if (mode == MODE_EDIT_GREEN) {
        if (pressed(BTN_UP)) {
            if (TRAF_T_GREEN < 99) TRAF_T_GREEN++;
        }
        draw_edit_screen("GREEN", TRAF_T_GREEN, blink_on);
        if (pressed(BTN_OK)) {
            if (state == A_GREEN__B_RED) {
                set_phase(A_GREEN__B_RED, TRAF_T_GREEN);
            } else if (state == A_RED__B_GREEN) {
                set_phase(A_RED__B_GREEN, TRAF_T_GREEN);
            }
            mode = MODE_NORMAL;
            draw_header();
            draw_scene();
            draw_timer();
        }
    }
    else if (mode == MODE_EDIT_YEL) {
        if (pressed(BTN_UP)) {
            if (TRAF_T_YEL < 99) TRAF_T_YEL++;
        }
        draw_edit_screen("YELLOW", TRAF_T_YEL, blink_on);
        if (pressed(BTN_OK)) {
            if (state == A_YELLOW__B_RED) {
                set_phase(A_YELLOW__B_RED, TRAF_T_YEL);
            } else if (state == A_RED__B_YELLOW) {
                set_phase(A_RED__B_YELLOW, TRAF_T_YEL);
            }
            mode = MODE_NORMAL;
            draw_header();
            draw_scene();
            draw_timer();
        }
    }
}
