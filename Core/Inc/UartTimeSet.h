#pragma once
#include "stm32f4xx_hal.h"

void UartTimeSet_Init(void);
void UartTimeSet_Tick(void);
void UartTimeSet_Enter(void);
uint8_t UartTimeSet_IsBusy(void);
