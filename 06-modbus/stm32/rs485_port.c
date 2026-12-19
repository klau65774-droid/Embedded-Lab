/* UNVERIFIED_HW. HAL initialization, dedicated nonblocking F407 IRQ handlers. */
#include "rs485_port.h"
#include "modbus_rtu_slave.h"
#include "stm32f4xx_hal.h"

/* 8E1 = 1 + 8 + 1 + 1 = 11 bits. At 9600: Tchar = 1145.83 us,
 * t1.5 = 1718.75 us, t3.5 = 4010.42 us (configured 4500 us).
 * RXNE measures completion to completion. Subtract one character before
 * comparing with t1.5, rounding only once, to measure the actual idle gap. */
#define CHAR_US ((11000000u + RS485_BAUD - 1u) / RS485_BAUD)
#define BIT_US  ((1000000u + RS485_BAUD - 1u) / RS485_BAUD)
#if RS485_BAUD > 19200u
#define MAX_RX_INTERVAL_US (750u + 11000000u / RS485_BAUD)
#else
#define MAX_RX_INTERVAL_US ((16500000u + 11000000u) / RS485_BAUD)
#endif
#define RX_ERRORS (USART_SR_PE | USART_SR_FE | USART_SR_NE | USART_SR_ORE)
#define RX_FLAGS (RX_ERRORS | USART_SR_RXNE)
#define RX_CONTROL (USART_CR1_RE | USART_CR1_RXNEIE | USART_CR1_PEIE)
#define DE_PIN GPIO_PIN_1
#define RX_PIN GPIO_PIN_3
#define LED_PIN GPIO_PIN_12

typedef enum { RECEIVE, ENABLE_DRIVER, SENDING, WAIT_TC, GUARD, ABORT_GUARD } phase_t;
static UART_HandleTypeDef uart;
static volatile mb_registers_t registers;
static volatile uint32_t tx_aborts;

/* Both vectors have identical preemption priority. No main-loop frame handoff. */
static phase_t phase;
static uint8_t rx[MB_RTU_MAX_ADU], tx[MB_RTU_MAX_REPLY];
static size_t used, tx_count, tx_next;
static bool discard;

void rs485_port_set_measurements(int16_t temperature, uint16_t humidity)
{
    const uint32_t mask = __get_PRIMASK();
    __disable_irq();
    registers.temperature = temperature;
    registers.humidity = humidity;
    __set_PRIMASK(mask);
}

mb_registers_t rs485_port_snapshot(void)
{
    const uint32_t mask = __get_PRIMASK();
    __disable_irq();
    const mb_registers_t copy = registers;
    __set_PRIMASK(mask);
    return copy;
}

uint32_t rs485_port_tx_aborts(void)
{
    return tx_aborts;
}

/* TIM2 one pulse, 1 MHz. URS suppresses update IRQ from software UG.
 * Clear stale UIF before restarting. The handler also checks UIF on entry. */
static void arm_timer(uint32_t us)
{
    TIM2->CR1 = TIM_CR1_OPM | TIM_CR1_URS;
    TIM2->ARR = us - 1u;
    TIM2->CNT = 0u;
    TIM2->EGR = TIM_EGR_UG;
    TIM2->SR = 0u;
    TIM2->CR1 |= TIM_CR1_CEN;
}

static void listen(bool synchronize)
{
    phase = RECEIVE;
    used = 0u;
    discard = synchronize;
    __HAL_UART_CLEAR_PEFLAG(&uart);  /* F407 read SR then DR to drain errors */
    __HAL_GPIO_EXTI_CLEAR_IT(RX_PIN);
    USART2->CR3 |= USART_CR3_EIE;
    USART2->CR1 |= RX_CONTROL;
    if (synchronize) {
        arm_timer(RS485_T35_US);
    }
}

static void configure_pins(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();
    __HAL_RCC_SYSCFG_CLK_ENABLE();
    HAL_GPIO_WritePin(GPIOA, DE_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOD, LED_PIN, GPIO_PIN_RESET);
    GPIO_InitTypeDef pin = {
        .Pin = DE_PIN, .Mode = GPIO_MODE_OUTPUT_PP, .Pull = GPIO_NOPULL,
        .Speed = GPIO_SPEED_FREQ_HIGH
    };
    HAL_GPIO_Init(GPIOA, &pin);
    pin.Pin = LED_PIN;
    HAL_GPIO_Init(GPIOD, &pin);
    pin.Pin = GPIO_PIN_2 | RX_PIN;
    pin.Mode = GPIO_MODE_AF_PP;
    pin.Pull = GPIO_PULLUP;
    pin.Alternate = GPIO_AF7_USART2;
    HAL_GPIO_Init(GPIOA, &pin);

    /* Latch PA3 falling edges even if a start bit just before t3.5 has
     * not yet produced RXNE. Leave its NVIC line disabled, poll PR only. */
    HAL_NVIC_DisableIRQ(EXTI3_IRQn);
    SYSCFG->EXTICR[0] &= ~SYSCFG_EXTICR1_EXTI3; /* port A */
    EXTI->RTSR &= ~EXTI_RTSR_TR3;
    EXTI->FTSR |= EXTI_FTSR_TR3;
    EXTI->IMR |= EXTI_IMR_MR3;
}

bool rs485_port_init(void)
{
    HAL_NVIC_DisableIRQ(USART2_IRQn);
    HAL_NVIC_DisableIRQ(TIM2_IRQn);
    configure_pins();
    const uint32_t pclk = HAL_RCC_GetPCLK1Freq();
    const uint32_t tim_hz = (RCC->CFGR & RCC_CFGR_PPRE1_2) ? 2u * pclk : pclk;
    if (tim_hz == 0u || tim_hz % 1000000u != 0u || pclk / 16u < RS485_BAUD) {
        return false;
    }
    __HAL_RCC_TIM2_CLK_ENABLE();
    __HAL_RCC_TIM2_FORCE_RESET();
    __HAL_RCC_TIM2_RELEASE_RESET();
    TIM2->PSC = tim_hz / 1000000u - 1u;
    TIM2->DIER = TIM_DIER_UIE;

    __HAL_RCC_USART2_CLK_ENABLE();
    __HAL_RCC_USART2_FORCE_RESET();
    __HAL_RCC_USART2_RELEASE_RESET();
    uart.Instance = USART2;
    uart.Init.BaudRate = RS485_BAUD;
    uart.Init.WordLength = UART_WORDLENGTH_9B; /* parity uses bit 9 */
    uart.Init.Parity = UART_PARITY_EVEN;
    uart.Init.StopBits = UART_STOPBITS_1;
    uart.Init.Mode = UART_MODE_TX_RX;
    uart.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    uart.Init.OverSampling = UART_OVERSAMPLING_16;
    if (HAL_UART_Init(&uart) != HAL_OK) {
        return false;
    }

    mb_registers_t initial;
    mb_registers_init(&initial);
    registers = initial;
    tx_aborts = 0u;
    listen(true);
    HAL_NVIC_SetPriority(USART2_IRQn, 5u, 0u);
    HAL_NVIC_SetPriority(TIM2_IRQn, 5u, 0u);
    HAL_NVIC_EnableIRQ(USART2_IRQn);
    HAL_NVIC_EnableIRQ(TIM2_IRQn);
    return true;
}

static void receive_byte(uint32_t status)
{
    const uint32_t elapsed = TIM2->CNT;
    const uint8_t byte = (uint8_t)USART2->DR; /* SR already read in IRQ */
    __HAL_GPIO_EXTI_CLEAR_IT(RX_PIN);
    if ((status & RX_ERRORS) || used >= sizeof rx ||
        (used && (elapsed > MAX_RX_INTERVAL_US || (TIM2->SR & TIM_SR_UIF)))) {
        discard = true;
    }
    if (!discard) {
        rx[used++] = byte;
    }
    /* Keep draining the entire bad frame. Its tail cannot become a request. */
    arm_timer(RS485_T35_US);
}

static bool bus_active(void)
{
    return __HAL_GPIO_EXTI_GET_IT(RX_PIN) || !(GPIOA->IDR & RX_PIN) ||
           (USART2->SR & RX_FLAGS);
}

static void finish_frame(void)
{
    if (bus_active()) {
        discard = true;
        __HAL_GPIO_EXTI_CLEAR_IT(RX_PIN);
        arm_timer(RS485_T35_US);
        return;
    }
    mb_registers_t candidate = registers;
    tx_count = discard ? 0u : mb_rtu_handle(&candidate, rx, used, tx, sizeof tx);
    used = 0u;
    discard = false;
    if (tx_count == 0u || bus_active()) {
        return;
    }
    /* No RX activity during validation. Publish all writes together. */
    registers = candidate;
    HAL_GPIO_WritePin(GPIOD, LED_PIN, candidate.led ? GPIO_PIN_SET : GPIO_PIN_RESET);
    USART2->CR1 &= ~RX_CONTROL;
    USART2->CR3 &= ~USART_CR3_EIE;
    HAL_GPIO_WritePin(GPIOA, DE_PIN, GPIO_PIN_SET);
    phase = ENABLE_DRIVER;
    arm_timer(BIT_US); /* allow the transceiver to enable before the first bit */
}

void rs485_port_uart_irq(void)
{
    const uint32_t sr = USART2->SR;
    if (phase == RECEIVE && (sr & RX_FLAGS)) {
        receive_byte(sr);
    } else if (phase == SENDING && (sr & USART_SR_TXE)) {
        /* Reading SR then writing DR clears TC, even on the final byte. */
        USART2->DR = tx[tx_next++];
        if (tx_next == tx_count) {
            USART2->CR1 &= ~USART_CR1_TXEIE;
            phase = WAIT_TC;
            USART2->CR1 |= USART_CR1_TCIE;
        }
    } else if (phase == WAIT_TC && (sr & USART_SR_TC)) {
        /* Only TC indicates the end of the stop bit. TXE cannot release DE. */
        USART2->CR1 &= ~USART_CR1_TCIE;
        phase = GUARD;
        arm_timer(BIT_US); /* ceil(1e6 / 9600) = 105 us */
    }
}

void rs485_port_timer_irq(void)
{
    if (!(TIM2->SR & TIM_SR_UIF)) {
        return;
    }
    TIM2->SR = 0u;
    switch (phase) {
    case RECEIVE:
        finish_frame();
        break;
    case ENABLE_DRIVER:
        tx_next = 0u;
        phase = SENDING;
        arm_timer((uint32_t)(tx_count + 2u) * CHAR_US + RS485_T35_US);
        USART2->CR1 |= USART_CR1_TXEIE;
        break;
    case SENDING:
    case WAIT_TC:
        if (phase == WAIT_TC && (USART2->SR & USART_SR_TC)) {
            rs485_port_uart_irq(); /* delayed TC interrupt at watchdog expiry */
            break;
        }
        /* Stuck peripheral: abandon the response, reset the transmitter,
         * then enforce a guard before releasing a disabled driver. Never
         * report this as a completed transmission or leave the bus driven. */
        ++tx_aborts;
        __HAL_RCC_USART2_FORCE_RESET();
        phase = ABORT_GUARD;
        arm_timer(BIT_US);
        break;
    case ABORT_GUARD:
        HAL_GPIO_WritePin(GPIOA, DE_PIN, GPIO_PIN_RESET);
        __HAL_RCC_USART2_RELEASE_RESET();
        if (HAL_UART_Init(&uart) == HAL_OK) {
            listen(true);
        }
        break;
    case GUARD:
        HAL_GPIO_WritePin(GPIOA, DE_PIN, GPIO_PIN_RESET);
        listen(false);
        break;
    }
}
