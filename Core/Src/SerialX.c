#include "SerialX.h"
#include "stm32f4xx_hal.h"
#include "usart.h"      /* huart1 */
#include <string.h>
#include <stdio.h>

/* ---------- Ring buffer ---------- */
typedef struct {
    volatile uint8_t  buf[SERIALX_RB_SIZE];
    volatile uint16_t head, tail;
} RB;

static RB s_rx;

static inline void rb_init(RB* r){ r->head = r->tail = 0; }
static inline int  rb_put(RB* r, uint8_t b){
    uint16_t n = (uint16_t)((r->head + 1) % SERIALX_RB_SIZE);
    if (n == r->tail) return 0; /* full */
    r->buf[r->head] = b; r->head = n; return 1;
}
static inline int  rb_get(RB* r, uint8_t* b){
    if (r->head == r->tail) return 0;
    *b = r->buf[r->tail];
    r->tail = (uint16_t)((r->tail + 1) % SERIALX_RB_SIZE);
    return 1;
}
static inline int rb_avail(const RB* r){
    return (int)((r->head - r->tail + SERIALX_RB_SIZE) % SERIALX_RB_SIZE);
}

/* ---------- Public API ---------- */
void SerialX_Init(void){
    rb_init(&s_rx);
}

void SerialX_OnRxByte(uint8_t b){
    (void)rb_put(&s_rx, b); /* drop if full */
}

/* TX */
void SerialX_SendBytes(const uint8_t* bytes, uint16_t size){
    if (!bytes || !size) return;
    HAL_UART_Transmit(&huart1, (uint8_t*)bytes, size, 100);
}
void SerialX_SendString(const char* s){
    if (!s) return;
    HAL_UART_Transmit(&huart1, (uint8_t*)s, (uint16_t)strlen(s), 100);
}
void SerialX_SendNum(uint32_t num){
    char buf[16];
    int n = snprintf(buf, sizeof buf, "%lu", (unsigned long)num);
    if (n > 0) HAL_UART_Transmit(&huart1, (uint8_t*)buf, (uint16_t)n, 100);
}
void SerialX_SendCRLF(void){
    static const uint8_t crlf[] = "\r\n";
    HAL_UART_Transmit(&huart1, (uint8_t*)crlf, 2, 100);
}

/* RX */
int SerialX_Available(void){ return rb_avail(&s_rx); }
int SerialX_ReadByte(uint8_t* out){ return out ? rb_get(&s_rx, out) : 0; }

/* Collects until '\n', ignores '\r' */
int SerialX_ReadLine(char* out, int maxlen){
    static char linebuf[128];
    static int  linelen = 0;

    uint8_t b;
    while (rb_get(&s_rx, &b)){
        if (b == '\r') continue;
        if (b == '\n'){
            if (out && maxlen > 0){
                int n = linelen;
                if (n >= maxlen) n = maxlen - 1;
                if (n > 0) memcpy(out, linebuf, (size_t)n);
                out[n] = 0;
            }
            linelen = 0;
            return 1;
        }
        if (linelen < (int)sizeof(linebuf) - 1){
            linebuf[linelen++] = (char)b;
        }
    }
    return 0;
}
