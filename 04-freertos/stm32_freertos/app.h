#ifndef APP_H
#define APP_H
#include "monitor.h"
#include "FreeRTOS.h"
#include "task.h"

typedef struct { uint32_t ms, serial; uint8_t byte; } Rx;
typedef struct {
    bool (*tx_copy)(const char *text);
    bool (*store_copy)(const Record *rec);
} Board;

bool app_create(Board io, unsigned period_ms);
BaseType_t uart_rx_isr(Rx event);
Metrics app_metrics(void);
void vApplicationMallocFailedHook(void);
void vApplicationStackOverflowHook(TaskHandle_t task, char *name);
extern volatile unsigned app_fault;
bool iwdg_start(void);
void iwdg_feed(void);
uint32_t iwdg_ms(uint32_t hz);
#endif
