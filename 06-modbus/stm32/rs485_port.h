#ifndef P06_RS485_PORT_H
#define P06_RS485_PORT_H

#include "reg_map.h"
#include <stdbool.h>

/* UNVERIFIED_HW. STM32F407, external 3.3 V transceiver.
 * Reserve USART2 PA2/PA3 AF7, PA1 DE + /RE, PD12 LED, TIM2 and EXTI3.
 * Call once after HAL_Init() and SystemClock_Config(), before other bus use.
 * Leave the USART2 MSP hook empty. Do not mix HAL IRQ dispatch with these
 * vectors or use TIM2 as the HAL time base. No polling loop is required.
 *
 *   if (!rs485_port_init()) { Error_Handler(); }
 *   void USART2_IRQHandler(void) { rs485_port_uart_irq(); }
 *   void TIM2_IRQHandler(void)   { rs485_port_timer_irq(); }
 */
#ifndef RS485_BAUD
#define RS485_BAUD 9600u
#endif

#if RS485_BAUD > 19200u
#define RS485_T35_US 1750u
#elif RS485_BAUD == 9600u
#ifndef RS485_T35_US
#define RS485_T35_US 4500u
#endif
_Static_assert(RS485_T35_US >= 4500u && RS485_T35_US <= 5000u, "t3.5 @ 9600");
#else
#define RS485_T35_US ((38500000u + RS485_BAUD - 1u) / RS485_BAUD)
#endif

bool rs485_port_init(void);
void rs485_port_uart_irq(void);
void rs485_port_timer_irq(void);

/* Main context only. Inputs already scaled by 10. */
void rs485_port_set_measurements(int16_t temperature, uint16_t humidity);
mb_registers_t rs485_port_snapshot(void);
uint32_t rs485_port_tx_aborts(void);

#endif
