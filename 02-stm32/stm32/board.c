#include "board.h"
#include "telemetry.h"
#include <string.h>
#include <stdio.h>
#include <stdatomic.h>
#include <inttypes.h>

static Terminal app;
static _Atomic uint32_t ticks;
static uint8_t rx_byte;
static uint8_t rx[128];
static _Atomic uint8_t head, tail;
static _Atomic bool overrun, tx_busy, rx_restart;
static char tx[FRAME_SIZE], line[48];
/* command() returns literals. Only tx is lent to the UART until completion. */
enum { REPLIES=8, KEYS=4 };
static const char *replies[REPLIES];
static unsigned reply_pending, reply_read, length;
static bool discard;
typedef struct { uint32_t pressed_ms, latency_ms; unsigned page; } KeyEvent;
static KeyEvent keys[KEYS];
static unsigned key_read, key_count;
static struct { uint32_t us; bool high; } edges[88];
static _Atomic unsigned captured;
static _Atomic bool listening;
static unsigned consumed;

static uint32_t micros(void)
{
    return __HAL_TIM_GET_COUNTER(&htim2);
}

const Terminal *board_terminal(void)
{
    return &app;
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *timer)
{
    if (timer == &htim3) atomic_fetch_add_explicit(&ticks,1u,memory_order_relaxed);
}

void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
    if (pin != GPIO_PIN_5 || !atomic_load_explicit(&listening,memory_order_acquire)) return;
    unsigned i = atomic_load_explicit(&captured,memory_order_relaxed);
    if (i < 88u) {
        edges[i].us = micros();
        edges[i].high = HAL_GPIO_ReadPin(GPIOC,GPIO_PIN_5) == GPIO_PIN_SET;
        atomic_store_explicit(&captured,i+1u,memory_order_release);
    }
}

static void drain_edges(void)
{
    if (!atomic_load_explicit(&listening,memory_order_relaxed)) return;
    /* NVIC_GROUP_4: USART2=1, TIM3=2, EXTI9_5=3, SPI DMA=5.
     * From RESPONSE through BIT_HIGH, BASEPRI=0x30 only surrounds two snapshot reads.
     * PRIMASK blackout = 0 us. 5 ms / 86.8 us = ~58 UART bytes.
     * Never hold the mask for the frame. Measure snapshot latency on target. */
    uint32_t saved = __get_BASEPRI();
    __set_BASEPRI_MAX(3u << (8u-__NVIC_PRIO_BITS));
    unsigned end = atomic_load_explicit(&captured,memory_order_acquire);
    uint32_t now = micros();
    __set_BASEPRI(saved);
    for (; consumed < end; ++consumed)
        dht_edge(&app.dht,edges[consumed].us,edges[consumed].high);
    if (end == atomic_load_explicit(&captured,memory_order_acquire)) dht_expire(&app.dht,now);
    if (app.dht.phase == COMPLETE || app.dht.phase == BAD)
        atomic_store_explicit(&listening,false,memory_order_relaxed);
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *uart)
{
    if (uart != &huart2) return;
    uint8_t pos = atomic_load_explicit(&head,memory_order_relaxed);
    uint8_t next = (pos+1u) % sizeof rx;
    if (next == atomic_load_explicit(&tail,memory_order_acquire)) atomic_store_explicit(&overrun,true,memory_order_release);
    else {
        rx[pos] = rx_byte;
        atomic_store_explicit(&head,next,memory_order_release);
    }
    if (HAL_UART_Receive_IT(uart,&rx_byte,1) != HAL_OK) atomic_store_explicit(&rx_restart,true,memory_order_release);
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *uart)
{
    if (uart == &huart2) {
        /* F4: all four macros read SR then DR. One sequence clears
         * simultaneous flags; repeated DR reads could consume a new byte. */
        uint32_t errors = uart->ErrorCode;
        if (errors & HAL_UART_ERROR_ORE) __HAL_UART_CLEAR_OREFLAG(uart);
        else if (errors & HAL_UART_ERROR_FE) __HAL_UART_CLEAR_FEFLAG(uart);
        else if (errors & HAL_UART_ERROR_NE) __HAL_UART_CLEAR_NEFLAG(uart);
        else if (errors & HAL_UART_ERROR_PE) __HAL_UART_CLEAR_PEFLAG(uart);
        atomic_store_explicit(&overrun,true,memory_order_release);
        atomic_store_explicit(&rx_restart,true,memory_order_release);
    }
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *uart)
{
    if (uart == &huart2) atomic_store_explicit(&tx_busy,false,memory_order_release);
}

static bool send_frame(char *frame)
{
    atomic_store_explicit(&tx_busy,true,memory_order_relaxed);
    if (HAL_UART_Transmit_IT(&huart2,(uint8_t *)frame,(uint16_t)strlen(frame)) == HAL_OK)
        return true;
    atomic_store_explicit(&tx_busy,false,memory_order_relaxed);
    return false;
}

static void uart_step(void)
{
    if (atomic_exchange_explicit(&rx_restart,false,memory_order_acquire)) {
        if (HAL_UART_Receive_IT(&huart2,&rx_byte,1) != HAL_OK) atomic_store_explicit(&rx_restart,true,memory_order_release);
    }
    uint8_t pos = atomic_load_explicit(&tail,memory_order_relaxed);
    if (atomic_exchange_explicit(&overrun,false,memory_order_acquire)) {
        uint8_t end = atomic_load_explicit(&head,memory_order_acquire);
        discard = length > 0 || pos != end;
        length = 0;
        /* Consume through the next LF, including an LF already in the queue. */
    }
    /* Bound work to the snapshot. No dependency on TX completion. */
    uint8_t end = atomic_load_explicit(&head,memory_order_acquire);
    while (pos != end && reply_pending < REPLIES) {
        char c = (char)rx[pos];
        pos = (pos+1u)%sizeof rx;
        atomic_store_explicit(&tail,pos,memory_order_release);
        if (c=='\n') {
            if (length && line[length-1]=='\r') --length;
            line[length] = '\0';
            replies[(reply_read+reply_pending)%REPLIES] =
                discard ? "ERR FORMAT" : command(&app,line);
            ++reply_pending;
            length = 0;
            discard = false;
        } else if (!c || length >= sizeof line-1u) discard = true;
        else line[length++] = c;
    }

    if (atomic_load_explicit(&tx_busy,memory_order_acquire)) return;
    if (reply_pending) {
        int n = snprintf(tx,sizeof tx,"%s\r\n",replies[reply_read]);
        if (n < 0 || (size_t)n >= sizeof tx)
            memcpy(tx,"ERR FORMAT\r\n",sizeof "ERR FORMAT\r\n");
        if (send_frame(tx)) {
            reply_read = (reply_read+1u)%REPLIES;
            --reply_pending;
        }
    } else if (app.report) {
        telemetry(&app,tx);
        if (send_frame(tx)) app.report = false;
    } else if (key_count) {
        KeyEvent e = keys[key_read];
        int n = snprintf(tx,sizeof tx,"KEY pressed=%" PRIu32 " switch=%" PRIu32
                 " key_lat_ms=%" PRIu32 " page=%u\r\n",e.pressed_ms,
                 e.pressed_ms+e.latency_ms,e.latency_ms,e.page);
        if (n < 0 || (size_t)n >= sizeof tx)
            memcpy(tx,"ERR FORMAT\r\n",sizeof "ERR FORMAT\r\n");
        if (send_frame(tx)) {
            key_read = (key_read+1u)%KEYS;
            --key_count;
        }
    }
}

/* Startup contract: previous transfers/IRQs have been quiesced by the caller. */
bool board_start(void)
{
    atomic_store_explicit(&ticks,0u,memory_order_relaxed);
    atomic_store_explicit(&head,0u,memory_order_relaxed);
    atomic_store_explicit(&tail,0u,memory_order_relaxed);
    atomic_store_explicit(&overrun,false,memory_order_relaxed);
    atomic_store_explicit(&rx_restart,false,memory_order_relaxed);
    atomic_store_explicit(&tx_busy,false,memory_order_relaxed);
    atomic_store_explicit(&listening,false,memory_order_relaxed);
    atomic_store_explicit(&captured,0u,memory_order_relaxed);
    rx_byte = 0;
    consumed = length = reply_read = reply_pending = key_read = key_count = 0;
    discard = false;
    memset(rx,0,sizeof rx);
    memset(edges,0,sizeof edges);
    memset(tx,0,sizeof tx);
    memset(line,0,sizeof line);
    memset(keys,0,sizeof keys);
    memset(replies,0,sizeof replies);
    terminal_init(&app,0,0);
    display_reset(0);
    if (HAL_TIM_Base_Start(&htim2)!=HAL_OK ||
        HAL_TIM_Base_Start_IT(&htim3)!=HAL_OK ||
        HAL_TIM_PWM_Start(&htim4,TIM_CHANNEL_1)!=HAL_OK ||
        HAL_ADC_Start(&hadc1)!=HAL_OK ||
        HAL_UART_Receive_IT(&huart2,&rx_byte,1)!=HAL_OK) return false;
    HAL_PWR_EnableBkUpAccess();
    uint32_t resets = 0;
    if (HAL_RTCEx_BKUPRead(&hrtc,RTC_BKP_DR0) == 0x50303231u)
        resets = HAL_RTCEx_BKUPRead(&hrtc,RTC_BKP_DR1)+1u;
    HAL_RTCEx_BKUPWrite(&hrtc,RTC_BKP_DR1,resets);
    HAL_RTCEx_BKUPWrite(&hrtc,RTC_BKP_DR0,0x50303231u);
    HAL_GPIO_WritePin(GPIOC,GPIO_PIN_4,GPIO_PIN_SET);
    app.stats.restarts = resets;
    return true;
}

void board_step(void)
{
    uint32_t begin = micros();
    drain_edges();
    uint32_t now = atomic_load_explicit(&ticks,memory_order_relaxed);
    unsigned changes = app.key.changes;
    bool down = HAL_GPIO_ReadPin(GPIOB,GPIO_PIN_0)==GPIO_PIN_RESET;
    BusAction action = schedule(&app,now,down,(uint16_t)HAL_ADC_GetValue(&hadc1));
    if (action == DRIVE_LOW) HAL_GPIO_WritePin(GPIOC,GPIO_PIN_4,GPIO_PIN_RESET);
    if (action == RELEASE) {
        consumed = 0;
        atomic_store_explicit(&captured,0u,memory_order_release);
        dht_release(&app.dht,micros());
        atomic_store_explicit(&listening,true,memory_order_release);
        HAL_GPIO_WritePin(GPIOC,GPIO_PIN_4,GPIO_PIN_SET);
    }
    /* Full FIFO preserves the oldest four unsent events. */
    if (app.key.changes != changes && key_count < KEYS) {
        keys[(key_read+key_count)%KEYS] = (KeyEvent){
            app.key.pressed_ms,app.key.latency_ms,app.page+1u
        };
        ++key_count;
    }
    __HAL_TIM_SET_COMPARE(&htim4,TIM_CHANNEL_1,alarm_pwm(app.alarm.state,now));
    if (app.redraw) {
        Screen s;
        oled_render(&app,&s);
        display_queue(&s);
        app.redraw = false;
    }
    display_step(now);
    uart_step();
    record_step(&app.stats,begin,micros());
}
