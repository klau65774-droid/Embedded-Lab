#include "FreeRTOS.h"
BaseType_t xTaskCreate(TaskFunction_t fn, const char *name, unsigned words, void *arg,
                       unsigned priority, TaskHandle_t *handle);
TickType_t xTaskGetTickCount(void);
void vTaskDelayUntil(TickType_t *last, TickType_t delta);
void vTaskDelay(TickType_t delta);
unsigned uxTaskGetStackHighWaterMark(TaskHandle_t handle);
