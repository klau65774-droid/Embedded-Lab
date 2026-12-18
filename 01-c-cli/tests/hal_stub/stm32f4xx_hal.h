/* Host test double only. Never include this directory in a board build. */
#ifndef P01_HAL_STUB_H
#define P01_HAL_STUB_H
#include <stdint.h>
typedef enum { HAL_OK, HAL_ERROR, HAL_BUSY } HAL_StatusTypeDef;
typedef enum { GPIO_PIN_RESET, GPIO_PIN_SET } GPIO_PinState;
typedef struct { GPIO_PinState level; } GPIO_TypeDef;
typedef struct { volatile uint32_t SR, DR; } USART_TypeDef;
enum {
    HAL_UART_ERROR_NONE = 0, HAL_UART_ERROR_PE = 1, HAL_UART_ERROR_NE = 2,
    HAL_UART_ERROR_FE = 4, HAL_UART_ERROR_ORE = 8
};
#define USART_SR_ORE 0x00000008u
enum { HAL_UNLOCKED, HAL_LOCKED };
enum { HAL_UART_STATE_READY, HAL_UART_STATE_BUSY_RX };
typedef struct {
    USART_TypeDef *Instance;
    volatile uint32_t ErrorCode, RxState, Lock;
} UART_HandleTypeDef;
void HAL_GPIO_WritePin(GPIO_TypeDef *, uint16_t, GPIO_PinState);
HAL_StatusTypeDef HAL_UART_Receive_IT(UART_HandleTypeDef *, uint8_t *, uint16_t);
HAL_StatusTypeDef HAL_UART_Transmit(UART_HandleTypeDef *, const uint8_t *, uint16_t, uint32_t);
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *);
void HAL_UART_ErrorCallback(UART_HandleTypeDef *);
#endif
