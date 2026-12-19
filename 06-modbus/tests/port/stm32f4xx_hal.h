#ifndef P06_PC_HAL_H
#define P06_PC_HAL_H

/* Host-only event model. Values are distinct within each modeled register. */
#include <stdint.h>

typedef struct { uint32_t SR, DR, CR1, CR3; } USART_TypeDef;
typedef struct { uint32_t CR1, PSC, CNT, ARR, EGR, DIER, SR; } TIM_TypeDef;
typedef struct { uint32_t IDR, ODR; } GPIO_TypeDef;
typedef struct { uint32_t Pin, Mode, Pull, Speed, Alternate; } GPIO_InitTypeDef;
typedef struct { uint32_t CFGR; } RCC_TypeDef;
typedef struct { uint32_t EXTICR[4]; } SYSCFG_TypeDef;
typedef struct { uint32_t RTSR, FTSR, IMR, PR; } EXTI_TypeDef;
typedef struct {
    USART_TypeDef *Instance;
    struct {
        uint32_t BaudRate, WordLength, Parity, StopBits, Mode, HwFlowCtl, OverSampling;
    } Init;
} UART_HandleTypeDef;

extern USART_TypeDef usart2;
extern TIM_TypeDef timer2;
extern GPIO_TypeDef port_a, port_d;
extern RCC_TypeDef rcc;
extern EXTI_TypeDef exti;
extern SYSCFG_TypeDef syscfg;
extern uint32_t primask, pclk_hz;
#define USART2 (&usart2)
#define TIM2 (&timer2)
#define GPIOA (&port_a)
#define GPIOD (&port_d)
#define RCC (&rcc)
#define EXTI (&exti)
#define SYSCFG (&syscfg)

enum {
    USART_SR_PE = 1u, USART_SR_FE = 2u, USART_SR_NE = 4u, USART_SR_ORE = 8u,
    USART_SR_RXNE = 32u, USART_SR_TC = 64u, USART_SR_TXE = 128u,
    USART_CR1_RE = 4u, USART_CR1_RXNEIE = 32u, USART_CR1_TCIE = 64u,
    USART_CR1_TXEIE = 128u, USART_CR1_PEIE = 256u, USART_CR3_EIE = 1u,
    UART_WORDLENGTH_9B = 9, UART_PARITY_EVEN = 2, UART_STOPBITS_1 = 1,
    UART_MODE_TX_RX = 3, UART_HWCONTROL_NONE = 0, UART_OVERSAMPLING_16 = 16,
    TIM_CR1_CEN = 1, TIM_CR1_URS = 4, TIM_CR1_OPM = 8,
    TIM_SR_UIF = 1, TIM_EGR_UG = 1, TIM_DIER_UIE = 1,
    EXTI_RTSR_TR3 = 8, EXTI_FTSR_TR3 = 8, EXTI_IMR_MR3 = 8,
    SYSCFG_EXTICR1_EXTI3 = 0xF000, RCC_CFGR_PPRE1_2 = 0x1000,
    GPIO_PIN_1 = 2, GPIO_PIN_2 = 4, GPIO_PIN_3 = 8, GPIO_PIN_12 = 4096,
    GPIO_PIN_RESET = 0, GPIO_PIN_SET = 1, GPIO_MODE_OUTPUT_PP = 1,
    GPIO_MODE_AF_PP = 2, GPIO_NOPULL = 0, GPIO_PULLUP = 1,
    GPIO_SPEED_FREQ_HIGH = 2, GPIO_AF7_USART2 = 7, HAL_OK = 0
};

#define __get_PRIMASK() (primask)
#define __disable_irq() (primask = 1)
#define __set_PRIMASK(value) (primask = (value))
#define __HAL_UART_CLEAR_PEFLAG(h) ((h)->Instance->SR = 0)
#define __HAL_GPIO_EXTI_CLEAR_IT(p) (exti.PR &= ~(uint32_t)(p))
#define __HAL_GPIO_EXTI_GET_IT(p) (exti.PR & (p))
#define __HAL_RCC_USART2_FORCE_RESET() (usart2 = (USART_TypeDef){0})
#define __HAL_RCC_TIM2_FORCE_RESET() (timer2 = (TIM_TypeDef){0})
#define __HAL_RCC_USART2_RELEASE_RESET() ((void)0)
#define __HAL_RCC_TIM2_RELEASE_RESET() ((void)0)
#define __HAL_RCC_GPIOA_CLK_ENABLE() ((void)0)
#define __HAL_RCC_GPIOD_CLK_ENABLE() ((void)0)
#define __HAL_RCC_SYSCFG_CLK_ENABLE() ((void)0)
#define __HAL_RCC_TIM2_CLK_ENABLE() ((void)0)
#define __HAL_RCC_USART2_CLK_ENABLE() ((void)0)
#define HAL_RCC_GetPCLK1Freq() (pclk_hz)
#define HAL_NVIC_SetPriority(irq, pri, sub) ((void)0)
#define HAL_NVIC_EnableIRQ(irq) ((void)0)
#define HAL_NVIC_DisableIRQ(irq) ((void)0)
#define HAL_GPIO_Init(port, config) ((void)(config))

int HAL_UART_Init(UART_HandleTypeDef *huart);
void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint32_t pin, uint32_t value);

#endif
