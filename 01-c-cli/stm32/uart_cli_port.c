#include "uart_cli_port.h"
#include "rx_line.h"
#include "../core/cli.h"
#include <string.h>

static UART_HandleTypeDef *channel;
static GPIO_TypeDef *led_port;
static uint16_t led_pin;
static bool led_active_high;
static device_ctx_t device;
static ring_buffer_t rx;
static line_parser_t parser;
static uint8_t rx_byte;
static atomic_uint retry_rx;

static void drive_led(bool on)
{
    const GPIO_PinState level = on == led_active_high ? GPIO_PIN_SET : GPIO_PIN_RESET;
    HAL_GPIO_WritePin(led_port, led_pin, level);
}

static bool arm_rx(void)
{
    const HAL_StatusTypeDef status = HAL_UART_Receive_IT(channel, &rx_byte, 1u);
    if (status != HAL_OK) {
        if (status != HAL_BUSY) {
            ring_mark_overflow(&rx);
        }
        atomic_store_explicit(&retry_rx, 1u, memory_order_release);
        return false;
    }
    return true;
}

bool uart_cli_init(UART_HandleTypeDef *uart, GPIO_TypeDef *port,
                   uint16_t pin, bool active_high)
{
    if (uart == NULL || port == NULL) {
        return false;
    }
    led_port = port;
    led_pin = pin;
    led_active_high = active_high;
    ring_init(&rx);
    atomic_init(&retry_rx, 0u);
    parser = (line_parser_t){0};
    device = device_init(drive_led, false);
    channel = uart;
    return arm_rx();
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *uart)
{
    if (uart != channel) {
        return;
    }
    /* With RXNE + error the HAL may invoke completion before ErrorCallback.
       Re-arming here could reset ErrorCode and hide the pending ORE. */
    if (uart->ErrorCode != HAL_UART_ERROR_NONE) {
        ring_mark_overflow(&rx);
        atomic_store_explicit(&retry_rx, 1u, memory_order_release);
        return;
    }
    if (!ring_push(&rx, rx_byte)) {
        /* ring_push already latched the loss. Keep receiving for resync. */
    }
    if (!arm_rx()) {
        return; /* retry_rx is serviced by the main loop */
    }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *uart)
{
    if (uart != channel) {
        return;
    }
    const bool overrun = (uart->ErrorCode & HAL_UART_ERROR_ORE) != 0u;
    if (overrun) {
        /* HAL may already have cleared ORE. Do not consume a fresh byte. */
        const uint32_t sr = uart->Instance->SR;
        if ((sr & USART_SR_ORE) != 0u) {
            const uint32_t dr = uart->Instance->DR;
            (void)dr;
        }
    }
    ring_mark_overflow(&rx);
    /* A nonblocking FE/NE/PE may leave the original receive in progress. */
    if (overrun || uart->RxState == HAL_UART_STATE_READY) {
        if (!arm_rx()) {
            return;
        }
    } else if (uart->RxState == HAL_UART_STATE_BUSY_RX) {
        uart->ErrorCode = HAL_UART_ERROR_NONE;
    }
}

static bool service_rx_retry(void)
{
    if (atomic_exchange_explicit(&retry_rx, 0u, memory_order_acq_rel) != 0u) {
        if (channel->RxState != HAL_UART_STATE_BUSY_RX && !arm_rx()) {
            return false;
        }
    }
    return true;
}

bool uart_cli_poll(void)
{
    if (!service_rx_retry()) {
        return false;
    }
    char out[CLI_REPLY_CAP];
    for (;;) {
        const line_event_t event = rx_line_next(&rx, &parser);
        if (event == LINE_WAIT) {
            return true;
        }
        const char *reply = line_error(event);
        if (event == LINE_READY) {
            const cli_result_t result = cli_execute(parser.buf, &device, out, sizeof out);
            if (result == CLI_SILENT) {
                continue;
            }
            if (result != CLI_REPLY) {
                return false;
            }
            reply = out;
        }
        const size_t size = strlen(reply);
        const HAL_StatusTypeDef tx = HAL_UART_Transmit(
            channel, (const uint8_t *)reply, (uint16_t)size, 100u);
        if (!service_rx_retry() || tx != HAL_OK) {
            return false;
        }
    }
}
