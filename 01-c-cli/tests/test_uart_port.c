#include "../stm32/uart_cli_port.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static USART_TypeDef regs;
static UART_HandleTypeDef uart = { .Instance = &regs };
static GPIO_TypeDef gpio;
static uint8_t *slot;
static bool fail_rx, fail_tx;
static bool inject_rx, check_next_tx;
static unsigned lock_conflicts;
static void receive(const char *data);
static char output[256];
static size_t used;

void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState state)
{
    assert(port == &gpio && pin == 1u);
    port->level = state;
}

HAL_StatusTypeDef HAL_UART_Receive_IT(UART_HandleTypeDef *u, uint8_t *buf, uint16_t len)
{
    assert(u == &uart && len == 1 && !slot);
    if (u->Lock == HAL_LOCKED) {
        ++lock_conflicts;
        return HAL_BUSY;
    }
    if (fail_rx) {
        return HAL_BUSY;
    }
    u->RxState = HAL_UART_STATE_BUSY_RX;
    u->ErrorCode = HAL_UART_ERROR_NONE;
    slot = buf;
    return HAL_OK;
}

HAL_StatusTypeDef HAL_UART_Transmit(UART_HandleTypeDef *u, const uint8_t *buf,
                                   uint16_t len, uint32_t timeout)
{
    assert(u == &uart && timeout > 0 && used + len < sizeof output);
    if (check_next_tx) {
        assert(slot && u->RxState == HAL_UART_STATE_BUSY_RX);
        check_next_tx = false;
    }
    if (inject_rx) {
        inject_rx = false;
        u->Lock = HAL_LOCKED;
        receive("S");
        assert(!slot);
        u->Lock = HAL_UNLOCKED;
        check_next_tx = !fail_tx;
    }
    if (fail_tx) {
        return HAL_ERROR;
    }
    memcpy(output + used, buf, len);
    used += len;
    output[used] = '\0';
    return HAL_OK;
}

static void receive(const char *data)
{
    while (*data) {
        assert(slot);
        *slot = (uint8_t)*data++;
        slot = NULL;
        uart.RxState = HAL_UART_STATE_READY;
        HAL_UART_RxCpltCallback(&uart);
    }
}

static void expect(const char *expected)
{
    assert(uart_cli_poll());
    assert(strcmp(output, expected) == 0);
    used = 0;
    output[0] = '\0';
}

static void test_nonblocking_fe(void)
{
    assert(slot && uart.RxState == HAL_UART_STATE_BUSY_RX);
    uart.ErrorCode = HAL_UART_ERROR_FE;
    HAL_UART_ErrorCallback(&uart);
    receive("X");
    assert(uart_cli_poll());
    fprintf(stderr, "P0-1 after FE + RX complete + poll: armed=%d busy_rx=%d error=%lu\n",
            slot != NULL, uart.RxState == HAL_UART_STATE_BUSY_RX, (unsigned long)uart.ErrorCode);
    assert(slot && uart.RxState == HAL_UART_STATE_BUSY_RX);
    receive("\nSTATUS\n");
    expect("ERR RX_OVERFLOW\nOK LED=OFF INTERVAL=2000\n");
    puts("PASS P0-1 nonblocking FE, rearm, one overflow, STATUS recovery");
}

static void test_tx_lock(void)
{
    receive("GET LED\nGET INTERVAL\nSTATUS\n");
    inject_rx = true;
    assert(uart_cli_poll());
    fprintf(stderr, "P1-1 after TX unlock: conflicts=%u armed=%d pending_tx_check=%d bytes=%zu\n",
            lock_conflicts, slot != NULL, check_next_tx, used);
    assert(lock_conflicts == 1 && slot && !check_next_tx);
    expect("OK LED=OFF\nOK INTERVAL=2000\nOK LED=OFF INTERVAL=2000\n");
    receive("TATUS\n");
    expect("OK LED=OFF INTERVAL=2000\n");
    puts("PASS P1-1 immediate RX retry, queued replies and partial command preserved");
}

int main(int argc, char **argv)
{
    puts("PC HAL stub only - no STM32 hardware");
    assert(!uart_cli_init(NULL, &gpio, 1, false));
    assert(!uart_cli_init(&uart, NULL, 1, false));
    assert(uart_cli_init(&uart, &gpio, 1, false));
    if (argc == 2 && strcmp(argv[1], "P0-1") == 0) {
        test_nonblocking_fe();
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "P1-1") == 0) {
        test_tx_lock();
        return 0;
    }
    assert(argc == 1);
    test_nonblocking_fe();
    test_tx_lock();
    assert(gpio.level == GPIO_PIN_SET);
    receive("LED");
    expect("");
    receive(" ON\nEXIT\nSTATUS\n");
    assert(used == 0 && gpio.level == GPIO_PIN_SET);
    expect("OK LED=ON\nERR CMD\nOK LED=ON INTERVAL=2000\n");
    assert(gpio.level == GPIO_PIN_RESET);
    receive("RESET\n");
    expect("OK RESET\n");
    assert(gpio.level == GPIO_PIN_SET);
    puts("PASS callback deferral, active-low mapping, EXIT disabled, RESET");
    receive("LED ");
    expect("");
    regs.SR = USART_SR_ORE;
    uart.ErrorCode = HAL_UART_ERROR_ORE;
    receive("O");
    assert(!slot && uart.ErrorCode == HAL_UART_ERROR_ORE);
    fail_rx = true;
    HAL_UART_ErrorCallback(&uart);
    assert(!uart_cli_poll());
    fail_rx = false;
    expect("");
    receive("N\nSTATUS\n");
    expect("ERR RX_OVERFLOW\nOK LED=OFF INTERVAL=2000\n");
    for (unsigned i = 0; i < 128; ++i) {
        receive("X");
    }
    expect("");
    receive("\nGET LED\n");
    expect("ERR RX_OVERFLOW\nOK LED=OFF\n");
    puts("PASS injected error callback, failed rearm and retry, queue overflow recovery");
    inject_rx = true;
    fail_tx = true;
    receive("HELP\n");
    assert(!uart_cli_poll());
    assert(slot && lock_conflicts == 2);
    fail_tx = false;
    receive("TATUS\n");
    expect("OK LED=OFF INTERVAL=2000\n");
    receive("GET LED\n");
    expect("OK LED=OFF\n");
    puts("PASS TX failure surfaced without replay");
    return 0;
}
