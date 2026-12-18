#pragma once
#include <stdint.h>

typedef struct { uint32_t counter, compare; } TIM_HandleTypeDef;
typedef struct { uint32_t raw; } ADC_HandleTypeDef;
typedef struct { uint32_t backup[2]; } RTC_HandleTypeDef;
typedef struct { uint32_t ErrorCode, flags; unsigned clears[4]; } UART_HandleTypeDef;
enum { HAL_UART_ERROR_PE=1, HAL_UART_ERROR_NE=2, HAL_UART_ERROR_FE=4, HAL_UART_ERROR_ORE=8 };
static inline void clear_uart(UART_HandleTypeDef *u, unsigned index)
{
    ++u->clears[index];
    u->flags=0; /* F4 reads SR then DR, clearing all four flags. */
}
#define __HAL_UART_CLEAR_OREFLAG(u) clear_uart((u),0)
#define __HAL_UART_CLEAR_FEFLAG(u) clear_uart((u),1)
#define __HAL_UART_CLEAR_NEFLAG(u) clear_uart((u),2)
#define __HAL_UART_CLEAR_PEFLAG(u) clear_uart((u),3)
typedef struct { unsigned id; } GPIO_TypeDef;
extern GPIO_TypeDef port_b, port_c;
#define GPIOB (&port_b)
#define GPIOC (&port_c)
typedef struct { unsigned id; } SPI_HandleTypeDef;
typedef enum { GPIO_PIN_RESET, GPIO_PIN_SET } GPIO_PinState;
typedef enum { HAL_OK, HAL_ERROR, HAL_BUSY } HAL_StatusTypeDef;
enum { GPIO_PIN_0=1, GPIO_PIN_1=2, GPIO_PIN_2=4,
       GPIO_PIN_4=16, GPIO_PIN_5=32, TIM_CHANNEL_1=0, RTC_BKP_DR0=0,
       RTC_BKP_DR1=1, __NVIC_PRIO_BITS=4 };

#define __HAL_TIM_GET_COUNTER(t) ((t)->counter)
#define __HAL_TIM_SET_COMPARE(t,ch,value) ((t)->compare=(value))
extern uint32_t mask;
extern unsigned snapshots;
static inline uint32_t __get_BASEPRI(void) { return mask; }
static inline void __set_BASEPRI(uint32_t m) { mask=m; }
static inline void __set_BASEPRI_MAX(uint32_t m) { if (m==0x30u) ++snapshots; if (!mask || m<mask) mask=m; }
static inline HAL_StatusTypeDef HAL_TIM_Base_Start(TIM_HandleTypeDef *h)
{ return h ? HAL_OK : HAL_ERROR; }
static inline HAL_StatusTypeDef HAL_TIM_Base_Start_IT(TIM_HandleTypeDef *h)
{ return HAL_TIM_Base_Start(h); }
static inline HAL_StatusTypeDef HAL_TIM_PWM_Start(TIM_HandleTypeDef *h, unsigned ch)
{ return h && !ch ? HAL_OK : HAL_ERROR; }
static inline HAL_StatusTypeDef HAL_ADC_Start(ADC_HandleTypeDef *h)
{ return h ? HAL_OK : HAL_ERROR; }
static inline uint32_t HAL_ADC_GetValue(ADC_HandleTypeDef *h) { return h->raw; }
static inline void HAL_PWR_EnableBkUpAccess(void) {}
static inline uint32_t HAL_RTCEx_BKUPRead(RTC_HandleTypeDef *h,unsigned i)
{ return h->backup[i]; }
static inline void HAL_RTCEx_BKUPWrite(RTC_HandleTypeDef *h,unsigned i,uint32_t v)
{ h->backup[i]=v; }

HAL_StatusTypeDef HAL_UART_Receive_IT(UART_HandleTypeDef *,uint8_t *,uint16_t);
HAL_StatusTypeDef HAL_UART_Transmit_IT(UART_HandleTypeDef *,uint8_t *,uint16_t);
HAL_StatusTypeDef HAL_SPI_Transmit_DMA(SPI_HandleTypeDef *,uint8_t *,uint16_t);
void HAL_GPIO_WritePin(GPIO_TypeDef *,uint16_t,GPIO_PinState);
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *,uint16_t);
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *);
void HAL_GPIO_EXTI_Callback(uint16_t);
void HAL_UART_ErrorCallback(UART_HandleTypeDef *);
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *);
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *);
void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *);
void HAL_SPI_TxCpltCallback(SPI_HandleTypeDef *);
