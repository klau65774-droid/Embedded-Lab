# P04（04-freertos）第一轮独立红队审核报告

- **审核对象**：`04-freertos`（STM32F407 + FreeRTOS 五任务实时监测系统、PC 并发行为桩与压力实验）
- **审核轮次**：Round 1（独立红队初审）
- **审核结论**：**`APPROVED_WITH_FIXES`（84 / 100）**
- **隐私与合规核查（Rule #7）**：全仓正则扫描个人姓名、真实邮箱、本机绝对路径均为 **0 命中**；`arm.py` 与 `ARM_2.log` 正确将 SDK 路径脱敏为 `$CUBE_F4`。
- **禁用函数排查**：`core/` 与 `stm32_freertos/` 零动态堆分配（`malloc`/`free`）、零 `portMAX_DELAY`、零 `xSemaphoreCreateBinary`；但 `tests/system_test.c:13` 存在 `strcpy`，`core/monitor.c:116-117` 存在无界 `strcat`。

---

## 一、五维量化评分（总分 84 / 100）

| 评估维度 | 得分 | 扣分项与核查依据 |
| :--- | :---: | :--- |
| 需求与协议一致性 | 22 / 25 | `-2`：`Task_Comm`/`Task_Process`/`Task_Store` 全用 `xQueueReceive(..., 0)` 轮询导致 `portYIELD_FROM_ISR(pdTRUE)` 路径未打通；`-1`：`TELE` 取快照锁超时未计 `snapshot_miss` |
| 边界与异常安全 | 20 / 25 | `-2`：`xSemaphoreTake` 超时分支（`snapshot_lock`/`tx_lock`/`spi_lock`）0% 覆盖；`-2`：`tasks.c:177-181` `snprintf` 负值/截断累加隐患及 `strcat`/`strcpy`；`-1`：硬件边界待实测 |
| 架构与可移植性 | 18 / 20 | `-1`：轮询式接收违背事件驱动 RTOS 范式，人为垫高 E3 RTT 至 10 ms；`-1`：`monitor_*.exe` 动态依赖 `libwinpthread-1.dll`，独立运行报 `0xC0000135` |
| 测试证据真实与完备度 | 15 / 20 | `-3`：缺 `portYIELD_FROM_ISR(pdTRUE)`、锁超时（`snapshot_miss`/`tx_lost`/`spi_lock`）用例；`-2`：`monitor_*.exe` 无法在标准 PowerShell 独立复跑验证，且缺先红后绿修前复现日志 |
| 工程可维护与答辩就绪度 | 9 / 10 | `-1`：文档未剖析轮询接收导致 `*wake = pdFALSE` 与事件驱动 RTOS 的差距 |
| **总分** | **84 / 100** | **核心并发账本、扇出隔离、Basic PIP、IWDG 与 armclang 编译优秀；需修复 3 项 P1 缺陷后二审放行** |

---

## 二、已通过的核心亮点

1. **严格单消费者扇出隔离**：`Task_Process` 对 `Queue_Store` 采用 `xQueueSend(Queue_Store, &rec, 0)` 非阻塞提交，同时通过独立 `snapshot_lock` Mutex 更新快照供 `Task_Comm` 消费，彻底规避双消费者争抢同一队列。
2. **账本守恒与 ARM 交叉编译实证**：`E2` 排空后精确满足 `403 = 175 + 1 + 227`（误差 0）；`tests/arm.py` 使用 Arm Compiler 6.19 针对 Cortex-M4F + CubeF4 FreeRTOS V10.3.1 零警告编译通过 `monitor.o`、`tasks.o`、`iwdg.o`。
3. **Mutex、栈换算与 RM0090 纠偏**：开启 `configUSE_MUTEXES = 1`、`configCHECK_FOR_STACK_OVERFLOW = 2`、`configUSE_MALLOC_FAILED_HOOK = 1`；无 `portMAX_DELAY` 且遵循单锁非嵌套；`uxTaskGetStackHighWaterMark()` 显式换算 `Words × 4 = Bytes`；主动纠正 RM0090 IWDG 章节号（§21.4）并验算 LSI 47 kHz 下界 `2788 ms >= 2500 ms`。
4. **联合看门狗与诚实边界**：4 个业务任务独立冻结均精准锁存缺失位与任务名并拒喂；所有硬件项严格标注 `UNVERIFIED_HW，未实测（待硬件上板验收）`。

---

## 三、缺陷清单（按严重程度排序）

### 1. [P1-1 重要] 轮询 `xQueueReceive(..., 0)` 导致 `portYIELD_FROM_ISR(pdTRUE)` 0% 覆盖且人为垫高通信延迟
- **位置**：`stm32_freertos/tasks.c:44-50, 108-126, 134-150, 223-240`、`sim/kernel.c:178-197`
- **缺陷根因**：`Task_Comm`（`:225`）、`Task_Process`（`:108`）、`Task_Store`（`:134`）全部使用 `wait = 0` 配合 `vTaskDelayUntil`/`vTaskDelay` 周期轮询。导致 `uart_rx_isr` 中 `xQueueSendFromISR` 在 `sim/kernel.c:193` 硬编码 `*wake = pdFALSE` 且 `:197` 写死 `assert(!wake)`，**ISR 唤醒高优先级任务并触发 `portYIELD_FROM_ISR(pdTRUE)` 抢占的真实路径覆盖率为 0%**；同时 E3 的 10 ms P95 RTT 纯粹来自 10 ms 轮询相位等待，且单轮 `:236 break` 会使突发双命令白等下一周期。
- **可复现反例输入**：在 `t = 11 ms` 注入 `"PING\n"`，空闲的高优先级 `Task_Comm` 需白等 9 ms 至 `t = 20 ms` 才响应；若 `xQueueSendFromISR` 置 `*wake = pdTRUE`，`sim/kernel.c:197` 直接断言崩溃。
- **修复要求**：将 `Task_Comm`（以及 `Task_Process`、`Task_Store`）改为**有限超时阻塞接收**（如 `xQueueReceive(Queue_RX, &e, 100)`，超时 $\le 100\text{ ms}$ 以保证 1000 ms 看门狗窗口内稳定上报心跳）；在 `sim/kernel.c` 实现队列阻塞等待与 `xQueueSendFromISR` 真实唤醒（置 `*wake = pdTRUE` 并触发 `portYIELD_FROM_ISR(wake)` 抢占），新增断言验证 `wake_yields > 0` 并重新跑出 E3 事件驱动 RTT 对比。

### 2. [P1-2 重要] `xSemaphoreTake` 超时路径全线 0% 覆盖，且 `TELE` 锁超时漏计 `snapshot_miss`
- **位置**：`stm32_freertos/tasks.c:115-122, 140-143, 190-203`、`sim/kernel.c:207-233`、`tests/system_test.c`
- **缺陷根因**：`tasks.c:190-198` 处理 `TELE` 命令时，若 `xSemaphoreTake(snapshot_lock, LOCK_MS)` 超时返回 `pdFALSE`，落入 `else` 分支回 `"ERR"` 却未递增 `stats.snapshot_miss`；且全部测试用例中 `snapshot_miss`、`tx_lost` 均为 0，`xSemaphoreTake` 超时分支（`sim/kernel.c:219-222`）与 `tx_copy` 失败、`spi_lock` 超时分支均 0% 覆盖。
- **可复现反例输入**：`Task_Process` 持 `snapshot_lock` 超过 `LOCK_MS`（2 ms）期间 `Task_Comm` 收到 `TELE\n`，回复 `"ERR"` 但 `STATUS` 中 `snapshot_miss` 仍为 0。
- **修复要求**：拆分 `cmd == TELE` 分支，取锁超时时递增 `stats.snapshot_miss++` 并回复 `"ERR"`；在 `tests/system_test.c` 新增受控锁超时用例，覆盖 `snapshot_miss > 0`、`tx_lost > 0` 与 `spi_lock` 超时计入 `write_fail`（同时校验账本仍精确守恒）。

### 3. [P1-3 重要] `format_status` 的 `snprintf` 负值/截断累加隐患、`strcpy`/`strcat` 卫生问题及 `monitor_*.exe` 动态 DLL 依赖
- **位置**：`stm32_freertos/tasks.c:177-181`、`core/monitor.c:116-117`、`tests/system_test.c:13`、`tests/run.py:13,40`
- **缺陷根因**：
  1. `tasks.c:179` 直接 `n += snprintf(...)` 未校验单次返回值 `r < 0` 或截断边界；
  2. `tests/system_test.c:13` 使用 `strcpy`，`core/monitor.c:116-117` 使用 `strcat`；
  3. `tests/run.py:13` 动态链接 `libwinpthread-1.dll`，在未配置 MinGW `bin` PATH 的标准 PowerShell 中独立执行 `build/monitor_M3_O2.exe` 报错 `EXIT_CODE=-1073741515`（`STATUS_DLL_NOT_FOUND`）。
- **修复要求**：修复 `format_status` 的 `snprintf` 长度累加判断；替换 `strcpy` 与 `strcat` 为有界格式化/拷贝；在 `tests/run.py` 的 Windows 编译参数中加入 `-Wl,-Bstatic -lpthread -Wl,-Bdynamic`（或 `-static`），确保 `build/monitor_*.exe` 可零外部 DLL 独立运行并通过本地实测复核。
