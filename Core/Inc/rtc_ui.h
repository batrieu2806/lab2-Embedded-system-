#ifndef RTC_UI_H
#define RTC_UI_H

#include <stdint.h>

/* =================== Button indices (edit to your wiring) =================== */
/* MODE: switch View -> Set -> Alarm -> View ... */
#ifndef BTN_MODE
#define BTN_MODE  0
#endif
/* UP/ADJUST: increase current field (+1 / or auto-repeat on hold) */
#ifndef BTN_UP
#define BTN_UP    1
#endif
/* SAVE/NEXT: save current field and move to next (or toggle alarm enable) */
#ifndef BTN_SAVE
#define BTN_SAVE  2
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Initialize UI (draw frame, prime timers). Call once after lcd/ds3231 init. */
void RTCUI_Init(void);

/* Call frequently in your main while-loop. It does:
   - button scan
   - DS3231 read (throttled)
   - FSM update
   - LCD rendering & blink
*/
void RTCUI_Tick(void);

/* Optional: configure alarm ring duration (ms). Default 5000 ms. */
void RTCUI_SetAlarmRingMs(uint32_t ms);

/* Optional: enable/disable software alarm (default ON). */
void RTCUI_SetAlarmEnable(uint8_t enable);

/* Optional: set initial alarm time (hh:mm:ss). */
void RTCUI_SetAlarmHMS(uint8_t h, uint8_t m, uint8_t s);

/* ============ Weak hook; override in your button driver if available ============
   Should return nonzero while the button is physically held down.
   If you don't override, long-press auto-repeat is disabled (edge-press still works).
*/
int button_is_down(uint8_t idx);

#ifdef __cplusplus
}
#endif

#endif /* RTC_UI_H */
