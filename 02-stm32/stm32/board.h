#pragma once
#include "stm32f4xx_hal.h"
#include "scheduler.h"
#include "oled_view.h"

/* CubeMX generates and initializes these handles before board_start(). */
extern TIM_HandleTypeDef htim2, htim3, htim4;
extern ADC_HandleTypeDef hadc1;
extern UART_HandleTypeDef huart2;
extern SPI_HandleTypeDef hspi1;
extern RTC_HandleTypeDef hrtc;

bool board_start(void);
void board_step(void);
const Terminal *board_terminal(void);
void display_reset(uint32_t now);
void display_queue(const Screen *s);
void display_step(uint32_t now);
