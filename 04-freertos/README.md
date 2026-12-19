# P04 · FreeRTOS 多任务实时监测系统

STM32F407，原生 FreeRTOS API。五个任务共用一套 C17 业务代码。PC 用五个 pthread 和虚拟毫秒时钟执行相同入口。传感器为 `SIM_SOURCE`，可用 RAM 环形存储模拟慢写。

**UNVERIFIED_HW，未实测（待硬件上板验收）**。已运行 PC 实验并编译 Cortex-M4F 应用对象。尚未链接板级镜像，真板连续两小时、栈余量、UART 线路、Flash 和 IWDG 复位均待验收。独立审核由外部执行。

## 复现

在本目录运行，需 Python 3、带 pthread 的 GCC（本次为 MinGW-w64 GCC 16.2.0）。每个阶段都生成 `-g -O0`、`-O2` 及两者的 UBSan trap 版本。日志采用新文件名保留每次尝试。

```powershell
python tests/run.py 1
python tests/run.py 2
python tests/run.py 3
```

Windows 的 monitor 目标静态链接 pthread。重建 M2 和 M3 后可运行 `python tests/round1_probe.py` 检查修后边界和 PE 导入表。

M1 测纯 C 内核。M2 增加五任务与行为桩。M3 包含前两项并执行稳态、背压、P95、三把锁超时和四次独立冻结。构建使用 `-std=c17 -Wall -Wextra -Wpedantic -Werror`，检测组加 `-fsanitize=undefined -fsanitize-trap=undefined`。命令和输出在 [evidence/sim](evidence/sim/)。[压力数据](docs/STRESS_TEST_REPORT.md) 给出各次运行和失败记录。

## 板级接口

- 将 `CUBE_F4` 环境变量指向 STM32Cube_FW_F4_V1.26.2 根目录，确保 armclang 在 PATH 中，运行 `python tests/arm.py`。仅编译 `build/monitor.o`、`build/tasks.o`、`build/iwdg.o`。板级工程排除 `sim/`，加入 FreeRTOS 的 tasks、queue、list、event_groups、CM4F port 和 heap_4，按 [配置](stm32_freertos/FreeRTOSConfig.h) 绑定异常向量。避免 HAL 重复占用 SysTick。
- 在启动调度器前调用 `app_create((Board){tx_copy, store_copy}, 0)`，成功后启用 UART 接收并调用 `vTaskStartScheduler()`。创建失败不得启动，复位后重建。0 选默认 2000 ms，也可传 20 到 2000 ms。只在启动分配内核对象，40 KiB 堆，Comm 1536 Words，其余各 768 Words。核心不分配堆。
- 两个回调须短时、同步复制输入，返回布尔结果，不得保存临时指针、等待外设或再取锁。TX 需接收完整响应并自行加行尾。模拟后端使用静态 `RamStore` 和 `ram_write` 保存最近 64 条。若替换为 Flash，只有确认持久化后才能计成功，异步提交需另接完成事件。
- UART 接收中断传入 `uart_rx_isr((Rx){ms, serial, byte})`，ms 来自同一毫秒时基，serial 从 0 逐字节递增，投递失败也递增。IRQ 使用可调用内核 API 的优先级（4 位抢占优先级下数值 5 至 15）。采样由内核 tick 驱动，无额外定时器 ISR。
- ASCII 命令以 LF 或 CRLF 结束。`PING` 返回 PONG，`TELE` 读取最新滤波与报警，`STATUS` 读取账本、丢失、峰值、P95、心跳故障及栈。`SLOW_STORE 300` 对下一次出队注入延迟，范围 0 到 500 ms，`SLOW_STORE 0` 恢复。`STOP_PROD` 停产直至重启，消费者及心跳继续运行。每批首字节最多阻塞 100 ms，每批最多处理 32 字节或一条命令，积压时立即继续，超长、缺字节或非法行返回 ERR。

## 设计依据

[冻结规格](docs/SPEC_LOCK.md) · [决策表](docs/ADR_ACADEMIC.md) · [BibTeX](docs/refs.bib) · [任务图](docs/TASK_AND_DATAFLOW.md) · [推导与行号](docs/ENGINEERING_TRACE.md) · [上板清单](evidence/hw/UNVERIFIED_HW.md)

| refs.bib 引用键 | 落地条款 |
|---|---|
| p04_liu1973scheduling、p04_lin2024freertos | RMS 利用率界作为参照。冻结顺序不严格按周期排序，另作固定优先级响应时间验算。 |
| p04_sha1990priority、p04_barry2024freertos | Kernel Book v1.1.0 的 Mutex 基本优先级继承、单消费者队列、零等待发送、FromISR 和栈 Words。限制为单锁、有限等待。 |
| p04_chechisan2023scheduler、p04_hidalgo2024shm | 任务失活监测与边缘监测背景。四位联合判定是本项目的工程选择。 |
| p04_st2024rm0090 | 冻结稿记作 §17。核对 [RM0090 Rev. 21 §21.3–21.4](https://www.st.com/resource/en/reference_manual/dm00031020-stm32f405-415-stm32f407-417-stm32f427-437-and-stm32f429-439-advanced-arm-based-32-bit-mcus-stmicroelectronics.pdf#page=711)，IWDG 实为第 21 章。保留原文献与冻结文件，采用 PR=5、RL=1023。 |

论文沿用 ADR 的“仅摘要核实”级别。文献不能替代真板测量。
