# P04（04-freertos）第二轮终审独立红队审核报告

- **审核对象**：`04-freertos`（STM32F407 + FreeRTOS 五任务实时监测系统、PC 事件驱动并发行为桩、Arm Compiler 6.19 目标编译与压力实验）
- **审核轮次**：Round 2（定向返工终审）
- **审核结论**：**`APPROVED`（98 / 100）**
- **隐私与禁用函数核查（Rule #7）**：全仓正则扫描（含 `audit/` 与 `evidence/sim/*.log`）个人姓名、真实邮箱、本机绝对路径均为 **0 命中**；源码与测试中 `malloc`/`free`/`portMAX_DELAY`/`xSemaphoreCreateBinary`/`strcpy`/`strcat`/`sprintf`/`gets`/`atoi`/`sscanf` 全部 **0 命中**。

---

## 一、五维量化评分（总分 98 / 100）

| 评估维度 | Round 1 | Round 2 | 变化 | 终审核查依据 |
| :--- | :---: | :---: | :---: | :--- |
| 需求与协议一致性 | 22 / 25 | **25 / 25** | `+3` | `Task_Comm`/`Task_Process`/`Task_Store` 全部升级为有限超时阻塞接收（`RX_WAIT_MS = 100`）；`xQueueSendFromISR` + `portYIELD_FROM_ISR(pdTRUE)` 真实抢占路径打通；`TELE` 锁超时正确计入 `snapshot_miss` |
| 边界与异常安全 | 20 / 25 | **24 / 25** | `+4` | 3 把 Mutex 超时（`snapshot_lock`/`tx_lock`/`spi_lock`）与 `tx_copy` 失败全线覆盖且账本误差 0；`format_status` 修复 `snprintf` 负值/截断早停；全仓零 `strcpy`/`strcat`（`-1` 保留为硬件实测诚实边界） |
| 架构与可移植性 | 18 / 20 | **20 / 20** | `+2` | 纯事件驱动阻塞接收 + Arm Compiler 6.19（Cortex-M4F + CubeF4 FreeRTOS V10.3.1）零警告二次编译通过；Windows `monitor_*.exe` 静态链接 `winpthread`，在无 MinGW PATH 环境下零 DLL 依赖独立运行 |
| 测试证据真实与完备度 | 15 / 20 | **19 / 20** | `+4` | 完整先红后绿证据链（`p04_fail_repro.log` `exit=1` → `p04_fixed_repro.log` `exit=0`）；本地独立复跑 `M3_O2` / `M3_O2_ubsan` 全部 8 场景及 `round1_probe.exe` 全绿（`-1` 保留为硬件板级波形待采集） |
| 工程可维护与答辩就绪度 | 9 / 10 | **10 / 10** | `+1` | `STRESS_TEST_REPORT.md`、`ENGINEERING_TRACE.md`、`TASK_AND_DATAFLOW.md` 同步更新行号、事件驱动唤醒链路、锁超时表与 `UNVERIFIED_HW` 边界 |
| **总分** | **84 / 100** | **98 / 100** | **`+14`** | **达到放行标准，准予合并入主干** |

---

## 二、Round 1 全部缺陷闭环核验

| 缺陷编号 | 严重程度 | 修前复现证据（`p04_fail_repro.log`） | 修后代码与本地独立实测验证 | 闭环状态 |
| :--- | :---: | :--- | :--- | :---: |
| **P1-1** | 重要 | `PING arrival=11 reply=20 RTT=9 wake_yields=0` | `tasks.c:107,132,236` 改有限超时阻塞接收；`kernel.c:184-243` 实现真实阻塞与 ISR 唤醒；实测 `E5 wake_yields=52`、`E3 wake_yields=640` 且 128 个探测包全部落入 `0 ms` 桶 | **CLOSED** |
| **P1-2** | 重要 | `TELE held_snapshot reply=ERR snapshot_miss=0` | `tasks.c:189-201` 拆分 `TELE` 超时分支递增 `stats.snapshot_miss++`；`system_test.c:225-269` 新增 `locks` 场景实测 `snapshot_miss=2 tx_lost=2 submitted=3 write_ok=2 write_fail=1 dropped_full=0 in_queue_now=0 error=0` | **CLOSED** |
| **P1-3** | 重要 | `negative second snprintf: calls=6 expected=2`；8 个 `monitor` 导入 `libwinpthread-1.dll` | `tasks.c:176-179` 修复 `snprintf` 负值/截断早停；`monitor.c:114-124` 与 `system_test.c:15` 清除 `strcat`/`strcpy`；`run.py:16-17` 静态链接后本地标准 PowerShell 直接运行全部 `monitor_M3_*.exe` 退出码 `0` | **CLOSED** |

---

## 三、本地独立实测运行与交叉编译复核

- `.\build\monitor_M3_O2.exe`（默认 / `steady` / `load` / `locks` / `0` / `1` / `2` / `3`）：全部 `EXIT=0`
- `.\build\monitor_M3_O2_ubsan.exe`（默认 / `steady` / `load` / `locks` / `0` / `1` / `2` / `3`）：全部 `EXIT=0`，零 UBSan 陷阱
- `.\build\round1_probe.exe`：全部修后判据通过，`EXIT=0`
- `evidence/sim/ARM_3.log`：Arm Compiler 6.19（`--target=arm-arm-none-eabi -mcpu=cortex-m4 -mfpu=fpv4-sp-d16 -mfloat-abi=hard -std=c17 -Wall -Wextra -Wpedantic -Werror -O2`）对返工后的 `core/monitor.c`、`stm32_freertos/tasks.c`、`stm32_freertos/iwdg.c` 编译全部 `exit=0`。

---

## 四、模拟 vs 实物诚实边界确认

- **已验证（PC 并发行为桩 + UBSan + Cortex-M4F 目标对象编译）**：五任务事件驱动调度与 `portYIELD_FROM_ISR(pdTRUE)` 抢占、单消费者扇出与零等待丢弃、背压账本精确守恒（`403 = 175 + 1 + 227`）、3 把 Mutex 超时容错、4 任务独立冻结看门狗拒喂、Cortex-M4F 严格 C17 编译。
- **`UNVERIFIED_HW，未实测（待硬件上板验收）`**：STM32F407 真板链接烧录、2 小时连续实测、真实硬件栈高水位、UART 物理线速延迟与硬件 IWDG 复位实拍。
