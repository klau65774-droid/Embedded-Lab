/* Script interrupts and read back the driver's real GPIO/USART/timer writes.
 * No real time elapses here. All measurements are register values. */
#include "rs485_port.h"
#include "stm32f4xx_hal.h"
#include "modbus_crc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

USART_TypeDef usart2;
TIM_TypeDef timer2;
GPIO_TypeDef port_a, port_d;
RCC_TypeDef rcc;
EXTI_TypeDef exti;
SYSCFG_TypeDef syscfg;
uint32_t primask, pclk_hz;
static unsigned enables;
static const uint32_t bit_us = (1000000u + RS485_BAUD - 1u) / RS485_BAUD;
static const uint32_t character = (11000000u + RS485_BAUD - 1u) / RS485_BAUD;
static const uint8_t read_all[] = {1, 3, 0, 0, 0, 4, 0x44, 9};

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "test_port line %d: %s\n", __LINE__, #expr); \
        exit(1); \
    } \
} while (0)

int HAL_UART_Init(UART_HandleTypeDef *h)
{
    CHECK(h->Instance == USART2 && h->Init.BaudRate == RS485_BAUD);
    CHECK(h->Init.WordLength == UART_WORDLENGTH_9B && h->Init.Parity == UART_PARITY_EVEN);
    CHECK(h->Init.StopBits == UART_STOPBITS_1 && h->Init.Mode == UART_MODE_TX_RX);
    return HAL_OK;
}

void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint32_t pin, uint32_t value)
{
    if (port == GPIOA && pin == GPIO_PIN_1 && value) {
        ++enables;
    }
    port->ODR = value ? port->ODR | pin : port->ODR & ~pin;
}

static void expire(void)
{
    CHECK(timer2.CR1 & TIM_CR1_CEN);
    timer2.CR1 &= ~TIM_CR1_CEN;
    timer2.SR = TIM_SR_UIF;
    rs485_port_timer_irq();
    CHECK(!timer2.SR);
}

static void octet(uint8_t byte, uint32_t interval, uint32_t errors)
{
    CHECK(!port_a.ODR && (usart2.CR1 & USART_CR1_RXNEIE));
    timer2.CNT = interval;
    exti.PR = GPIO_PIN_3;
    usart2.SR = USART_SR_RXNE | errors;
    usart2.DR = byte;
    rs485_port_uart_irq();
    usart2.SR = 0; /* emulate SR read followed by DR read */
    CHECK(!exti.PR && timer2.CNT == 0 && timer2.ARR + 1 == RS485_T35_US);
}

static void feed(const uint8_t *data, size_t len)
{
    for (size_t i = 0; i < len; ++i) {
        octet(data[i], character, 0);
    }
}

static void silent(void)
{
    const unsigned before = enables;
    expire();
    CHECK(enables == before && !port_a.ODR);
}

static void send_response(const uint8_t *body, size_t len)
{
    const unsigned before = enables;
    expire();
    CHECK(enables == before + 1 && port_a.ODR && timer2.ARR + 1 == bit_us);
    CHECK(!(usart2.CR1 & USART_CR1_TXEIE));
    expire();
    uint8_t wire[13];
    CHECK(len + 2 <= sizeof wire);
    for (size_t i = 0; i < len + 2; ++i) {
        CHECK(usart2.CR1 & USART_CR1_TXEIE);
        usart2.SR = USART_SR_TXE;
        rs485_port_uart_irq();
        wire[i] = (uint8_t)usart2.DR;
    }
    CHECK(memcmp(wire, body, len) == 0 && mb_crc16(wire, len + 2) == 0);
    CHECK(!(usart2.CR1 & USART_CR1_TXEIE) && (usart2.CR1 & USART_CR1_TCIE));
    rs485_port_uart_irq(); /* another TXE without TC */
    CHECK(port_a.ODR && timer2.ARR + 1 > bit_us);
    usart2.SR |= USART_SR_TC;
    rs485_port_uart_irq();
    CHECK(port_a.ODR && timer2.ARR + 1 == bit_us && !(usart2.CR1 & USART_CR1_TCIE));
    rs485_port_timer_irq(); /* spurious IRQ without update */
    CHECK(port_a.ODR);
    expire();
    CHECK(!port_a.ODR && (usart2.CR1 & USART_CR1_RE));
}

static void test_discard(void)
{
    const uint8_t errors[] = {USART_SR_PE, USART_SR_NE, USART_SR_FE, USART_SR_ORE};
    for (size_t i = 0; i < sizeof errors; ++i) {
        octet(0, character, errors[i]);
        feed(read_all, sizeof read_all);
        silent();
    }
    uint8_t frame[257] = {1, 4};
    uint16_t crc = mb_crc16(frame, 254);
    frame[254] = (uint8_t)crc;
    frame[255] = (uint8_t)(crc >> 8);
    feed(frame, 257); /* valid 256-byte prefix, garbage tail */
    silent();
    feed(frame, 256);
    const uint8_t unsupported[] = {1, 0x84, 1};
    send_response(unsupported, sizeof unsupported);
    feed(read_all, 3);
    silent();
    feed(read_all, 7);
    octet(8, character, 0);
    silent();
    const uint8_t other[] = {2, 3, 0, 0, 0, 4, 0x44, 0x3a};
    CHECK(mb_crc16(other, sizeof other) == 0);
    feed(other, sizeof other);
    silent();
    feed(read_all, 8);
    exti.PR = GPIO_PIN_3; /* start bit observed before frame timer expired */
    silent();
    feed(read_all, 8);
    silent();
}

int main(void)
{
    port_a.IDR = GPIO_PIN_3;
    pclk_hz = 16500000;
    CHECK(!rs485_port_init() && !port_a.ODR);
    pclk_hz = 16000000;
    CHECK(rs485_port_init() && timer2.PSC == 15);
    pclk_hz = 42000000;
    rcc.CFGR = RCC_CFGR_PPRE1_2;
    CHECK(rs485_port_init() && timer2.PSC == 83);
    CHECK(timer2.DIER == TIM_DIER_UIE && !port_a.ODR);
    feed(read_all, 8);
    silent(); /* require one idle period at startup */
    test_discard();

    const uint32_t limit = RS485_BAUD > 19200u ? 750u + 11000000u / RS485_BAUD :
                                                   27500000u / RS485_BAUD;
    const uint8_t payload[] = {1, 3, 8, 0xFF, 0xC9, 2, 0x71, 1, 0x2C, 0, 0};
    feed(read_all, 7);
    octet(9, limit + 1, 0);
    silent();
    feed(read_all, 7);
    octet(9, limit, 0);
    send_response(payload, sizeof payload);

    const uint8_t invalid[] = {1, 16, 0, 2, 0, 2, 4, 0, 250, 0, 2, 0xD3, 0x86};
    const uint8_t exc[] = {1, 0x90, 3};
    feed(invalid, sizeof invalid);
    send_response(exc, sizeof exc);
    CHECK(rs485_port_snapshot().threshold == 300 && port_d.ODR == 0);
    uint8_t led[] = {1, 6, 0, 3, 0, 1, 0, 0};
    uint16_t crc = mb_crc16(led, 6);
    led[6] = (uint8_t)crc;
    led[7] = (uint8_t)(crc >> 8);
    feed(led, 8);
    send_response(led, 6);
    CHECK(rs485_port_snapshot().led == 1 && port_d.ODR == GPIO_PIN_12);
    primask = 1;
    rs485_port_set_measurements(-1, 777);
    CHECK(rs485_port_snapshot().temperature == -1 && primask == 1);
    primask = 0;
    CHECK(rs485_port_snapshot().humidity == 777 && primask == 0);

    feed(read_all, 8);
    expire();
    expire();
    for (unsigned i = 0; i < 13; ++i) {
        usart2.SR = USART_SR_TXE;
        rs485_port_uart_irq();
    }
    CHECK((usart2.CR1 & USART_CR1_TCIE) && rs485_port_tx_aborts() == 0);
    expire(); /* stuck TC: peripheral reset, guarded abort, re-sync */
    CHECK(port_a.ODR && !usart2.CR1 && rs485_port_tx_aborts() == 1);
    expire();
    CHECK(!port_a.ODR);
    silent();
    feed(led, 8);
    send_response(led, 6);
    printf("UNVERIFIED_HW | host IRQ model baud=%u PSC=15/83 t35_us=%u "
           "max_rxne_interval_us=%u guard_us=%u DE_rises=%u forced_abort=1\n",
           RS485_BAUD, RS485_T35_US, (unsigned)limit, (unsigned)bit_us, enables);
    return 0;
}
