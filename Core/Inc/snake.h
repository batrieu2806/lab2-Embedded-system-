#ifndef INC_SNAKE_H_
#define INC_SNAKE_H_

// Initialize Snake game.
// Call this AFTER lcd_init(), touch_init(), at24c_init() (or touch_init which already calls at24c_init).
void snake_init(void);

// Advance Snake game logic.
// Call this periodically, e.g. every 50 ms (inside your timer2 50ms task).
void snake_tick(void);

#endif /* INC_SNAKE_H_ */
