# Embedded Lab · 嵌入式与工业控制 10 项工程实战

**当前进度**：P01（`01-c-cli`）已完成 PC A 版 12/12（23 个独立进程）原始字节验收、M6 SPSC 无锁队列单测、M7 HAL 替身红队闭环复测与独立审计终审（`APPROVED`）；B 版 STM32F407 实板验收项诚实标注为 `UNVERIFIED_HW`。

本仓库收录 10 个循序渐进的嵌入式与工业控制工程项目，严格坚持「实测与模拟/桩测边界分离」原则：所有未在真实硬件上实测的项目均显式标注 `UNVERIFIED_HW`，绝不以仿真或 Mock 冒充实板验收。

| 项目 | 目录与文档 | 核心工程目标 | 当前状态 |
| :--- | :--- | :--- | :--- |
| P01 | [01-c-cli](01-c-cli/README.md) | 可移植 C17 命令行状态机、SPSC 原子环形队列与 STM32F407 UART 串口控制终端 | **PC A版 + M6/M7 桩测 PASS**（B版待实板） |
| P02 | [02-stm32](02-stm32/README.md) | STM32 非阻塞环境采集与报警终端（定时器调度、2℃ 回差、断线保护） | 未开始 |
| P03 | [03-drivers](03-drivers/README.md) | I²C 传感器驱动与 SPI Flash 数据记录仪（波形与断电读回） | 未开始 |
| P04 | [04-freertos](04-freertos/README.md) | FreeRTOS 多任务系统（队列背压、栈水位监控与优先级反转防护） | 未开始 |
| P05 | [05-python-test](05-python-test/README.md) | Python 自动化测试台（串口回归、失败复现与报告归档） | 未开始 |
| P06 | [06-modbus](06-modbus/README.md) | RS-485 与 Modbus RTU 协议栈（寄存器映射、CRC16 与超时恢复） | 未开始 |
| P07 | [07-pcb](07-pcb/README.md) | 低压扩展板 PCB 设计与硬件调试（原理图、布局、Bring-up） | 未开始 |
| P08 | [08-bootloader](08-bootloader/README.md) | 可恢复串口 Bootloader（校验、坏包拦截与断电保护） | 未开始 |
| P09 | [09-linux-gateway](09-linux-gateway/README.md) | Linux 边缘采集网关（SQLite WAL 断网续传、MQTT QoS 1 幂等上报） | 未开始 |
| P10 | [10-delivery](10-delivery/README.md) | 端到端系统交付与分层故障排查演练 | 未开始 |

## 仓库约定

- 源码、测试与验收证据分别归档于各项目子目录的 `core/`、`stm32/`、`tests/`、`docs/`、`evidence/` 与 `audit/`。
- 编译产物（`*.exe`、`*.elf`、`*.o` 等）及本地编辑器配置（`.vscode/`）通过根目录 `.gitignore` 排除，不纳入版本控制。
