#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef SERIALX_RB_SIZE
#define SERIALX_RB_SIZE 256
#endif

/* Init ring buffer (call once after MX & uart_init_rs232) */
void SerialX_Init(void);

/* Feed a received byte into SerialX (call from your UART Rx ISR) */
void SerialX_OnRxByte(uint8_t b);

/* TX helpers (USART1) */
void SerialX_SendBytes(const uint8_t* bytes, uint16_t size);
void SerialX_SendString(const char* s);
void SerialX_SendNum(uint32_t num);
void SerialX_SendCRLF(void);

/* RX helpers (poll from main loop) */
int  SerialX_Available(void);                 /* bytes buffered */
int  SerialX_ReadByte(uint8_t* out);          /* 1 on success, 0 if empty */
int  SerialX_ReadLine(char* out, int maxlen); /* returns 1 when '\n' line ready */

#ifdef __cplusplus
}
#endif
