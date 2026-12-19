# P04 技术面试与红队答辩题库（INTERVIEW_QA）

## Q1：为什么共享总线必须用 Mutex 而不能用二值信号量？FreeRTOS Mutex 有哪些理论防不住的场景？
- **第一性原理回答要点**：
  - 依据 **Sha, Rajkumar & Lehoczky (1990, IEEE TC, `10.1109/12.57058`)**，二值信号量（`xSemaphoreCreateBinary`）无优先级继承机制，低优先级任务持锁被高优先级任务等待时，中等优先级任务可无限抢占低优先级持有者，引发**无界优先级反转**。
  - FreeRTOS `xSemaphoreCreateMutex()`（`configUSE_MUTEXES = 1`，**FreeRTOS Kernel Book v1.1.0**）实现了**基本优先级继承（Basic PIP）**，可阻断中等优先级插队。
  - 但 Sha et al. 严格证明 Basic PIP 相比优先级天花板协议（PCP）仍无法根除**链式阻塞（Chained Blocking）**与**多锁交叉嵌套死锁**。因此 P04 强制施加“单锁非嵌套 + 有限超时禁 `portMAX_DELAY` + 短临界区 + ISR 禁用 Mutex”四条架构铁律封堵短板。
- **诚实边界提醒**：若未来迭代必须嵌套申请两把以上外设锁，仅靠 FreeRTOS Basic PIP 仍会死锁，必须在应用层强制全局递增锁序或显式提升任务优先级至天花板。

## Q2：为什么不能让 `Task_Store` 和 `Task_Comm` 共读同一个队列？慢存储背压为何选 Drop-Newest？
- **第一性原理回答要点**：
  - FreeRTOS Queue 是单次出队消费模型，两消费者共读同一队列必然互相抢走数据造成静默丢失；因此必须由 `Task_Process` 消费 `Queue_Raw` 后**扇出**到 `Queue_Store` 和 Mutex 保护的最新状态快照（或独立 `Queue_Tele`）。
  - 通道按语义差异化处理：实时遥测追求最小信息年龄（AoI），走最新状态覆盖快照；落盘通道 `Queue_Store` 采用 `xQueueSend(..., 0)` 非阻塞 **Drop-Newest**，依据 **Liu & Layland (1973, JACM, `10.1145/321738.321743`)** 固定优先级调度理论，绝不让最低优先级的慢存储反向阻塞高优先级采集与通信；且原生 $O(1)$ 原子操作配合临界区账本可在排空后严格保证 `submitted == write_ok + write_fail + dropped_full`（误差为 0）。
- **诚实边界提醒**：持续超载时 Drop-Newest 会保全故障起始沿历史但持续丢弃最新落盘样本；若业务要求落盘端保留最新窗口，需在独立封装层加锁实现原子 Drop-Oldest 并新增 `dropped_oldest` 账本项。

## Q3：为什么禁止在 `vApplicationIdleHook` 喂狗？多任务联合心跳看门狗如何防假活？
- **第一性原理回答要点**：
  - 空闲任务或单任务喂狗存在严重的**局部假活盲区**：当 `Task_Sample` 或 `Task_Store` 死锁挂起时，空闲任务仍照常调度并按时喂狗，系统业务已停摆却永不复位。
  - 参照 **Chechisan et al. (IEEE SIITME 2023, `10.1109/SIITME59799.2023.10431084`)** 的任务级活性监管理念、**Hidalgo-Fort et al. (Sensors 2024, `10.3390/s24155078`)** 的边缘 WDT 实证及 **ST RM0090 Rev. 21 §17**（IWDG 由独立 32 kHz LSI 驱动），P04 设立最高优先级 `Task_Watchdog(5)`，通过 `EventGroup` 等待全部 4 个业务任务心跳位（`xWaitForAllBits = pdTRUE`），少任何一个即刻拒喂并打印缺失任务名。
- **诚实边界提醒**：联合心跳仅能捕获“任务停摆/饿死”，无法捕获“数据逻辑已腐化但循环仍按期置位心跳”的软故障；更高安全等级需叠加窗口看门狗（WWDG）与状态机令牌校验。

## Q4：如何从数学和实测两方面证明 `Task_Store` 注入 300 ms 慢写不会拖垮采样与串口响应？
- **第一性原理回答要点**：
  - 数学上依据扩展响应时间分析（WCRT：$R_i = C_i + B_i + \sum_{j \in hp(i)} \lceil R_i / T_j \rceil C_j \le D_i$），即便压力态将 `Task_Sample` 提速至 100 ms，前 4 个高优先级任务总 CPU 利用率 $U_{5..2} \approx 12.3\% \ll U(4)=75.7\%$，且 `Task_Store(1)` 优先级最低、慢写期间处于阻塞态不占 CPU、`Queue_Store` 非阻塞隔离不反压，故高优先级任务响应时间仍锚定在数毫秒内。
  - 实测上通过串口命令 `SLOW_STORE 300` 注入背压，直接对比 `comm_rtt_normal_p95_ms` 与 `comm_rtt_backpressure_p95_ms` 及 `sample_interval_min/max_ms`，用实测分位数证明无显著劣化。
- **诚实边界提醒**：PC 并发压测仅能验证调度拓扑与账本守恒，无法反映 STM32F407 真实 `PendSV` 切换耗时与硬件 SPI/UART 中断负载，真板 2 小时实测数据在采集前必须标为 `UNVERIFIED_HW`。

## Q5：FreeRTOS 在 ARM Cortex-M4（STM32F407）上最隐蔽的三个配置/API 雷区是什么？
- **第一性原理回答要点**：
  - **Lin & Wang (ICFEM 2024, `10.1007/978-981-96-0617-7_12`)** 对 Cortex-M4 FreeRTOS 调度器的 SPIN 形式化验证与 STM32F4 实板复现表明，底层配置失当极易导致断言失效或任务饿死。
  - 三个高频雷区：(1) ISR 中误用非 `FromISR` API 或忘记 `portYIELD_FROM_ISR()`，以及 NVIC 中断优先级数值高于 `configMAX_SYSCALL_INTERRUPT_PRIORITY` 导致 HardFault；(2) `uxTaskGetStackHighWaterMark()` 返回单位是 **Stack Words**（Cortex-M4 需 `×4` 换算 Bytes），误作 Bytes 会导致 4 倍栈余量误判；(3) 未开启 `configCHECK_FOR_STACK_OVERFLOW = 2` 与 `configUSE_MALLOC_FAILED_HOOK = 1` 导致静默内存踩踏。
- **诚实边界提醒**：栈溢出 Method 2 虽比 Method 1 更严密，但仍无法捕获“跨过末尾 16 字节哨兵直接写坏相邻内存”的大局部数组越界，关键任务仍需预留 $>25\%$ 栈余量。
