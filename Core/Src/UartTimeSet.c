// UartTimeSet.c
#include "UartTimeSet.h"

#include "lcd.h"
#include "button.h"
#include "ds3231.h"
#include "uart.h"
#include "stm32f4xx_hal.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>


#define BTN_E_INDEX        12
#define REQ_TIMEOUT_MS     10000U
#define REQ_MAX_RETRY      3U       

typedef enum {
    UTS_IDLE = 0,
    UTS_SEND_REQ,
    UTS_WAIT_RESP,
    UTS_DONE,
    UTS_ERROR
} UTS_State;

typedef enum {
    F_YEAR = 0,
    F_MONTH,
    F_DATE,
    F_DAY,
    F_HOUR,
    F_MIN,
    F_SEC,
    F_COUNT
} UTS_Field;

typedef struct {
    uint8_t year;
    uint8_t month;
    uint8_t date;
    uint8_t day;
    uint8_t hour;
    uint8_t min;
    uint8_t sec;
} UTS_Time;

extern uint16_t button_count[16];

static UTS_State s_state = UTS_IDLE;
static UTS_Field s_field = F_YEAR;

static uint32_t s_deadline   = 0;
static uint8_t  s_retryCount = 0;

static UTS_Time s_newTime;

static char    s_lineBuf[32];
static uint8_t s_lineLen = 0;


static inline uint32_t uts_now(void) {
    return HAL_GetTick();
}

static const char* uts_field_name(UTS_Field f) {
    switch (f) {
    case F_YEAR:  return "Year";
    case F_MONTH: return "Month";
    case F_DATE:  return "Date";
    case F_DAY:   return "Day";
    case F_HOUR:  return "Hour";
    case F_MIN:   return "Minute";
    case F_SEC:   return "Second";
    default:      return "?";
    }
}

static int uts_field_min(UTS_Field f) {
    switch (f) {
    case F_YEAR:  return 0;
    case F_MONTH: return 1;
    case F_DATE:  return 1;
    case F_DAY:   return 1;
    case F_HOUR:  return 0;
    case F_MIN:   return 0;
    case F_SEC:   return 0;
    default:      return 0;
    }
}
static int uts_field_max(UTS_Field f) {
    switch (f) {
    case F_YEAR:  return 99;
    case F_MONTH: return 12;
    case F_DATE:  return 31;
    case F_DAY:   return 7;
    case F_HOUR:  return 23;
    case F_MIN:   return 59;
    case F_SEC:   return 59;
    default:      return 0;
    }
}

static void uts_lcd_status(const char* l1, const char* l2,
                           uint16_t c1, uint16_t c2)
{
    lcd_Fill(0, 210, 239, 319, BLACK);
    if (l1) lcd_ShowStr(8, 220, (char*)l1, c1, BLACK, 16, 1);
    if (l2) lcd_ShowStr(8, 240, (char*)l2, c2, BLACK, 16, 1);
}

static void uts_snapshot_from_ds(void)
{
    ds3231_ReadTime();
    s_newTime.year  = ds3231_year;
    s_newTime.month = ds3231_month;
    s_newTime.date  = ds3231_date;
    s_newTime.day   = ds3231_day;
    s_newTime.hour  = ds3231_hours;
    s_newTime.min   = ds3231_min;
    s_newTime.sec   = ds3231_sec;
}

static void uts_write_to_ds(void)
{
    ds3231_Write(ADDRESS_YEAR ,  s_newTime.year );
    ds3231_Write(ADDRESS_MONTH,  s_newTime.month);
    ds3231_Write(ADDRESS_DATE ,  s_newTime.date );
    ds3231_Write(ADDRESS_DAY  ,  s_newTime.day  );
    ds3231_Write(ADDRESS_HOUR ,  s_newTime.hour );
    ds3231_Write(ADDRESS_MIN  ,  s_newTime.min  );
    ds3231_Write(ADDRESS_SEC  ,  s_newTime.sec  );
}

static void uts_send_request(UTS_Field f)
{
    const char* name = uts_field_name(f);

    char line1[32], line2[32];
    snprintf(line1, sizeof line1, "Updating %s...", name);
    snprintf(line2, sizeof line2, "Send %s via PC", name);
    uts_lcd_status(line1, line2, YELLOW, GRAY);

    uart_Rs232SendString(name);
    uart_Rs232SendString("\n");

    s_deadline = uts_now() + REQ_TIMEOUT_MS;
}

static int uts_parse_line_for_field(UTS_Field f)
{
    s_lineBuf[s_lineLen] = '\0';

    char *end = NULL;
    long v = strtol(s_lineBuf, &end, 10);

    if (s_lineLen == 0 || *end != '\0') {
        return -1;  // not purely numeric
    }

    int min = uts_field_min(f);
    int max = uts_field_max(f);
    if (v < min || v > max) {
        return -1;  // out of allowed range
    }

    switch (f) {
    case F_YEAR:  s_newTime.year  = (uint8_t)v; break;
    case F_MONTH: s_newTime.month = (uint8_t)v; break;
    case F_DATE:  s_newTime.date  = (uint8_t)v; break;
    case F_DAY:   s_newTime.day   = (uint8_t)v; break;
    case F_HOUR:  s_newTime.hour  = (uint8_t)v; break;
    case F_MIN:   s_newTime.min   = (uint8_t)v; break;
    case F_SEC:   s_newTime.sec   = (uint8_t)v; break;
    default: break;
    }
    return 0;
}


void UartTimeSet_Init(void)
{
    s_state      = UTS_IDLE;
    s_field      = F_YEAR;
    s_retryCount = 0;
    s_lineLen    = 0;

    uts_lcd_status("Press E to set time", "via RS232 from PC", GREEN, GRAY);
}

void UartTimeSet_Tick(void)
{
    if (s_state == UTS_IDLE && button_count[BTN_E_INDEX] == 1) {
        uts_snapshot_from_ds();
        s_field      = F_YEAR;
        s_retryCount = 0;
        s_lineLen    = 0;
        s_state      = UTS_SEND_REQ;
    }

    uint8_t b;
    while (uart_Rs232ReadByte(&b)) {

        // Store byte if there's space
        if (s_lineLen < sizeof(s_lineBuf) - 1) {
            s_lineBuf[s_lineLen++] = (char)b;
            s_lineBuf[s_lineLen] = '\0'; // keep null-terminated
        }

        // Check if user typed END anywhere
        if (s_lineLen >= 3) {
            if (strstr(s_lineBuf, "END")) {

                // Remove "END" part
                char *pos = strstr(s_lineBuf, "END");
                *pos = '\0';   // cut the string here

                // Now s_lineBuf contains only the number

                if (s_state == UTS_WAIT_RESP) {
                    if (uts_parse_line_for_field(s_field) == 0) {

                        // success -> next field
                        if (s_field + 1 < F_COUNT) {
                            s_field++;
                            s_retryCount = 0;
                            s_lineLen    = 0;
                            s_state      = UTS_SEND_REQ;
                        } else {
                            s_state = UTS_DONE;
                        }
                    } else {
                        // invalid -> retry logic
                        s_retryCount++;
                        if (s_retryCount >= REQ_MAX_RETRY) {
                            s_state = UTS_ERROR;
                        } else {
                            s_lineLen = 0;
                            s_state   = UTS_SEND_REQ;
                        }
                    }
                }

                // Clear buffer for next input
                s_lineLen = 0;
            }
        }
    }

    switch (s_state) {
    case UTS_IDLE:
        break;

    case UTS_SEND_REQ:
        uts_send_request(s_field);
        s_state = UTS_WAIT_RESP;
        break;

    case UTS_WAIT_RESP:
        if ((int32_t)(uts_now() - s_deadline) >= 0) {
            s_retryCount++;
            if (s_retryCount >= REQ_MAX_RETRY) {
                s_state = UTS_ERROR;
            } else {
                s_lineLen = 0;
                s_state   = UTS_SEND_REQ;
            }
        }
        break;

    case UTS_DONE:
        uts_write_to_ds();
        uts_lcd_status("Time updated!", "Back to normal mode", GREEN, GRAY);
        s_state = UTS_IDLE;
        break;

    case UTS_ERROR:
        uts_lcd_status("UART time update FAIL", "Using old RTC time", RED, GRAY);
        s_state = UTS_IDLE;
        break;
    }
}
