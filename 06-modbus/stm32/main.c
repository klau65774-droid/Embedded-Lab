/* UNVERIFIED_HW. STM32F407 standalone example using the reset HSI clock.
 * The stock F407 startup calls SystemInit before main. With HSI at 16 MHz
 * and APB1 undivided, TIM2 PSC = 15. No external crystal is assumed. */
#include "rs485_port.h"
#include "stm32f4xx_hal.h"

void SysTick_Handler(void)
{
    HAL_IncTick();
}

void USART2_IRQHandler(void)
{
    rs485_port_uart_irq();
}

void TIM2_IRQHandler(void)
{
    rs485_port_timer_irq();
}

int main(void)
{
    if (HAL_Init() != HAL_OK || !rs485_port_init()) {
        /* Init keeps the transceiver in receive mode. Fit a DE pull-down. */
        for (;;) {
            __WFI();
        }
    }
    for (;;) {
        /* Optionally publish scaled samples via rs485_port_set_measurements. */
        __WFI();
    }
}
