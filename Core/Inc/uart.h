// uart.h
#pragma once

#include "stm32f4xx_hal.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Init RS232 on USART1 (enable interrupt receive) */
void uart_init_rs232(void);

/* Send a null-terminated string over RS232 */
void uart_Rs232SendString(const char *str);

/* Send raw bytes over RS232 */
void uart_Rs232SendBytes(const uint8_t *bytes, uint16_t size);

/* Send an unsigned integer as ASCII over RS232 */
void uart_Rs232SendNum(uint32_t num);

/* Non-blocking receive: returns 1 if a byte was read into *out, 0 if no data */
int uart_Rs232ReadByte(uint8_t *out);

#ifdef __cplusplus
}
#endif
