#include "FreeRTOS.h"
QueueHandle_t xQueueCreate(unsigned capacity, unsigned size);
BaseType_t xQueueSend(QueueHandle_t q, const void *data, TickType_t wait);
BaseType_t xQueueReceive(QueueHandle_t q, void *out, TickType_t wait);
BaseType_t xQueueSendFromISR(QueueHandle_t q, const void *data, BaseType_t *wake);
unsigned uxQueueMessagesWaiting(QueueHandle_t q);
