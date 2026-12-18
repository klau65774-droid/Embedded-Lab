#ifndef P01_UART_CLI_PORT_H
#define P01_UART_CLI_PORT_H
#include "stm32f4xx_hal.h"
#include <stdbool.h>

/* Single instance. Call after GPIO/UART setup, before any other RX request. */
bool uart_cli_init(UART_HandleTypeDef *uart, GPIO_TypeDef *port,
                   uint16_t pin, bool active_high);
/* Call continuously, even after a failed arm or TX. No automatic TX replay. */
bool uart_cli_poll(void);
#endif
