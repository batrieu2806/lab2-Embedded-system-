#include "snake.h"
#include "lcd.h"
#include "touch.h"
#include "software_timer.h"
#include "main.h"
#include <stdlib.h>

// Use LCD backlight as "debug LED" (keep it ON once)
#define DEBUG_LED_GPIO_Port  FSMC_BLK_GPIO_Port
#define DEBUG_LED_Pin        FSMC_BLK_Pin

// ---------- UI BUTTON LAYOUT ----------
#define BTN_START_X1   40
#define BTN_START_Y1   120
#define BTN_START_X2   200
#define BTN_START_Y2   180

// D-pad buttons (bottom area)
#define BTN_UP_X1      90
#define BTN_UP_Y1      220
#define BTN_UP_X2      150
#define BTN_UP_Y2      260

#define BTN_DOWN_X1    90
#define BTN_DOWN_Y1    270
#define BTN_DOWN_X2    150
#define BTN_DOWN_Y2    310

#define BTN_LEFT_X1    40
#define BTN_LEFT_Y1    245
#define BTN_LEFT_X2    100
#define BTN_LEFT_Y2    285

#define BTN_RIGHT_X1   140
#define BTN_RIGHT_Y1   245
#define BTN_RIGHT_X2   200
#define BTN_RIGHT_Y2   285

// ---------- SNAKE GAME CONFIG ----------
// Centered 200x200 grid on 240x320 screen
#define GRID_COLS   20
#define GRID_ROWS   20
#define CELL_SIZE   10

// Top-left corner of play area
#define GRID_X0     20
#define GRID_Y0     20

typedef enum {
    DIR_UP,
    DIR_DOWN,
    DIR_LEFT,
    DIR_RIGHT
} SnakeDir;

typedef struct {
    int x;
    int y;
} Point;

#define SNAKE_MAX_LEN  (GRID_COLS * GRID_ROWS)

// ---------- STATIC STATE ----------
static uint8_t  game_started = 0;
static SnakeDir dir          = DIR_RIGHT;

static Point snake[SNAKE_MAX_LEN];
static int   snake_len = 3;
static Point food;

static uint32_t last_move_tick = 0;   // for movement timing (ms)

// ---------- HELPERS ----------
static uint8_t inRect(uint16_t x, uint16_t y,
                      uint16_t x1, uint16_t y1,
                      uint16_t x2, uint16_t y2)
{
    return (x >= x1 && x <= x2 && y >= y1 && y <= y2);
}

static void draw_cell(int gx, int gy, uint16_t color)
{
    uint16_t x1 = GRID_X0 + gx * CELL_SIZE;
    uint16_t y1 = GRID_Y0 + gy * CELL_SIZE;
    uint16_t x2 = x1 + CELL_SIZE;
    uint16_t y2 = y1 + CELL_SIZE;
    lcd_Fill(x1, y1, x2, y2, color);
}

static void draw_grid_background(void)
{
    // Clear play area
    lcd_Fill(GRID_X0, GRID_Y0,
             GRID_X0 + GRID_COLS * CELL_SIZE,
             GRID_Y0 + GRID_ROWS * CELL_SIZE,
             BLACK);

    // Optional border
    lcd_DrawRectangle(GRID_X0, GRID_Y0,
                      GRID_X0 + GRID_COLS * CELL_SIZE,
                      GRID_Y0 + GRID_ROWS * CELL_SIZE,
                      WHITE);
}

// random food position not on snake
static void spawn_food(void)
{
    while (1) {
        food.x = rand() % GRID_COLS;
        food.y = rand() % GRID_ROWS;

        uint8_t ok = 1;
        for (int i = 0; i < snake_len; i++) {
            if (snake[i].x == food.x && snake[i].y == food.y) {
                ok = 0;
                break;
            }
        }
        if (ok) break;
    }
}

// reset snake state
static void reset_game(void)
{
    snake_len = 3;
    snake[0].x = GRID_COLS / 2;
    snake[0].y = GRID_ROWS / 2;
    snake[1].x = snake[0].x - 1;
    snake[1].y = snake[0].y;
    snake[2].x = snake[1].x - 1;
    snake[2].y = snake[1].y;

    dir = DIR_RIGHT;
    draw_grid_background();
    spawn_food();
}

// redraw snake + food
static void draw_game_objects(void)
{
    // clear grid first
    draw_grid_background();

    // draw food
    draw_cell(food.x, food.y, RED);

    // draw snake
    for (int i = 0; i < snake_len; i++) {
        draw_cell(snake[i].x, snake[i].y, GREEN);
    }
}

// handle one movement step
static void snake_step(void)
{
    // move body from tail to head
    for (int i = snake_len - 1; i > 0; i--) {
        snake[i] = snake[i - 1];
    }

    // move head
    if (dir == DIR_UP)        snake[0].y--;
    else if (dir == DIR_DOWN) snake[0].y++;
    else if (dir == DIR_LEFT) snake[0].x--;
    else if (dir == DIR_RIGHT)snake[0].x++;

    // check wall collision
    if (snake[0].x < 0 || snake[0].x >= GRID_COLS ||
        snake[0].y < 0 || snake[0].y >= GRID_ROWS) {

        lcd_ShowStr(30, 30, "Game Over (wall)", RED, BLACK, 16, 0);
        game_started = 0;
        return;
    }

    // check self collision
    for (int i = 1; i < snake_len; i++) {
        if (snake[i].x == snake[0].x && snake[i].y == snake[0].y) {
            lcd_ShowStr(30, 50, "Game Over (self)", RED, BLACK, 16, 0);
            game_started = 0;
            return;
        }
    }

    // check food
    if (snake[0].x == food.x && snake[0].y == food.y) {
        if (snake_len < SNAKE_MAX_LEN)
            snake_len++;
        spawn_food();
    }

    draw_game_objects();
}

// draw menu screen with start
static void draw_menu(void)
{
    lcd_Clear(BLACK);   // FULL SCREEN CLEAR

    lcd_ShowStr(40, 40, "Snake Game", WHITE, BLACK, 24, 1);
    lcd_ShowStr(10, 80, "Touch START to play", WHITE, BLACK, 16, 0);

    // Start button
    lcd_Fill(BTN_START_X1, BTN_START_Y1, BTN_START_X2, BTN_START_Y2, GBLUE);
    lcd_ShowStr(85, 135, "START", WHITE, GBLUE, 24, 1);
}

// draw control buttons + board (play mode)
static void draw_controls(void)
{
    lcd_Clear(BLACK);         // FULL SCREEN CLEAR
    draw_grid_background();   // draw board

    // Up
    lcd_Fill(BTN_UP_X1, BTN_UP_Y1, BTN_UP_X2, BTN_UP_Y2, GBLUE);
    lcd_ShowStr(BTN_UP_X1 + 20, BTN_UP_Y1 + 5, "UP", WHITE, GBLUE, 16, 1);

    // Down
    lcd_Fill(BTN_DOWN_X1, BTN_DOWN_Y1, BTN_DOWN_X2, BTN_DOWN_Y2, GBLUE);
    lcd_ShowStr(BTN_DOWN_X1 + 10, BTN_DOWN_Y1 + 5, "DOWN", WHITE, GBLUE, 16, 1);

    // Left
    lcd_Fill(BTN_LEFT_X1, BTN_LEFT_Y1, BTN_LEFT_X2, BTN_LEFT_Y2, GBLUE);
    lcd_ShowStr(BTN_LEFT_X1 + 5, BTN_LEFT_Y1 + 5, "LEFT", WHITE, GBLUE, 16, 1);

    // Right
    lcd_Fill(BTN_RIGHT_X1, BTN_RIGHT_Y1, BTN_RIGHT_X2, BTN_RIGHT_Y2, GBLUE);
    lcd_ShowStr(BTN_RIGHT_X1 + 5, BTN_RIGHT_Y1 + 5, "RIGHT", WHITE, GBLUE, 16, 1);

}

// ---------- PUBLIC FUNCTIONS ----------

void snake_init(void)
{
    // backlight ON
    HAL_GPIO_WritePin(DEBUG_LED_GPIO_Port, DEBUG_LED_Pin, GPIO_PIN_SET);

    game_started   = 0;
    last_move_tick = HAL_GetTick();

    draw_menu();
}

void snake_tick(void)
{
    // 1. Scan touch (same style as your working draw.c)
    touch_Scan();

    if (touch_IsTouched()) {
        uint16_t x = touch_GetX();
        uint16_t y = touch_GetY();

        if (!game_started) {
            // MENU: wait for START
            if (inRect(x, y, BTN_START_X1, BTN_START_Y1, BTN_START_X2, BTN_START_Y2)) {
                game_started = 1;
                reset_game();
                draw_controls();
                draw_game_objects();
            }
        } else {
            // PLAY: check direction buttons
            if (inRect(x, y, BTN_UP_X1, BTN_UP_Y1, BTN_UP_X2, BTN_UP_Y2) &&
                dir != DIR_DOWN) {
                dir = DIR_UP;
            } else if (inRect(x, y, BTN_DOWN_X1, BTN_DOWN_Y1, BTN_DOWN_X2, BTN_DOWN_Y2) &&
                       dir != DIR_UP) {
                dir = DIR_DOWN;
            } else if (inRect(x, y, BTN_LEFT_X1, BTN_LEFT_Y1, BTN_LEFT_X2, BTN_LEFT_Y2) &&
                       dir != DIR_RIGHT) {
                dir = DIR_LEFT;
            } else if (inRect(x, y, BTN_RIGHT_X1, BTN_RIGHT_Y1, BTN_RIGHT_X2, BTN_RIGHT_Y2) &&
                       dir != DIR_LEFT) {
                dir = DIR_RIGHT;
            }
        }
    }

    // 2. Move snake every 150 ms when game running
    if (game_started) {
        uint32_t now = HAL_GetTick();
        if (now - last_move_tick >= 150) {
            last_move_tick = now;
            snake_step();
        }
    }

    // small pause like your working touch-debug code
    HAL_Delay(50);
}
