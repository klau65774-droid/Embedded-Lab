# P06 · RS-485 与 Modbus RTU 从站

站号 **1**，串口 **9600 bit/s · 8E1**，支持 `0x03` 读保持寄存器、`0x06` 单写和 `0x10` 批量写。PC 从站与 STM32F407 共用同一份 C17 核心。默认测量值为固定样本，报警阈值和 LED 状态保存在 RAM。

**UNVERIFIED_HW** · 已在 PC 运行二进制管道和外设寄存器桩，已交叉编译并链接 F407 镜像。尚无烧录、物理轮询、传感器采样、差分信号或方向时序实测。

## 复现 PC 数据

从本目录运行，需要 GCC 和 Python 3.10+，只依赖标准库。GCC 不在搜索路径时，将环境变量 `CC` 指向编译器。首次命令会生成 `build/`，更新当前各配置的同名仿真日志。第二条命令用于单独查看主站逐帧输出。

```powershell
python -B tools/run_sim.py
python -B tools/modbus_master_verify.py --mode sim --slave build/slave_sim.exe
```

| 构建与原始记录 | 请求 / 有响应 / 零字节 | 连续读四寄存器 | 100 次耗时 | 主站退出码 |
|---|---:|---:|---:|---:|
| [调试 -g -O0](evidence/sim/O0.log) | 182 / 172 / 10 | 100/100 | 10.485 ms | 0 |
| [优化 -O2](evidence/sim/O2.log) | 182 / 172 / 10 | 100/100 | 8.750 ms | 0 |
| [UBSan -g -O1 陷阱模式](evidence/sim/ubsan.log) | 182 / 172 / 10 | 100/100 | 4.695 ms | 0 |

计时使用 `time.perf_counter()`，覆盖管道与日志输出，未添加物理线速等待。普通 UBSan 链接缺少 `libubsan`，[探针](evidence/sim/ubsan_probe.log) 记录退出码 1 和陷阱模式链接退出码 0。每个配置还运行 C 单测及 9600/4500 µs、9600/5000 µs、38400/1750 µs 三组 IRQ 桩。

## 板端入口

设置 `STM32CUBE_F4` 指向 CubeF4 固件包根目录，将 Arm Compiler 6 工具目录加入搜索路径或设置 `ARM_BIN`。本次使用 CubeF4 1.26.2 的 Discovery 模板和 Arm Compiler 6.19。执行下列命令只构建镜像，不操作开发板。

```powershell
python -B tools/build_arm.py
```

[交叉构建记录](evidence/sim/arm.log) 含工具选项、启动汇编器弃用警告和向量表摘录。产物为 `build/arm/p06.axf`、`p06.map` 和 `p06.bin`。示例使用复位 HSI、USART2、TIM2、EXTI3、PA1 方向控制和 PD12 LED，替换板型前先核对[引脚与波形步骤](docs/TROUBLESHOOTING_RS485.md)。

## 标准与研究依据

[书目](docs/refs.bib) 以文献键和 DOI 标识研究，保留原始核实级别。下表区分标准、实现选择与测试参考。

| 依据 | 对实现的约束或启发 |
|---|---|
| [串行链路 V1.02](https://www.modbus.org/modbus-specifications) §2.5.1、§2.5.1.1 · `p06_modbus_serial_v102` | 11 bit/字符，ADU 最多 256 B。9600 时理论 t1.5 为 1.71875 ms，t3.5 为 4.01042 ms。项目默认 4.5 ms，超过 19200 时采用建议的 750/1750 µs。 |
| 同规范 §2.4.2、[TI SLLA272D §3](https://www.ti.com/lit/an/slla272d/slla272d.pdf) · `p06_ti_slla272d` | 单播先验帧，短帧、异站和坏 CRC 静默。半双工只允许一个驱动器占线。等待 USART TC 再保护 1 bit 是本板实现选择。 |
| 串行链路 §2.5.1.2、§6.2.2 · `p06_crc2004` | 0xFFFF、反射 0xA001、低字节先发。`01 03 00 00 00 04 → 44 09`。研究用于解释码距与消息长度的关系，CRC 无法检出所有多位损坏。 |
| [应用协议 V1.1b3](https://www.modbus.org/modbus-specifications) §6.3、§6.6、§6.12、§7 · `p06_modbus_app_v11b3` | 功能、数量、字节数和异常响应。P06 额外要求先验证整个范围及每个值，再一次性发布新状态。 |
| `p06_etfa2015`、`p06_simpat2020` | 两篇 Modbus TCP 研究仅为字段矛盾和错误路径测试提供思路。RTU 线上要求取自串行规范。 |
| `p06_buildings2024`、`p06_sensors2025`、`p06_supercomput2026` | 用作 STM32、网关时序和连续地址轮询背景。这里只统计本地实验。 |

## 源码和证据

- `core/modbus_crc.*`、`reg_map.*`、`modbus_rtu_slave.*` 分别实现 CRC、读写权限与值域、整帧处理。无动态分配。参见[寄存器和报文](docs/REGISTER_MAP.md)。
- `stm32/rs485_port.*` 处理硬件定时与 USART 中断，`main.c` 和 `f407.sct` 提供独立入口及链接布局。
- `sim/slave_sim_main.c` 仅在请求前使用两字节管道长度。应答是裸 ADU，静默时没有任何占位字节。`tools/modbus_master_verify.py` 只操作子进程管道。
- `tests/test_core.c` 与 `tests/port/` 检查协议和外设事件。[工程记录](docs/ENGINEERING_TRACE.md) 列出源码行号、命令和原始日志索引。
- [冻结规格](docs/SPEC_LOCK.md) · [设计依据](docs/ADR_ACADEMIC.md) · [答辩问答](docs/INTERVIEW_QA.md) · [实物待测项](evidence/hw/UNVERIFIED_HW.md)
