# 硬件未实测诚实声明（UNVERIFIED_HW）

- **项目**：`02-stm32-env-alarm`（STM32F407 非阻塞环境采集与报警终端）
- **当前状态**：**尚未进行真实 STM32F407 开发板与外设（DHT11 / 电位器 / OLED / 按键 / PWM / UART）上板实测**。PC 端 2 小时加速仿真日志仅代表逻辑与状态机验证，绝不冒充实板 2 小时运行。

## 待补齐实物证据清单（上板 Bring-up 验收）

1. **硬件接线与外设核对**：STM32F407 与 DHT11、电位器 ADC、OLED、按键、PWM LED/蜂鸣器、3.3 V USB-TTL 实物接线照片及电平核对。
2. **DWT / 逻辑分析仪时序实测**：抓取 10 ms 按键扫描抖动、按键按下至 OLED 切页端到端延迟（`[30 ms, 50 ms]`），以及 DHT11 40-bit 读取窗口并发 115200 UART 时的 `USART_SR.ORE` 实测计数。
3. **真实拔插与回差实测**：物理拔掉 DHT11 触发连续 3 次失败后 OLED 显示 `ERR / --.- C` 与串口 `STATE=FAULT` 的实拍/日志，以及电位器旋钮跨越 `2.0 ℃` 回差带实测。
4. **实板 2 小时连续运行日志**：真实 STM32F407 采集的 2 小时串口遥测原始日志（`tick, temp, humi, th, alarm, sensor_state, fail_cnt, key_lat_ms`）。
