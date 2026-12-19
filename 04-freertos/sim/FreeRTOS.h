#ifndef SIM_FREERTOS_H
#define SIM_FREERTOS_H
#include "FreeRTOSConfig.h"
typedef uint32_t TickType_t, StackType_t, EventBits_t;
typedef int BaseType_t;
typedef unsigned UBaseType_t;
typedef struct Thread *TaskHandle_t;
typedef struct Fifo *QueueHandle_t;
typedef struct Lock *SemaphoreHandle_t;
typedef EventBits_t *EventGroupHandle_t;
typedef void (*TaskFunction_t)(void *);
#define pdTRUE 1
#define pdFALSE 0
#define pdPASS pdTRUE
void sim_enter(void);
void sim_exit(void);
_Noreturn void sim_halt(void);
void sim_yield(int wake);
#define taskENTER_CRITICAL() sim_enter()
#define taskEXIT_CRITICAL() sim_exit()
#define taskDISABLE_INTERRUPTS() sim_halt()
#define portYIELD_FROM_ISR(x) sim_yield(x)
#endif
