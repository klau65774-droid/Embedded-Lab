#include "board.h"
#include <string.h>
#include <stdatomic.h>

/* Columns, bit 0 at top. Only glyphs used by the three views. */
static const uint8_t font[91][5] = {
    ['0']={62,81,73,69,62}, ['1']={0,66,127,64,0}, ['2']={98,81,73,73,70},
    ['3']={34,65,73,73,54}, ['4']={24,20,18,127,16}, ['5']={39,69,69,69,57},
    ['6']={60,74,73,73,48}, ['7']={1,113,9,5,3}, ['8']={54,73,73,73,54},
    ['9']={6,73,73,41,30}, ['.']={0,96,96,0,0}, ['-']={8,8,8,8,8},
    ['/']={64,32,16,8,4}, ['%']={67,35,16,100,98},
    ['A']={126,9,9,9,126}, ['B']={127,73,73,73,54}, ['C']={62,65,65,65,34},
    ['D']={127,65,65,34,28}, ['E']={127,73,73,73,65}, ['F']={127,9,9,9,1},
    ['G']={62,65,73,73,122}, ['H']={127,8,8,8,127}, ['I']={0,65,127,65,0},
    ['J']={32,64,65,63,1}, ['K']={127,8,20,34,65}, ['L']={127,64,64,64,64},
    ['M']={127,2,12,2,127}, ['N']={127,4,8,16,127}, ['O']={62,65,65,65,62},
    ['P']={127,9,9,9,6}, ['Q']={62,65,81,33,94}, ['R']={127,9,25,41,70},
    ['S']={38,73,73,73,50}, ['T']={1,1,127,1,1}, ['U']={63,64,64,64,63},
    ['V']={31,32,64,32,31}, ['W']={127,32,24,32,127}, ['X']={99,20,8,20,99},
    ['Y']={3,4,120,4,3}, ['Z']={97,81,73,69,67}
};

static enum { RESET_LOW, RESET_HIGH, ADDRESS, PIXELS } phase;
static uint32_t mark;
static _Atomic bool busy, pending, failed;
static bool init_in_flight;
static Screen queued;
static uint8_t buffer[1024];
static uint8_t init[] = {
    0xae,0xd5,0x80,0xa8,63,0xd3,0,0x40,0x8d,0x14,0x20,0,0xa1,0xc8,
    0xda,0x12,0x81,0x7f,0xd9,0xf1,0xdb,0x40,0xa4,0xa6,0xaf
};
static uint8_t window[] = {0x21,0,127,0x22,0,7};

void display_reset(uint32_t now)
{
    atomic_store_explicit(&busy,false,memory_order_relaxed);
    atomic_store_explicit(&pending,false,memory_order_relaxed);
    atomic_store_explicit(&failed,false,memory_order_relaxed);
    init_in_flight = false;
    queued = (Screen){0};
    memset(buffer,0,sizeof buffer);
    HAL_GPIO_WritePin(GPIOC,GPIO_PIN_0,GPIO_PIN_SET);
    HAL_GPIO_WritePin(GPIOC,GPIO_PIN_2,GPIO_PIN_RESET);
    phase = RESET_LOW;
    mark = now;
}

void display_queue(const Screen *s)
{
    queued = *s;
    atomic_store_explicit(&pending,true,memory_order_relaxed);
}

static void spi_release_cs(void)
{
    HAL_GPIO_WritePin(GPIOC,GPIO_PIN_0,GPIO_PIN_SET);
    atomic_store_explicit(&busy,false,memory_order_release);
}

void HAL_SPI_TxCpltCallback(SPI_HandleTypeDef *spi)
{
    if (spi == &hspi1) spi_release_cs();
}

void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *spi)
{
    if (spi != &hspi1) return;
    atomic_store_explicit(&pending,true,memory_order_relaxed);
    atomic_store_explicit(&failed,true,memory_order_relaxed);
    spi_release_cs();
}

static bool transfer(uint8_t *bytes, uint16_t count, bool data)
{
    HAL_GPIO_WritePin(GPIOC,GPIO_PIN_1,data ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOC,GPIO_PIN_0,GPIO_PIN_RESET);
    init_in_flight = phase == RESET_HIGH;
    atomic_store_explicit(&busy,true,memory_order_relaxed);
    if (HAL_SPI_Transmit_DMA(&hspi1,bytes,count) == HAL_OK) return true;
    spi_release_cs();
    return false;
}

void display_step(uint32_t now)
{
    if (atomic_load_explicit(&busy,memory_order_acquire)) return;
    /* Partial pixel transfers must restart at the window command. */
    if (atomic_exchange_explicit(&failed,false,memory_order_relaxed))
        phase = init_in_flight ? RESET_HIGH : ADDRESS;
    switch (phase) {
    case RESET_LOW:
        if (due(now,mark,5)) {
            HAL_GPIO_WritePin(GPIOC,GPIO_PIN_2,GPIO_PIN_SET);
            mark = now;
            phase = RESET_HIGH;
        }
        break;
    case RESET_HIGH:
        if (due(now,mark,5) && transfer(init,sizeof init,false)) phase = ADDRESS;
        break;
    case ADDRESS:
        if (atomic_load_explicit(&pending,memory_order_relaxed) && transfer(window,sizeof window,false)) phase = PIXELS;
        break;
    case PIXELS:
        memset(buffer,0,sizeof buffer);
        for (unsigned y=0;y<8;++y) {
            for (unsigned x=0;x<21 && queued.line[y][x];++x) {
                unsigned char c = (unsigned char)queued.line[y][x];
                if (c <= 'Z') memcpy(buffer+128*y+6*x,font[c],5);
            }
        }
        atomic_store_explicit(&pending,false,memory_order_relaxed); /* An immediate error callback can set it again. */
        if (transfer(buffer,sizeof buffer,true)) phase = ADDRESS;
        else atomic_store_explicit(&pending,true,memory_order_relaxed);
        break;
    }
}
