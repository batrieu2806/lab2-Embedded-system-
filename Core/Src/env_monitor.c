#include "env_monitor.h"

#include "lcd.h"
#include "sensor.h"
#include "buzzer.h"
#include "ds3231.h"
#include "uart.h"      // your RS232 helper (uart_init_rs232, uart_Rs232SendString, ...)
#include <stdio.h>

/* ----------------------------------------------------------------------
 * Configuration
 * ------------------------------------------------------------------ */

/* Your main loop should call EnvMonitor_Tick() every 50 ms */
#define ENV_TICK_MS             50U
#define TICKS_PER_SECOND        (1000U / ENV_TICK_MS)   // 20 ticks if 50 ms

/* Humidity alarm threshold (%) */
#define HUMIDITY_ALARM_PCT      70U

/* Light threshold on raw ADC value (0..4095) */
#define LIGHT_THRESHOLD_ADC     2000U

/* Buzzer: how many ticks the buzzer is ON within each 1s period */
#define ALARM_BEEP_ON_TICKS     4U     // 4 * 50 ms = 200 ms

/* ----------------------------------------------------------------------
 * Internal state
 * ------------------------------------------------------------------ */

static float    g_voltage     = 0.0f;   // V
static float    g_current     = 0.0f;   // mA
static float    g_temperature = 0.0f;   // °C
static uint8_t  g_humidity    = 0;      // %
static uint16_t g_light_raw   = 0;      // 0..4095

static uint8_t  g_alarm_active = 0;
static uint8_t  g_buzzer_on    = 0;

static uint16_t tick_counter_lcd  = 0;
static uint16_t tick_counter_uart = 0;
static uint16_t tick_counter_alarm = 0;

/* ----------------------------------------------------------------------
 * Helpers
 * ------------------------------------------------------------------ */

static void EnvMonitor_DrawStaticLabels(void)
{
    lcd_Clear(BLACK);

    // Title
    lcd_ShowStr(60,  10, "ENV MONITOR",    GREEN,  BLACK, 16, 1);

    // Left column labels
    lcd_ShowStr(10,  40, "Power (mW):",    YELLOW, BLACK, 16, 1);
    lcd_ShowStr(10,  70, "Light:",         YELLOW, BLACK, 16, 1);
    lcd_ShowStr(10, 100, "Temp (C):",      YELLOW, BLACK, 16, 1);
    lcd_ShowStr(10, 130,"Humidity (%):",   YELLOW, BLACK, 16, 1);

    // Time label at bottom
    lcd_ShowStr(10,  170, "Time:",         CYAN,   BLACK, 16, 1);
}

/* Map potentiometer ADC 0..4095 -> 0..100 % */
static uint8_t EnvMonitor_AdcToHumidity(uint16_t adc)
{
    if (adc >= 4095U) return 100U;
    return (uint8_t)((adc * 100U) / 4095U);
}

static const char* EnvMonitor_LightLevelString(void)
{
    return (g_light_raw > LIGHT_THRESHOLD_ADC) ? "Strong" : "Weak";
}

/* Read sensors and update internal variables */
static void EnvMonitor_ReadSensors(void)
{
    sensor_Read();

    g_voltage     = sensor_GetVoltage();       // V
    g_current     = sensor_GetCurrent();       // mA
    g_temperature = sensor_GetTemperature();   // C

    g_light_raw   = sensor_GetLight();

    uint16_t pot  = sensor_GetPotentiometer();
    g_humidity    = EnvMonitor_AdcToHumidity(pot);
}

/* Update LCD with latest readings */
static void EnvMonitor_UpdateLcd(void)
{
    char buf[32];

    /* Power = V * mA  (=> mW) */
    float power_mw = g_voltage * g_current;

    // Clear value area once per refresh (narrow rectangles)
    lcd_Fill(130,  40, 230,  60, BLACK);  // power
    lcd_Fill(130,  70, 230,  90, BLACK);  // light
    lcd_Fill(130, 100, 230, 120, BLACK);  // temp
    lcd_Fill(130, 130, 230, 150, BLACK);  // humidity
    lcd_Fill(70,  170, 230, 190, BLACK);  // time

    /* Power (mW) */
    snprintf(buf, sizeof(buf), "%7.1f", power_mw);
    lcd_ShowStr(130, 40, buf, WHITE, BLACK, 16, 1);

    /* Light (Strong/Weak) */
    snprintf(buf, sizeof(buf), "%-6s", EnvMonitor_LightLevelString());
    lcd_ShowStr(130, 70, buf, WHITE, BLACK, 16, 1);

    /* Temperature */
    snprintf(buf, sizeof(buf), "%5.1f", g_temperature);
    lcd_ShowStr(130, 100, buf, WHITE, BLACK, 16, 1);

    /* Humidity (%) */
    snprintf(buf, sizeof(buf), "%3u", (unsigned)g_humidity);
    lcd_ShowStr(130, 130, buf, WHITE, BLACK, 16, 1);

    /* Time from DS3231 */
    ds3231_ReadTime();
    snprintf(buf, sizeof(buf), "%02u:%02u:%02u",
             (unsigned)ds3231_hours,
             (unsigned)ds3231_min,
             (unsigned)ds3231_sec);
    lcd_ShowStr(70, 170, buf, CYAN, BLACK, 16, 1);
}

/* Manage alarm state and buzzer pattern */
static void EnvMonitor_UpdateAlarm(void)
{
    /* Alarm active if humidity > threshold */
    g_alarm_active = (g_humidity > HUMIDITY_ALARM_PCT) ? 1U : 0U;

    if (!g_alarm_active)
    {
        /* No alarm: ensure buzzer is off & reset counters */
        if (g_buzzer_on)
        {
            buzzer_SetVolume(0);
            g_buzzer_on = 0;
        }
        tick_counter_alarm = 0;
        return;
    }

    /* Alarm active: beep every 1s, buzzer on only for ALARM_BEEP_ON_TICKS */
    tick_counter_alarm++;

    if (tick_counter_alarm == 1)
    {
        /* Start of 1s window: turn buzzer on */
        buzzer_SetVolume(50);     // 50% volume
        g_buzzer_on = 1;
    }
    else if (tick_counter_alarm == ALARM_BEEP_ON_TICKS)
    {
        /* Turn off after some ticks */
        buzzer_SetVolume(0);
        g_buzzer_on = 0;
    }

    if (tick_counter_alarm >= TICKS_PER_SECOND)
    {
        tick_counter_alarm = 0;
    }
}

/* Send data to PC every 1s via RS232 */
static void EnvMonitor_SendDataPc(void)
{
    static char buf[200];

    tick_counter_uart++;
    if (tick_counter_uart < TICKS_PER_SECOND)
        return;

    tick_counter_uart = 0;

    if (g_alarm_active)
    {
        /* Alarm message every 1s */
        snprintf(buf, sizeof(buf),
                 "ALARM! Humidity=%u%% > %u%%\r\n",
                 (unsigned)g_humidity,
                 (unsigned)HUMIDITY_ALARM_PCT);
        uart_Rs232SendString(buf);
    }
    else
    {
        /* Normal status message every 1s */
        float power_mw = g_voltage * g_current;

        snprintf(buf, sizeof(buf),
                 "P=%.1f mW, Light=%s, Temp=%.1f C, H=%u%%\r\n",
                 power_mw,
                 EnvMonitor_LightLevelString(),
                 g_temperature,
                 (unsigned)g_humidity);
        uart_Rs232SendString(buf);
    }
}

/* ----------------------------------------------------------------------
 * Public API
 * ------------------------------------------------------------------ */

void EnvMonitor_Init(void)
{
    /* init peripherals used by this module */
	uart_Rs232SendString("EnvMonitor started\r\n");
    sensor_init();
    buzzer_init();
    uart_init_rs232();     // start RX interrupt etc.

    tick_counter_lcd   = 0;
    tick_counter_uart  = 0;
    tick_counter_alarm = 0;

    EnvMonitor_DrawStaticLabels();

    /* Do an initial read + display so screen is not empty */
    EnvMonitor_ReadSensors();
    EnvMonitor_UpdateLcd();
    EnvMonitor_UpdateAlarm();
}

/*
 * Call every 50 ms from your main loop.
 */
void EnvMonitor_Tick(void)
{
    /* Read sensors every tick (50 ms) – cheap enough. */
    EnvMonitor_ReadSensors();

    /* Update alarm / buzzer logic */
    EnvMonitor_UpdateAlarm();

    /* LCD refresh: only every 250 ms (5 ticks) to avoid flicker */
    tick_counter_lcd++;
    if (tick_counter_lcd >= 5U)
    {
        tick_counter_lcd = 0;
        EnvMonitor_UpdateLcd();
    }

    /* UART output every 1 s */
    EnvMonitor_SendDataPc();
}
