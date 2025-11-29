// draw.c
#include "draw.h"
#include "lcd.h"
#include "touch.h"
#include "software_timer.h"
#include "main.h"

// We will use FSMC_BLK as debug "LED" (backlight)
#define DEBUG_LED_GPIO_Port  FSMC_BLK_GPIO_Port
#define DEBUG_LED_Pin        FSMC_BLK_Pin

void draw_init(void)
{
    // Assume system_init() already called:
    //  timer_init(), lcd_init(), touch_init(), touch_Adjust(), etc.

    lcd_Clear(BLACK);

    // Title and labels
    lcd_ShowStr(10, 10, "Touch Debug", WHITE, BLACK, 16, 0);

    lcd_ShowStr(10, 40, "Status:", WHITE, BLACK, 16, 0);
    lcd_ShowStr(10, 60, "X:",      WHITE, BLACK, 16, 0);
    lcd_ShowStr(10, 80, "Y:",      WHITE, BLACK, 16, 0);

    // Initial status = NO touch
    lcd_ShowStr(80, 40, "NO ", WHITE, BLACK, 16, 0);

    // Turn backlight on initially
    HAL_GPIO_WritePin(DEBUG_LED_GPIO_Port, DEBUG_LED_Pin, GPIO_PIN_SET);
}

void draw_tick(void)
{
    // Scan touchscreen (this uses TP_Scan(0) inside)
    touch_Scan();

    uint8_t touched = touch_IsTouched();

    if (touched)
    {
        uint16_t x = touch_GetX();
        uint16_t y = touch_GetY();

        // Status YES
        lcd_ShowStr(80, 40, "YES", WHITE, BLACK, 16, 0);

        // Clear the area where numbers are drawn (to avoid leftover digits)
        lcd_Fill(30, 60, 240, 100, BLACK);

        // Show X and Y (4 digits is usually enough, change len if needed)
        lcd_ShowIntNum(30, 60, x, 4, WHITE, BLACK, 16);
        lcd_ShowIntNum(30, 80, y, 4, WHITE, BLACK, 16);

    }
    else
    {
        // No touch
        lcd_ShowStr(80, 40, "NO ", WHITE, BLACK, 16, 0);

        // Clear coordinates
        lcd_Fill(30, 60, 240, 100, BLACK);
    }

    // Slow things down a bit like original code
    HAL_Delay(50);
}
