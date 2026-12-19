# P06（06-modbus）独立红队评审报告 · Round 1（终审）

## 1. 评审结论

- **终审状态**：`APPROVED`（一次通过，零返工）
- **总分**：**98 / 100**
- **缺陷统计**：P0 = 0，P1 = 0，P2 = 2（非阻塞工程建议）
- **隐私与仓库卫生**：覆盖 `06-modbus/` 全部 35 个可追踪文件（`build/`、`*.exe`、`*.axf`、`*.bin`、`*.map`、`__pycache__/` 已由 `.gitignore` 排除），隐私信息、本机绝对路径与 Rule #6 越权自评均 **0 命中**。
- **独立复跑验证**：审核方已直接在本机复跑 `test_core_O2.exe`（524,123 项检查，exit=0）、`test_port_default_O2.exe`（exit=0）与 `test_core_ubsan.exe`（524,123 项检查，exit=0），并逐行核验 `O0.log`、`O2.log`、`ubsan.log` 与 `arm.log`。

## 2. 五维量化评分

| 评审维度 | 得分 | 核心依据 |
| :--- | :---: | :--- |
| 需求与协议一致性 | 25 / 25 | 完整覆盖 `0x03`/`0x06`/`0x10`、四保持寄存器映射（含 RO/RW 权限、`-200..800` 阈值与 `0/1` LED）、异常码 `0x01`/`0x02`/`0x03` 与标准 CRC16 向量 `01 03 00 00 00 04 -> 44 09` |
| 边界与异常安全 | 24 / 25 | 32 位无符号地址防回绕、规避 C17 有符号强转实现定义行为、`0x10` 两阶段原子提交、全部静默丢弃分支、`USART_SR_TC` + `105 µs` 保护与 TX 卡死看门狗均达标；-1 见 P2-1 |
| 架构与可移植性 | 20 / 20 | `core/` 纯 C17 零动态分配，PC 管道仿真与 STM32F407 共用核心；Arm Compiler 6.19（`-std=c17 -O2 -Wall -Wextra -Wpedantic -Werror`）零警告交叉编译并链接 5688 B 镜像，校验向量表 |
| 测试证据真实与完备度 | 19 / 20 | `-g -O0`、`-O2`、`-g -O1 UBSan 陷阱` 三配置全通，含 524,123 项 C 穷举、三组波特率/t3.5 IRQ 桩、182 帧主站原始 hex 日志、100/100 轮询与 8N1 失配排查；-1 真实 RS-485 总线与示波器波形为 `UNVERIFIED_HW` |
| 工程可维护与答辩就绪度 | 10 / 10 | `README.md`、`REGISTER_MAP.md`、`TROUBLESHOOTING_RS485.md`、`ENGINEERING_TRACE.md`、学术条款与文献映射清晰准确 |

## 3. 八大工业协议陷阱与四大红队反例核验

| 核验项 | 源码 / 证据定位 | 核验结论 |
| :--- | :--- | :---: |
| CRC16-Modbus（`0xFFFF`/`0xA001`/LSB-first） | `core/modbus_crc.c:3-14`、`core/modbus_rtu_slave.c:11-17`、`test_core.c:36-48` | PASS（`01 03 00 00 00 04 -> 44 09`，64 bit 全单比特翻转验证） |
| 有符号负温编码（`-5.5 ℃ = FF C9`） | `core/reg_map.c:6,47`、`tools/modbus_master_verify.py:123,132`、`O2.log:37-40` | PASS（大端补码 `FF C9` 正确解析为 `-5.5 ℃`，65,536 阈值全穷举） |
| 反例 1：`0x10` 原子提交与畸形长度防越界 | `core/modbus_rtu_slave.c:19-39`、`core/reg_map.c:31-61`、`O2.log:111-114`、`test_core.c:108-128` | PASS（`01 10 00 02 00 02 04 00 FA 00 02 D3 86 -> 01 90 03 0C 01`，复读原值 `350/1` 零污染；64,768 组长度/字节数组合 UBSan 全通） |
| 反例 2：STM32 偶校验 `UART_WORDLENGTH_9B` | `stm32/rs485_port.c:133-139`、`tests/port/test_port.c:32` | PASS（显式配置 `UART_WORDLENGTH_9B` + `UART_PARITY_EVEN` + `UART_STOPBITS_1`） |
| 反例 3：等待 `USART_SR_TC` + 1 bit 保护再拉低 DE | `stm32/rs485_port.c:196-221,234-264`、`tests/port/test_port.c:80-106,184-198` | PASS（仅等 `TXE` 时 DE 维持高电平，观测 `USART_SR_TC` 后经 `TIM2` 定时 `105 µs` 才拉低 `PA1`，另含卡死复位保护） |
| 反例 4：异站/错 CRC/短帧/超长帧 100% 静默 | `core/modbus_rtu_slave.c:44-51`、`O2.log:157-192` | PASS（`bad-crc`、`wrong-unit`、`broadcast`、`short-0..3`、`oversize-257` 等 10 组场景均 `bytes=0` 静默且下帧即恢复） |
| `t1.5`/`t3.5` 硬件定时器与 11-bit 计算 | `stm32/rs485_port.h:17-30`、`stm32/rs485_port.c:6-16,60-68,118-127` | PASS（9600 下 `Tchar=1145.83 µs`、`MAX_RX_INTERVAL_US=2864 µs`、`t3.5=4500 µs`；>19200 bps 切 `750/1750 µs`；`TIM_CR1_OPM \| TIM_CR1_URS` 防软件 `UG` 误触发） |
| 100 次轮询、8N1 失配排查与 `UNVERIFIED_HW` 边界 | `O0.log`/`O2.log`/`ubsan.log`、`arm.log`、`docs/TROUBLESHOOTING_RS485.md` | PASS（三配置 100/100 轮询全过，使用 `time.perf_counter()`，全量标注 `UNVERIFIED_HW` 与固定测试值） |

## 4. 缺陷与改进清单

- **P0 阻断项**：无。
- **P1 重要项**：无。
- **P2-1（非阻塞建议，`stm32/rs485_port.c:190-191`）**：在 `finish_frame()` 中，若 `tx_count > 0` 且在 `mb_rtu_handle()` 校验期间 `bus_active()` 仅因 `PA3` 线路毛刺置位了 `EXTI3->PR`（未伴随后续完整字符产生 `RXNE`）而提前返回，当前分支未清除 `EXTI3->PR` 也未重装 `t3.5` 同步窗口。后续上板做抗干扰实测时，建议在该分支统一执行 `__HAL_GPIO_EXTI_CLEAR_IT(RX_PIN)` 并置 `discard = true` 重装 `arm_timer(RS485_T35_US)`，与第 180–185 行保持一致。
- **P2-2（非阻塞提示，`docs/INTERVIEW_QA.md`）**：相比脚手架初稿篇幅做了大幅精简，虽已精准对齐最终实现，答辩前建议配合 `docs/ENGINEERING_TRACE.md` 一并复盘细节推导。

## 5. 给开发者的返工提示词

无需返工（Round-1 一次通过）。

## 6. 给本人的 3 道硬核答辩追问

1. **`RXNE` 间隔与 `t1.5` 推导**：为什么 `stm32/rs485_port.c` 在判定 `t1.5` 帧内超时时，不是拿 `TIM2->CNT` 直接和 `1719 µs` 比较，而是和 `2864 µs`（`floor((16.5e6 + 11e6) / 9600)`）比较？如果直接拿 `1719 µs` 判会产生什么现场故障？
2. **起始位竞态与 `EXTI3` 无中断锁存**：在 `t3.5` 定时器刚好到期进入 `finish_frame()` 的那一刻，如果主机恰好在总线上拉低了下一帧的起始位、但 UART 还没收完 11 bit 触发 `RXNE`，你的驱动如何避免在此时拉高 `DE` 造成 RS-485 总线碰撞？
3. **半双工 `TC` 与卡死看门狗**：如果从站已经通过 `mb_rtu_handle()` 提交了寄存器写入，但发送响应时 UART 外设卡死触发了 `ABORT_GUARD` 导致主站超时没收到回包，主站能否盲目重发写指令？为什么 `rs485_port.c` 宁可丢弃本次响应也要强制复位 `USART2` 并拉低 `DE`？
