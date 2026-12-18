#include "board.h"
#include "telemetry.h"
#include <stdio.h>
#include <assert.h>
#include <string.h>

#ifdef P02_PROBE
/* Test-only single translation unit: inspect producer progress without
 * adding test hooks to the firmware or changing its ring capacity. */
#include "../../stm32/board.c"
#endif

TIM_HandleTypeDef htim2, htim3, htim4;
ADC_HandleTypeDef hadc1 = {2048};
RTC_HandleTypeDef hrtc;
UART_HandleTypeDef huart2;
SPI_HandleTypeDef hspi1;
uint32_t mask;
GPIO_TypeDef port_b, port_c;
unsigned snapshots;
static unsigned tx_busy_once, tx_calls, windows;
static bool dma_hold, spi_start_fail;
static GPIO_PinState cs;
static uint8_t *input;
static unsigned rx_busy, attempts;
static char output[FRAME_SIZE];
static GPIO_PinState level, drive;
static unsigned frames, now_ms;
static bool err_pixels;
static uint32_t base;
static bool timed, hold_irq, down;
static uint32_t clock_us, done_us;
static uint16_t sending;
static uint8_t *source;
static char original[FRAME_SIZE], history[16][FRAME_SIZE];
static unsigned completed;

static uint32_t serial_us(unsigned bytes)
{
    return (uint32_t)(((uint64_t)bytes*10000000u+115199u)/115200u);
}

static void complete_tx(void)
{
    if (!sending || hold_irq || (timed && clock_us < done_us)) return;
    assert(!memcmp(original,source,sending)); /* HAL still owns this memory. */
    memcpy(output,source,sending);
    output[sending]=0;
    if (timed) {
        assert(completed<16);
        memcpy(history[completed++],output,sending+1u);
    }
    sending=0;
    HAL_UART_TxCpltCallback(&huart2);
}

static void pump(void)
{
    complete_tx();
    board_step();
    if (!timed) complete_tx(); /* legacy cases complete after board_step */
}

HAL_StatusTypeDef HAL_UART_Receive_IT(UART_HandleTypeDef *u,uint8_t *p,uint16_t n)
{
    assert(u==&huart2 && n==1);
    ++attempts;
    if (rx_busy) {
        --rx_busy;
        printf("RX attempt=%u HAL_BUSY\n",attempts);
        return HAL_BUSY;
    }
    input=p;
    return HAL_OK;
}

HAL_StatusTypeDef HAL_UART_Transmit_IT(UART_HandleTypeDef *u,uint8_t *p,uint16_t n)
{
    ++tx_calls;
    if (tx_busy_once) {
        --tx_busy_once;
        return HAL_BUSY;
    }
    assert(u==&huart2 && !sending && n<sizeof output);
    source=p;
    sending=n;
    memcpy(original,p,n);
    done_us=clock_us+serial_us(n);
    return HAL_OK;
}

HAL_StatusTypeDef HAL_SPI_Transmit_DMA(SPI_HandleTypeDef *spi,uint8_t *p,uint16_t n)
{
    assert(cs==GPIO_PIN_RESET);
    if (spi_start_fail) {
        spi_start_fail=false;
        return HAL_BUSY;
    }
    if (n==6) ++windows;
    if (n==1024) {
        if (dma_hold) return HAL_OK;
        ++frames;
        const uint8_t err[] = {127,73,73,73,65,0,127,9,25,41,70,0,127,9,25,41,70};
        err_pixels = !memcmp(p,err,sizeof err);
    }
    HAL_SPI_TxCpltCallback(spi);
    return HAL_OK;
}

GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *port,uint16_t pin)
{
    assert((port==GPIOB && pin==GPIO_PIN_0) || (port==GPIOC && pin==GPIO_PIN_5));
    return port==GPIOB ? (down ? GPIO_PIN_RESET : GPIO_PIN_SET) : level;
}

void HAL_GPIO_WritePin(GPIO_TypeDef *port,uint16_t pin,GPIO_PinState value)
{
    assert(port==GPIOC);
    if (pin==GPIO_PIN_0) cs=value;
    if (pin==GPIO_PIN_4) drive=value;
}

static void step_at(uint32_t us)
{
    while (now_ms < us/1000u) {
        HAL_TIM_PeriodElapsedCallback(&htim3);
        ++now_ms;
    }
    htim2.counter=us;
    pump();
    assert(!mask);
}

static void command_line(const char *p)
{
    for (;*p;++p) {
        if (!input) return; /* Unarmed receiver cannot deliver an IRQ. */
        *input=(uint8_t)*p;
        input=NULL;
        HAL_UART_RxCpltCallback(&huart2);
        pump();
    }
}

static int uart_regressions(const Terminal *t)
{
    int failures=0;
    input=NULL;
    huart2.flags=huart2.ErrorCode=HAL_UART_ERROR_ORE;
    HAL_UART_ErrorCallback(&huart2);
    assert(!huart2.flags && huart2.clears[0]==1);
    pump();
    command_line("SET INTERVAL 2500\r\n");
    bool ok=!strcmp(output,"OK\r\n") && t->interval_ms==2500;
    printf("%s empty ORE -> SET INTERVAL 2500 expected=OK interval=%u actual=%s",
           ok?"PASS":"FAIL",(unsigned)t->interval_ms,output);
    failures+=!ok;

    uint32_t saved=t->interval_ms;
    command_line("SET INTERVAL 9999999999999abc\n");
    ok=!strcmp(output,"ERR FORMAT\r\n") && t->interval_ms==saved;
    printf("%s SET INTERVAL 9999999999999abc expected=ERR FORMAT interval=%u actual=%s",
           ok?"PASS":"FAIL",(unsigned)t->interval_ms,output);
    failures+=!ok;

    command_line("SET INTERVAL 2000");
    rx_busy=2; /* ISR rearm, then first main-loop retry */
    command_line("\n");
    assert(!rx_busy && !input);
    output[0]=0;
    unsigned before=attempts;
    for (unsigned i=0;i<8;++i) pump();
    unsigned retries=attempts-before;
    command_line("SET INTERVAL 3000\n");
    ok=retries==1 && input && !strcmp(output,"OK\r\n") && t->interval_ms==3000;
    printf("%s RX HAL_BUSY x2 -> 8 ready steps retries=%u armed=%d SET INTERVAL 3000 interval=%u reply=%s",
           ok?"PASS":"FAIL",retries,input!=NULL,(unsigned)t->interval_ms,
           *output?output:"<none>\n");
    failures+=!ok;
    return failures;
}

static void error_and_reply_tests(const Terminal *t)
{
    const unsigned errors[]={HAL_UART_ERROR_FE,HAL_UART_ERROR_NE,HAL_UART_ERROR_PE,
                             HAL_UART_ERROR_ORE|HAL_UART_ERROR_FE|HAL_UART_ERROR_NE|HAL_UART_ERROR_PE};
    for (unsigned i=0;i<4;++i) {
        huart2.flags=huart2.ErrorCode=errors[i];
        input=NULL;
        HAL_UART_ErrorCallback(&huart2);
        pump();
        assert(input && !huart2.flags);
    }
    assert(huart2.clears[0]==2 && huart2.clears[1]==1 &&
           huart2.clears[2]==1 && huart2.clears[3]==1);
    printf("PASS clear ORE=%u FE=%u NE=%u PE=%u including combined error\n",
           huart2.clears[0],huart2.clears[1],huart2.clears[2],huart2.clears[3]);

    command_line("SET INTERVAL ");
    huart2.ErrorCode=HAL_UART_ERROR_ORE;
    HAL_UART_ErrorCallback(&huart2);
    pump();
    command_line("4000\n");
    assert(!strcmp(output,"ERR FORMAT\r\n") && t->interval_ms==3000);
    *input='S';
    input=NULL;
    HAL_UART_RxCpltCallback(&huart2);
    HAL_UART_ErrorCallback(&huart2);
    pump();
    command_line("ET INTERVAL 5000\n");
    assert(!strcmp(output,"ERR FORMAT\r\n") && t->interval_ms==3000);
    puts("PASS partial and queued lines discarded through LF");

    for (unsigned i=0;i<2;++i) {
        unsigned before=tx_calls;
        tx_busy_once=1;
        output[0]=0;
        command_line(i ? "SET INTERVAL 1999\n" : "SET INTERVAL 2000\n");
        assert(tx_calls==before+1 && !output[0] && t->interval_ms==2000);
        pump();
        assert(!strcmp(output,i ? "ERR RANGE\r\n" : "OK\r\n"));
        pump();
        assert(tx_calls==before+2);
        printf("PASS TX HAL_BUSY attempts=%u reply=%s",tx_calls-before,output);
    }
}

static void spi_retry(void)
{
    Screen screen={0};
    display_queue(&screen);
    unsigned before=frames, addresses=windows;
    spi_start_fail=true;
    pump();
    assert(!spi_start_fail && cs==GPIO_PIN_SET);
    pump();
    assert(windows==addresses+1);
    dma_hold=true;
    pump();
    assert(cs==GPIO_PIN_RESET && frames==before);
    HAL_SPI_ErrorCallback(&hspi1);
    assert(cs==GPIO_PIN_SET);
    dma_hold=false;
    pump();
    pump();
    assert(cs==GPIO_PIN_SET && windows==addresses+2 && frames==before+1);
    printf("PASS SPI startup busy and DMA error: CS high, windows=%u completed=%u\n",
           windows-addresses,frames-before);
}

static uint32_t capture(unsigned count,bool corrupt)
{
    base+=2000000u;
    step_at(base);
    assert(drive==GPIO_PIN_RESET);
    step_at(base+18000);
    assert(drive==GPIO_PIN_RESET);
    uint32_t at=base+19000;
    step_at(at);
    assert(drive==GPIO_PIN_SET);
    uint8_t bytes[5]={55,0,32,1,88};
    if (corrupt) bytes[4]^=1;
    for (unsigned i=0;i<count;++i) {
        if (i==0) at+=30;
        else if (i<3) at+=80;
        else if (i%2) at+=50;
        else {
            unsigned bit=(i-4u)/2u;
            at+=bytes[bit/8] & (128u>>(bit%8)) ? 70 : 27;
        }
        htim2.counter=at;
        level=i%2 ? GPIO_PIN_SET : GPIO_PIN_RESET;
        HAL_GPIO_EXTI_Callback(GPIO_PIN_5);
        step_at(at);
    }
    return at;
}

#ifdef P02_PROBE
static void advance(uint32_t us)
{
    clock_us=us;
    step_at(us);
}

static int async_burst(void)
{
    static const char burst[] =
        "SET INTERVAL 2100\r\nSET INTERVAL 2200\r\nSET INTERVAL 2300\r\n"
        "SET INTERVAL 2400\r\nSET INTERVAL 2500\r\nSET INTERVAL 2600\r\n"
        "SET INTERVAL 2700\r\nSET INTERVAL 2800\r\nSET INTERVAL 2900\r\n";
    const unsigned bytes=sizeof burst-1u;
    timed=true;
    /* Seed a long-running device's counters; let production telemetry format it. */
    app.stats.samples=1000000;
    app.stats.failures=12345;
    app.stats.restarts=123;
    app.stats.gap_ms=2000;
    app.stats.max_step_us=200;
    app.key.latency_ms=35;
    app.report=true;
    advance(10000);
    unsigned start=clock_us, finish=done_us, drops=0, peak=0, busy_steps=0;
    assert(sending>=173 && finish-start>=15000);
    printf("TX bytes=%u start_us=%u done_us=%u duration_us=%u RX bytes=%u last_us=%u\n",
           sending,start,finish,finish-start,bytes,serial_us(bytes));
    for (unsigned i=0;i<bytes;++i) {
        assert(input && sending && !completed);
        uint8_t before=atomic_load_explicit(&head,memory_order_relaxed);
        *input=(uint8_t)burst[i];
        input=NULL;
        HAL_UART_RxCpltCallback(&huart2);
        uint8_t after=atomic_load_explicit(&head,memory_order_relaxed);
        if (after==before) ++drops;
        unsigned used=(after+128u-atomic_load_explicit(&tail,memory_order_relaxed))%128u;
        if (peak<used) peak=used;
        advance(start+serial_us(i+1u));
        if (atomic_load_explicit(&tx_busy,memory_order_relaxed)) ++busy_steps;
    }
    assert(!completed && busy_steps==bytes);
    for (unsigned at=clock_us+50;at<=start+40000u;at+=50) advance(at);
    unsigned correct=0;
    for (unsigned i=1;i<completed;++i) {
        if (!strcmp(history[i],"OK\r\n")) ++correct;
        printf("reply[%u]=%s",i,history[i]);
    }
    bool ok=!drops && correct==9 && completed==10 && app.interval_ms==2900 && !sending;
    printf("%s busy_steps=%u RX peak=%u dropped=%u replies=%u correct=%u expected=9 interval=%u\n",
           ok?"PASS":"FAIL",busy_steps,peak,drops,completed-1,correct,(unsigned)app.interval_ms);
    return ok ? 0 : 1;
}

static void async_keys(void)
{
    completed=0;
    hold_irq=true; /* Additional injected callback delay, not wire time. */
    app.report=true;
    for (unsigned ms=60;ms<=210;++ms) {
        down=(ms>=61 && ms<101) || (ms>=155 && ms<195);
        advance(ms*1000u);
    }
    assert(sending && !completed && app.key.changes==2 && key_count==2);
    printf("KEY delayed IRQ done_us=%u release_us=211000 queued=%u\n",done_us,key_count);
    hold_irq=false;
    for (unsigned ms=211;ms<=230;++ms) advance(ms*1000u);
    assert(completed==3 && !key_count && !sending);
    assert(!strcmp(history[1],"KEY pressed=61 switch=100 key_lat_ms=39 page=2\r\n"));
    assert(!strcmp(history[2],"KEY pressed=155 switch=190 key_lat_ms=35 page=3\r\n"));
    printf("PASS FIFO first %sPASS FIFO second %s",history[1],history[2]);
}

static void dirty_restart(void)
{
    /* Fault injection after virtual IO has stopped. No active external DMA. */
    assert(!sending);
    timed=false;
    now_ms=clock_us=0;
    atomic_store_explicit(&tx_busy,true,memory_order_relaxed);
    atomic_store_explicit(&head,7,memory_order_relaxed);
    atomic_store_explicit(&tail,2,memory_order_relaxed);
    atomic_store_explicit(&overrun,true,memory_order_relaxed);
    atomic_store_explicit(&rx_restart,true,memory_order_relaxed);
    atomic_store_explicit(&captured,5,memory_order_relaxed);
    atomic_store_explicit(&listening,true,memory_order_relaxed);
    consumed=2;
    discard=true;
    length=4;
    reply_pending=1;
    replies[0]="ERR FORMAT";
    key_count=1;
    output[0]=0;
    assert(board_start());
    assert(!discard && !reply_pending && !length && !key_count && !consumed);
    assert(!atomic_load_explicit(&tx_busy,memory_order_relaxed));
    assert(!atomic_load_explicit(&head,memory_order_relaxed));
    assert(!atomic_load_explicit(&tail,memory_order_relaxed));
    assert(!atomic_load_explicit(&overrun,memory_order_relaxed));
    assert(!atomic_load_explicit(&rx_restart,memory_order_relaxed));
    assert(!atomic_load_explicit(&captured,memory_order_relaxed));
    assert(!atomic_load_explicit(&listening,memory_order_relaxed));
    assert(!atomic_load_explicit(&ticks,memory_order_relaxed));
    pump();
    assert(!output[0] && app.stats.restarts==1);
    command_line("SET INTERVAL 2500\n");
    assert(!strcmp(output,"OK\r\n") && app.interval_ms==2500);
    command_line("SET INTERVAL 2000\n");
    puts("PASS dirty restart tx_busy/discard/reply_pending cleared, first command=OK");
}
#endif

int main(void)
{
    assert(board_start());
#ifdef P02_PROBE
    if (async_burst()) return 1;
    async_keys();
    dirty_restart();
#endif
    const Terminal *t=board_terminal();
    step_at(5000);
    step_at(10000);
    command_line("SET INTERVAL 1999\r\n");
    assert(!strcmp(output,"ERR RANGE\r\n") && t->interval_ms==2000);
    command_line("SET INTERVAL 2000\n");
    assert(!strcmp(output,"OK\r\n"));
    int failures=uart_regressions(t);
    if (failures) return failures;
    error_and_reply_tests(t);
    spi_retry();
    command_line("SET INTERVAL 2000\n");
    for (unsigned cut=0;cut<83;++cut) {
        uint32_t end=capture(cut,false);
        unsigned prior=snapshots;
        step_at(end+149);
        assert(snapshots==prior+1);
        assert(t->stats.samples==cut);
        unsigned phase=t->dht.phase;
        step_at(end+150);
        assert(t->stats.failures==cut+1 && t->dht.phase==DHT_OFF);
        step_at(end+151);
        if (cut>=2) assert(strstr(output,"STATE=FAULT") && err_pixels);
        printf("cut=%u phase=%u pending_149us timeout_150us failures=%u\n",
               cut,phase,(unsigned)t->stats.failures);
    }
    capture(83,true);
    assert(t->alarm.state==SENSOR_FAULT && !t->alarm.valid && t->stats.failures==84);
    fputs(output,stdout);
    uint32_t end=capture(83,false);
    step_at(end+1);
    assert(t->alarm.state==ALARM_ACTIVE && t->alarm.temp_x10==321 && !t->alarm.streak);
    assert(strstr(output,"temp=32.1") && !err_pixels && frames>0);
    fputs(output,stdout);
    unsigned resets=t->stats.restarts;
    assert(board_start() && t->stats.restarts==resets+1);
    printf("PASS 83 disconnect positions, checksum reject and recover, UART, OLED frames=%u, backup restart=%u\n",frames,(unsigned)t->stats.restarts);
    return 0;
}
