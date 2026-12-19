# P04 学术背书与架构决策映射（ADR_ACADEMIC）

> 诚实核实声明：下表学术论文均标注 `[仅摘要核实]`，官方内核指南与 MCU 参考手册标注 `[官方标准/开放全文核实]`；完整 BibTeX 见 [refs.bib](refs.bib)。

| 核心设计决策 | 权威标准条款 / 论文 DOI 背书 | 核实状态 | 对应 P04 验收红线 |
| :--- | :--- | :--- | :--- |
| **五任务 RMS 静态优先级分层** | Liu & Layland (1973, JACM, `10.1145/321738.321743`: $U(n)=n(2^{1/n}-1)$); Lin & Wang (2024, ICFEM, `10.1007/978-981-96-0617-7_12`) | `[仅摘要核实]` | `Watchdog(5)>Sample(4)>Comm(3)>Process(2)>Store(1)`；`vTaskDelayUntil` 采样抖动有界；开启栈溢出 Method 2 与 malloc 失败钩子。 |
| **Mutex 优先级继承 + 单锁非嵌套** | Sha, Rajkumar & Lehoczky (1990, IEEE TC, `10.1109/12.57058`: Basic PIP vs PCP); FreeRTOS Kernel Book v1.1.0 (`p04_barry2024freertos`) | `[仅摘要核实]` / `[官方标准/开放全文核实]` | 共享总线禁用 `xSemaphoreCreateBinary()`，强制 `xSemaphoreCreateMutex()` + 有限超时（禁 `portMAX_DELAY`）+ ISR 仅限 `FromISR`。 |
| **双队列扇出 + 非阻塞背压账本守恒** | FreeRTOS Kernel Book v1.1.0 (`p04_barry2024freertos`: Queue 单次出队、`xQueueSend(...,0)`、`uxTaskGetStackHighWaterMark` 单位 Words) | `[官方标准/开放全文核实]` | 禁止多消费者共读同队列；慢写 300 ms 触发 `dropped_full > 0` 且不拖垮串口 P95 RTT；排空后 `submitted == write_ok + write_fail + dropped_full` 误差 0。 |
| **联合心跳 EventGroup + 硬件 IWDG** | Chechisan et al. (2023, SIITME, `10.1109/SIITME59799.2023.10431084`); Hidalgo-Fort et al. (2024, Sensors, `10.3390/s24155078`); ST RM0090 §17 (`p04_st2024rm0090`) | `[仅摘要核实]` / `[官方标准/开放全文核实]` | 禁 `vApplicationIdleHook` 喂狗；4 业务任务全员置位 `EventGroup` 才喂 IWDG（预留 LSI 漂移裕量）；任一任务卡死立即拒喂并报缺失任务名。 |

## 理论边界备忘
- FreeRTOS Mutex 仅实现 Basic PIP 而非 PCP，须靠“单锁非嵌套 + 有限超时”封堵链式阻塞与循环死锁。
- 联合心跳无法捕获“逻辑腐化但仍按期置位心跳”的假活；PC 仿真无法复现 Cortex-M4 NVIC 优先级屏蔽错误与 LSI 温压漂移。
