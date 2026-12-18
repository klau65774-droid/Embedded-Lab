# STM32F407 接线与 CubeMX 配置

**UNVERIFIED_HW，未实测（待硬件上板验收）**。以可引出以下管脚的 F407、3.3 V 兼容模块为例。请按具体板原理图核对跳线、板载外设占用与供电，所有模块共地。

```text
3V3 ── 4.7k ──┬── DHT11 DATA
               ├── PC4 开漏输出，初始高
               └── PC5 EXTI 双边沿输入
3V3 ── 10k 电位器 ── GND      滑端 ── PA0
PB0 上拉 ── 常开按键 ── GND
PB6 ── 1k ── LED 阳极，阴极 ── GND
PA2 TX ── USB-TTL RX       PA3 RX ── USB-TTL TX
PA5 SCK / PA7 MOSI ── SSD1306 D0 / D1
PC0 / PC1 / PC2 ── SSD1306 CS / DC / RES
```

使用 3.3 V TTL。选用明确支持 3.3 V 的 DHT11 模块，避免把数据线上拉到 5 V。LED 为本实现的 PWM 负载，替换为低压蜂鸣器前需按额定电流和类型设计驱动。SSD1306 为 128×64 四线 SPI，内部电荷泵，CS 初始高，DC/RES 推挽。

|资源|配置建议|用途|
|---|---|---|
|系统|SYSCLK/HCLK 168 MHz，APB1 /4，APB2 /2|APB1 定时器时钟 84 MHz|
|TIM2|PSC 83，ARR 0xFFFFFFFF，向上，无更新中断|1 MHz 自由计时，32 位差值|
|TIM3|PSC 83，ARR 999，更新中断|1 kHz 应用 tick，HAL 自身 SysTick 保留|
|TIM4 CH1|PSC 83，ARR 999，PWM1，高有效，PB6 AF2|1 kHz，CCR 为千分比|
|ADC1 IN0|PA0 模拟，PCLK2 /4，12 位右对齐，软件启动、连续转换，采样 144 cycles|读最新 DR|
|USART2|PA2/3 AF7，115200 8N1，无流控，开 IRQ|IT 收发，128 字节 RX 环形缓冲|
|SPI1|AF5，主机，8 位 MSB，模式 0，分频 16，软件 NSS|5.25 MHz，TX DMA2 Stream3 Channel3，正常模式，内存递增，字节对齐，开启 DMA IRQ|
|RTC|启用 PWR 与 RTC 时钟及备份域，保留 DR0/DR1|DR0 标记，DR1 记录自标记建立以来的后续启动，备份域失电清零|

NVIC_PRIORITYGROUP_4 下设 USART2 抢占优先级 1、TIM3 为 2、EXTI9_5 为 3、DMA2 Stream3 为 5。PC5 双沿送入 EXTI9_5，务必使能 GPIOC 和 SYSCFG。数据阶段仅在读取边沿数量和 TIM2 时保存并设置 BASEPRI=0x30，随后还原。全局关中断时间为设计值 0 µs。115200 8N1 每字节约 86.8 µs，5 ms 可到达约 58 字节，不能整帧关中断。88 项时间戳缓冲容纳释放沿、应答、数据和尾沿；每段 150 µs 截止，无 GPIO 自旋。具体抢占延迟、毛刺、ORE 和 DMA 时间待测。

将 core 和 stm32 的 .c 加入 CubeF4 工程，并加同名头文件目录。启用 HAL TIM、ADC、GPIO、UART、SPI、DMA、PWR、RTC 与 RTCEx，使用全局句柄，勿加入 tests/hal_stub。CubeMX 初始化 GPIO、DMA、TIM2/3/4、ADC1、USART2、SPI1、RTC 后，在 main 的用户区加入下列调用。确保生成的各 IRQ 调用对应 HAL handler，回调由 board.c 和 display.c 提供，若工程已有同名回调需合并分发。DMA 缓冲放在可访问的 SRAM，避开 CCM。

```c
#include "board.h"
/* after MX_*_Init */
if (!board_start()) Error_Handler();
for (;;) board_step();
```

资料：[RM0090](https://www.st.com/resource/en/reference_manual/dm00031020-stm32f405-415-stm32f407-417-stm32f427-437-and-stm32f429-439-advanced-arm-based-32-bit-mcus-stmicroelectronics.pdf)、[PM0214](https://www.st.com/resource/en/programming_manual/pm0214-stm32-cortexm4-mcus-and-mpus-programming-manual-stmicroelectronics.pdf)、[SSD1306](https://cdn-shop.adafruit.com/datasheets/SSD1306.pdf)、[DHT11 与论文书目](refs.bib)。
