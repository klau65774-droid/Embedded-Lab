#include "FreeRTOS.h"
SemaphoreHandle_t xSemaphoreCreateMutex(void);
BaseType_t xSemaphoreTake(SemaphoreHandle_t lock, TickType_t wait);
BaseType_t xSemaphoreGive(SemaphoreHandle_t lock);
