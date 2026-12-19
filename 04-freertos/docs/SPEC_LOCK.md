# P04 规格冻结文档（SPEC_LOCK）— `04-freertos-monitor`

> 本文件冻结 `04-freertos-monitor`（STM32F407 + FreeRTOS 五任务实时监测系统）的硬性并发架构与验证规格。后续实现与审核严禁擅自更改任务优先级序、队列扇出拓扑、Mutex 同步规则、账本守恒方程或看门狗联合心跳机制。

## 1. 目标平台与验证边界
- **目标平台**：STM32F407 + FreeRTOS（原生 FreeRTOS API 或 CMSIS-RTOS）。
- **PC 并发验证器**：提供基于 FreeRTOS Windows/POSIX 仿真端口或等价严格映射的多线程/队列确定性压测模型，并在文档与日志中显式标注 `[SIM]` 仿真边界（不得冒充 STM32F407 真板 2 小时实测）。

## 2. 五任务优先级与内核配置冻结（数值越大优先级越高）
| 任务名称 | 优先级 | 周期 / 触发方式 | 核心职责 |
| :--- | :--- | :--- | :--- |
| `Task_Watchdog` | **Prio 5（最高）** | 周期监督窗口（如 1000 ms） | 通过 `EventGroup` 聚合 4 业务任务心跳 bitmask，仅全员置位才喂硬件 IWDG；缺失即拒喂并记录缺失任务名 |
| `Task_Sample` | **Prio 4（高）** | `vTaskDelayUntil`（默认 2000 ms，压力态 50–100 ms） | 周期采集（无硬件时用带单调序号的 `SIM_SOURCE`），原始样本发往 `Queue_Raw` |
| `Task_Comm` | **Prio 3（中高）** | 串口事件/周期触发 | 响应串口命令（含 `SLOW_STORE 300`、`STOP_PROD`）、输出遥测与统计报表、统计命令 RTT（正常态 vs 背压态 P95） |
| `Task_Process` | **Prio 2（中）** | 消费 `Queue_Raw` | 滤波、报警判定、打包，并**扇出（Fan-out）**至 `Queue_Store`（非阻塞 `timeout=0`）与最新状态快照/独立 `Queue_Tele` |
| `Task_Store` | **Prio 1（中低）** | 消费 `Queue_Store` | 写入 Flash 或模拟慢存储；支持运行时动态注入写耗时（0 ms → 300 ms → 0 ms） |

- **`FreeRTOSConfig.h` 强制配置**：
  - `configUSE_MUTEXES = 1`
  - `configCHECK_FOR_STACK_OVERFLOW = 2`
  - `configUSE_MALLOC_FAILED_HOOK = 1`
  - 全部任务须采集并上报 `uxTaskGetStackHighWaterMark()`（注意 FreeRTOS 返回单位为 **Words**，STM32F4 32 位架构需 `×4` 换算为 Bytes）。

## 3. 同步、ISR 与多消费者禁令
- **禁止多消费者共读同队列**：严禁 `Task_Store` 与 `Task_Comm` 共读同一个 Queue，必须由 `Task_Process` 扇出至 `Queue_Store` + Mutex 保护的最新状态快照（或独立 `Queue_Tele`）。
- **共享总线同步（Basic PIP）**：I²C/SPI/UART TX 及状态快照强制使用 `xSemaphoreCreateMutex()`（严禁 `xSemaphoreCreateBinary()`）；强制**单锁非嵌套**、**有限超时**（严禁 `portMAX_DELAY`）、持有者成对释放。
- **ISR 铁律**：UART/定时器 ISR 仅允许调用 `xQueueSendFromISR` / `vTaskNotifyGiveFromISR` + `portYIELD_FROM_ISR(pxHigherPriorityTaskWoken)`；严禁在 ISR 中使用 Mutex、`printf`、阻塞等待或复杂解析。

## 4. 背压策略与账本守恒方程
- **非阻塞背压丢弃**：`Task_Process` 向 `Queue_Store` 发送时强制使用 `xQueueSend(Queue_Store, &rec, 0)`；队列满立即丢弃新记录（Drop-Newest）并原子递增 `dropped_full`，绝不反向阻塞采集链。
- **全局原子/临界区统计表**：`submitted`、`write_ok`、`write_fail`、`dropped_full`、`in_queue_now`、`queue_raw_peak`、`queue_store_peak`、`sample_interval_min/max_ms`、`comm_rtt_normal_p95_ms`、`comm_rtt_backpressure_p95_ms`、各任务栈高水位。
- **强不变量（零误差闭合）**：
  $$\text{submitted} == \text{write\_ok} + \text{write\_fail} + \text{dropped\_full} + \text{in\_queue\_now}$$
  执行 `STOP_PROD` 并排空 `Queue_Raw` 与 `Queue_Store`（`in_queue_now == 0`）后，必须严格满足 `submitted == write_ok + write_fail + dropped_full`（误差为 0）。

## 5. 多任务联合心跳看门狗规格
- 4 个业务任务每有效工作周期置位 `EventGroup` 专属心跳位；`Task_Watchdog` 调用 `xEventGroupWaitBits(..., xClearOnExit=pdTRUE, xWaitForAllBits=pdTRUE, timeout)`，仅全员报到才喂 STM32F407 硬件 IWDG（32 kHz LSI 独立时钟，超时预留 LSI 漂移裕量）。
- 严禁在 `vApplicationIdleHook()` 或单个低优先级任务中无条件喂狗。
