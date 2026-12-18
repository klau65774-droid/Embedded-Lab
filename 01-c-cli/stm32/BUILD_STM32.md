# STM32F407 HAL 接入与待验步骤

**UNVERIFIED_HW，未实测（待硬件上板验收）**。本目录提供单 UART 模板。尚无具体板型、Cube 工程、启动文件或链接脚本，未用 ARM 编译器构建。禁止将 tests/hal_stub 加入目标工程。

## 1. 配置

1. 按实际芯片封装、晶振和板卡原理图在 CubeMX / CubeIDE 建立 STM32F407 HAL 工程。确认供电、复用引脚和 LED 极性。使用兼容 3.3 V 逻辑的 USB-UART，TX 接对方 RX，RX 接对方 TX，共地。不要直接接 RS-232 电平。
2. GPIO 输出初态设为灭。选择可用 USART 异步 TX/RX，115200 bit/s、8 数据位、无校验、1 停止位、无流控。开启相应 USART 全局中断，确认生成的 IRQHandler 调用 HAL_UART_IRQHandler 并传入相同句柄。不启用 DMA、RTOS 或其他接收者。
3. 将 core/line.c、core/cli.c 和 stm32/ring_buffer.c、stm32/rx_line.c、stm32/uart_cli_port.c 按原相对目录加入工程。只引用正式 CMSIS、HAL、工程配置头和项目 core、stm32。排除旧 main.c、pc、legacy、tests。采用 GNU Arm Embedded C11/C17、Cortex-M4 Thumb，浮点 ABI 与生成工程一致。确认 unsigned 原子操作始终无锁；静态断言失败时停止构建，禁止改成裸 volatile。
4. 使用默认 HAL 弱回调覆盖方式。已有同名回调时合并处理并分流其他 UART。该串口仅供本终端使用。对照所用 [STM32F4 HAL UART 源码](https://github.com/STMicroelectronics/stm32f4xx-hal-driver/blob/master/Src/stm32f4xx_hal_uart.c) 确认 RxState、ErrorCode、回调顺序、IT 重挂及超时实现。

## 2. 在生成的 main.c 用户区接入

示例变量 huart2、LED_GPIO_Port、LED_Pin 和高电平有效 true 仅为占位。按实物替换。包含 uart_cli_port.h。完成 HAL、时钟、GPIO、USART 初始化后仅调用一次 init，主循环必须持续 poll。

~~~c
static volatile bool cli_fault;
if (!uart_cli_init(&huart2, LED_GPIO_Port, LED_Pin, true)) {
    cli_fault = true;
}
while (1) {
    if (!uart_cli_poll()) {
        cli_fault = true;
    }
}
~~~

诊断标志只供调试器查看。不得输出调试串。点击 Build Project，检查 ELF、map、栈预算、C 库 snprintf 与堆使用、原子指令及链接结果。确认 ST-LINK / SWD 连接后再下载。记录实际板型、引脚、时钟、HAL 版本和工具链。

## 3. 传输与恢复

- RX 完成中断每次入队 1 B 后重挂。遇错误待 ErrorCallback 处理，避免过早重挂清掉 ErrorCode。按项目指定 RM0090 Rev. 23 的 ORE 契约先读取 USART_SR，仅在 ORE 位仍置位时继续读取 USART_DR，标记失步并检查 HAL_UART_Receive_IT 返回值。重挂失败置重试标志，主循环检查接收状态并重试。其他接收错误也保守地按失步处理。
- 循环执行 ring_pop → 溢出检查 → line_feed → cli_execute → HAL_UART_Transmit。128 格保留 1 格，队满拒绝写。溢出后清除不可信积压并丢到新 LF。过载期不保证逐条回复，积压中的 LF 可能一起丢弃。主机应在恢复消费后发同步 LF，等 ERR RX_OVERFLOW 再继续。
- 主循环采用阻塞 TX，超时参数 100 ms。若发送失败，已执行的合法命令可能已经改变设备，poll 返回 false，不重放 TOGGLE。先查询 STATUS。持续发送可能压满队列，正常操作一问一答。

### TX 与 RX 重挂的锁冲突

若所用 HAL 版本在 HAL_UART_Transmit 期间持有 huart->Lock，接收完成回调中的 HAL_UART_Receive_IT 可能返回 HAL_BUSY。此时仅挂起 retry_rx，保留队列；其他重挂错误同时标记失步。uart_cli_poll 在入口和每次 TX 返回后立即处理重试，包括 TX 失败路径。已处于 BUSY_RX 时不重复挂接。非阻塞 FE / NE / PE 保留当前接收并清除旧 ErrorCode。上板时核对实际 HAL 版本的锁与回调时序，并用连续命令验证收发交叠。PC 替身的锁冲突为人为注入。

## 4. 现场验收

按 [验收表](../docs/ACCEPTANCE_REPORT.md) 复测 T01–T10，执行 T13–T16。T15 暂停主循环消费时须保留接收中断，另行制造 ORE 验证硬件清错与重挂。使用调试器确认失败重试，保存真实 TX/RX 原始字节、时间戳、错误计数及实物灯态，未上板前不得填 PASS。
