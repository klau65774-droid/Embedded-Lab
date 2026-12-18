# P02 独立红队审计报告（Round 1）

- **审计对象**：`02-stm32`（P02｜STM32 非阻塞环境采集与报警终端）
- **审计基准**：`03_gemini_p01_p10_v2.md`（通用独立审核宪章 + P02 专项 7 大关键点与 v2 学术边界陷阱）
- **隐私与公开仓检查**：全文检索本机绝对路径、姓名、邮箱等敏感信息 **0 命中**（符合 Rule #7）。

---

## 一、审核结论

**`APPROVED_WITH_FIXES`**

核心调度器（32 位无符号回绕、19-tick 非阻塞启动）、DHT11 83 截断点 150 µs 防死等超时、2.0 ℃ 定点回差、连续 3 次故障三端旧值屏蔽及虚实诚实边界均实现扎实；但 `stm32/board.c` 存在 **P0 阻塞级 UART `HAL_BUSY` 接收永久死锁与 `HAL_UART_ErrorCallback` 缺失硬件 ORE 清错**，同时存在 SPSC 裸 `volatile` 并发、空队列 `overrun` 错杀新命令与 `SET INTERVAL` 复合畸形参数错误码错判等 P1 缺陷，需定向返工并补齐先红后绿复测证据后进入 Round 2 终审。

---

## 二、五维量化评分（总分 80 / 100）

| 维度 | 满分 | 得分 | 扣分项与精确依据 |
|---|---:|---:|---|
| **1. 需求与协议一致性** | 25 | **22** | **-2**：`core/telemetry.c:12–19`（`command()`）单遍循环先判 `UINT32_MAX` 溢出后扫尾字符，对 `SET INTERVAL 9999999999999abc` 误报 `ERR RANGE` 而非 `ERR FORMAT`。<br>**-1**：`stm32/board.c:131`（`uart_step()`）丢弃命令回复的 `send_frame()` 返回值，UART TX 忙时静默丢包，破坏「有问必答」协议契约。 |
| **2. 边界与异常安全** | 25 | **15** | **-5（P0）**：`stm32/board.c:101–104` 仅在 `HAL_UART_Receive_IT() == HAL_ERROR` 时重试，遇到 `HAL_BUSY` 清除 `rx_restart` 导致接收永久死锁；`stm32/board.c:77–83`（`HAL_UART_ErrorCallback()`）未清除硬件 `ORE/FE/NE/PE` 标志。<br>**-3（P1）**：`stm32/board.c:10–18, 35–44, 65–75, 101–123` 全部 ISR-主循环共享索引与标志仅用裸 `volatile` 无 C11 `<stdatomic.h>` release/acquire 或 `__DMB()`；`rx_restart`/`overrun` 存在非原子先读后清竞态；`if (overrun)` 误嵌套在 `else if (tail != head)` 内，导致空队列报错后错杀下一条合法命令。<br>**-1（P1）**：`core/telemetry.c:31–40`、`core/oled_view.c:11–34`、`stm32/board.c:110, 128` 均未检查 `snprintf` 返回值（MISRA Rule 17.7）。<br>**-1（P2）**：`stm32/display.c:48–64` 缺失 `HAL_SPI_ErrorCallback`，SPI DMA 出错将导致 `busy` 永久锁死 OLED；`stm32/board.c:53–58` `BASEPRI` 快照未覆盖 `RESPONSE`/`ACK` 阶段。 |
| **3. 架构与可移植性** | 20 | **18** | **-1**：`tests/hal_stub/stm32f4xx_hal.h:11, 39–40` 将 `GPIOB`/`GPIOC` 定义为无符号整数而非 `GPIO_TypeDef *`，掩盖与真实 STM32F4 HAL 指针签名不匹配的编译期检查。<br>**-1**：`core/scheduler.c:25`（`start_sample()`）`max_error_ms` 仅追踪正偏差，未取绝对值覆盖负偏差场景。 |
| **4. 测试证据真实与完备度** | 20 | **16** | **-3**：`tests/hal_stub/stm32f4xx_hal.h` 未声明 `HAL_UART_ErrorCallback` / `HAL_SPI_ErrorCallback`，`tests/hal_stub/test_board.c` 对 UART `HAL_BUSY`、`ORE`、TX 忙丢回包与 SPI DMA 错误的路径覆盖率为 0%。<br>**-1**：`tests/unit.c` 缺少 `SET INTERVAL` 复合畸形超长参数（`9999999999999abc`、`4294967295`、`4294967296`、超长前导零）回归断言。 |
| **5. 工程可维护与答辩就绪度** | 10 | **9** | **-1**：`tests/run_acceptance_sim.py` 与 `evidence/sim/M1–M3.log` 仅在 `-O0` 下编译测试，未对 `-O2` 优化级别进行回归验证（并发内存序与未定义行为通常在 `-O2` 暴露）。 |
| **合计** | **100** | **80** | 核心逻辑与诚实度达标，但 STM32 适配层存在 1 个 P0 级硬件断流缺陷与 2 类 P1 并发/协议缺陷。 |

---

## 三、缺陷清单（P0 / P1 / P2）

### [P0-1 阻塞] `HAL_BUSY` 导致 UART 接收永久死锁 + `HAL_UART_ErrorCallback` 缺失硬件 ORE 清错

- **位置**：`stm32/board.c:77–83`（`HAL_UART_ErrorCallback`）、`stm32/board.c:101–104`（`uart_step`）、`tests/hal_stub/stm32f4xx_hal.h:36–45`、`tests/hal_stub/test_board.c`
- **缺陷根因**：
  1. `uart_step()` 第 101–104 行写作：
     ```c
     if (rx_restart) {
         rx_restart = false;
         if (HAL_UART_Receive_IT(&huart2,&rx_byte,1)==HAL_ERROR) rx_restart = true;
     }
     ```
     在 STM32F4 HAL 中，`HAL_UART_Transmit_IT()`（第 93 行）与 `HAL_UART_Receive_IT()` 共享 `huart->Lock`。并发访问遇到锁竞争或接收未就绪时，HAL 返回 **`HAL_BUSY`** 而非 `HAL_ERROR`。当前判断 `== HAL_ERROR` 为假，导致 `rx_restart` 被永久清零且未重新武装接收中断，**串口接收彻底死锁直至整机复位**。
  2. `HAL_UART_ErrorCallback()` 仅设置软件标志 `overrun = true; rx_restart = true;`，未按 RM0090 清除硬件 `ORE/FE/NE/PE` 标志（如 `__HAL_UART_CLEAR_OREFLAG` / `__HAL_UART_CLEAR_FEFLAG` / `__HAL_UART_CLEAR_NEFLAG` / `__HAL_UART_CLEAR_PEFLAG`），且桩头文件与 `test_board.c` 完全未声明和覆盖该回调。
- **可复现反例输入**：
  1. 在 `HAL_UART_RxCpltCallback()` 触发重武装失败置位 `rx_restart = true` 后，令 `uart_step()` 调用 `HAL_UART_Receive_IT()` 返回一次 `HAL_BUSY`（模拟 `huart->Lock` 竞争），随后恢复可返回 `HAL_OK`，再输入 `SET INTERVAL 3000\n` —— 当前实现不再重武装接收，后续命令永久失联。
  2. 注入硬件 `ORE` 触发 `HAL_UART_ErrorCallback(&huart2)`，随后发送 `SET INTERVAL 2500\r\n` —— 当前测试未覆盖且未校验硬件错误标志清零。
- **修复要求**：
  - 将 `uart_step()` 重武装判断改为 `!= HAL_OK` 才保持重试（`HAL_BUSY` 与 `HAL_ERROR` 均必须继续重试）。
  - 在 `HAL_UART_ErrorCallback()` 中显式清除硬件 `ORE/FE/NE/PE` 错误标志（并在 `tests/hal_stub/stm32f4xx_hal.h` 提供标准宏与清错计数断言）。
  - 在 `tests/hal_stub/test_board.c` 补齐 `HAL_BUSY` 恢复与 `HAL_UART_ErrorCallback` 回归测试，并留存「先红后绿」复现日志。

### [P1-1 重要] 裸 `volatile` SPSC 并发无内存序屏障 + 非原子标志竞态 + 空队列 `overrun` 错杀合法命令

- **位置**：`stm32/board.c:10–18, 35–44, 53–62, 65–83, 101–123`
- **缺陷根因**：
  1. **裸 `volatile` 违反并发内存序**：`rx[128]`/`head`/`tail` 与 `edges[88]`/`captured` 仅依赖 `volatile`，缺失 C11 `<stdatomic.h>` `memory_order_release/acquire`（或 `__DMB()`），在 `-O2` 下允许编译器/处理器将载荷写入重排到索引更新之后（SEI CERT `CON40-C` / Eide & Regehr 2008）。
  2. **非原子读改写竞态**：`if (rx_restart) { rx_restart = false; ... }`（第 101–102 行）与 `if (overrun) { overrun = false; ... }`（第 115–116 行）在读与清之间若被 UART ISR 抢占并再次置位，主循环随后的 `= false` 会静默吞掉新触发事件。
  3. **空队列 `overrun` 错杀合法新命令**：第 115 行 `if (overrun)` 误写在 `else if (tail != head)` 分支内。当队列为空（`tail == head`）发生一次硬件错误置位 `overrun = true` 后，标志会滞留不处理；待下一条**完全合法**的命令首字节 `'S'` 入队后才触发清队列与 `discard = true`，直接冤杀新命令并返回 `ERR FORMAT`。
  4. **`BASEPRI` 快照覆盖不全**：`drain_edges()`（第 53–58 行）仅在 `BIT_LOW || BIT_HIGH` 阶段用 `BASEPRI` 保护 `captured` 与 `micros()` 快照，但在 `RESPONSE`/`ACK_LOW`/`ACK_HIGH` 阶段未加保护，仍存在 EXTI 抢占撕裂时间戳快照的窗口。
- **可复现反例输入**：
  - 队列为空（`tail == head`、`length == 0`）→ 触发 `HAL_UART_ErrorCallback(&huart2)` → 调用 `board_step()` 推进 1 次 → 紧接着输入合法命令 `SET INTERVAL 2500\n` → 当前实现吞掉首字节并返回 `ERR FORMAT`，`interval_ms` 未变更。
- **修复要求**：
  - 使用 C11 `<stdatomic.h>`（`_Atomic` + `memory_order_release`/`acquire` + `atomic_exchange_explicit(..., memory_order_acq_rel)`）保护 `head`/`tail`/`captured`/`listening`/`tx_busy`/`overrun`/`rx_restart`（在 Cortex-M4 单核上配合编译器屏障/原子操作零额外锁开销且满足 `-O2` 内存序）。
  - 将 `overrun` 检查移出 `else if (tail != head)` 块，每轮 `uart_step()` 优先处理；若当时已有半截未结束行（`length > 0` 或队列非空）才置 `discard = true` 丢弃至下一 `\n`，若本身为空行且队列为空则清错后直接准备接收新行，不误杀后续合法命令。
  - 将 `drain_edges()` 双指令 `BASEPRI=0x30` 快照保护扩展到 `RESPONSE..BIT_HIGH` 全接收期（保持微秒级 2 指令极短窗口）。

### [P1-2 重要] `command()` 复合畸形参数错误优先级错判 + `snprintf` 与命令 `send_frame()` 返回值丢弃

- **位置**：`core/telemetry.c:12–19, 30–40`、`core/oled_view.c:11–34`、`stm32/board.c:110–112, 128–131`
- **缺陷根因**：
  1. `core/telemetry.c:13–18` 在单遍循环内同时校验数字字符与 `UINT32_MAX` 溢出：遇到 `SET INTERVAL 9999999999999abc` 时，扫到第 10 位数字即提前返回 `ERR RANGE`，漏扫尾部非法字符 `'abc'`，违反语法错误优先于范围越界（`ERR FORMAT > ERR RANGE`）原则（CERT `INT30-C` / `ERR34-C`）。
  2. `core/telemetry.c:31, 33`、`core/oled_view.c:11–33`、`stm32/board.c:110, 128` 均未校验 `snprintf` 返回值是否 `< 0` 或 `>= cap`（MISRA Rule 17.7）。
  3. `stm32/board.c:131` 调用 `send_frame()` 发送命令回复时忽略返回值；当 `HAL_UART_Transmit_IT()` 返回 `HAL_BUSY` 时，该条 `OK` / `ERR` 响应被静默丢弃且永不重发。
- **可复现反例输入**：
  1. `command(&t, "SET INTERVAL 9999999999999abc")` → 当前返回 `"ERR RANGE"`，预期返回 `"ERR FORMAT"` 且 `t.interval_ms` 不变。
  2. 在 `test_board.c` 中令发送命令回复时的首次 `HAL_UART_Transmit_IT()` 返回 `HAL_BUSY`，下一次返回 `HAL_OK` → 当前实现丢弃 `OK\r\n` 回包。
- **修复要求**：
  - 将 `command()` 拆为两步：先遍历完整字符串确认所有字符为 `'0'..'9'`（否则一律返回 `"ERR FORMAT"`），再做防溢出累加及 `>= 2000u` 判断（否则返回 `"ERR RANGE"`）。在 `tests/unit.c` 补齐 `9999999999999abc`、`4294967295`、`4294967296`、`000000000002000`、`+2000`、`-1` 用例。
  - 统一校验 `snprintf` 返回值（`< 0` 或 `>= cap` 时明确截断/标记安全回退），禁止静默丢弃返回值。
  - 在 `stm32/board.c` 中为命令回复增加独立 `reply_pending` 缓冲与状态标志，与 `app.report` / `key_pending` 同等支持 `HAL_BUSY` 重试发送。

### [P2-1 建议] `display.c` 缺失 `HAL_SPI_ErrorCallback`、`scheduler.c` 负偏差盲区与 HAL 桩类型保真度

- **位置**：`stm32/display.c:48–64`、`core/scheduler.c:22–25`、`tests/hal_stub/stm32f4xx_hal.h:11, 39–40`、`tests/run_acceptance_sim.py`
- **缺陷根因**：
  1. `stm32/display.c` 未实现 `HAL_SPI_ErrorCallback()`，且 `transfer()` 启动失败时调用 `HAL_SPI_TxCpltCallback()` 复用成功回调；真实硬件上若 SPI1 DMA 中途出错，不会进入 `TxCpltCallback`，导致 `busy` 永为 `true`、CS 永低、OLED 永久冻结。
  2. `core/scheduler.c:25` 仅判断 `if (s->error_ms > s->max_error_ms)`，忽略了负偏差绝对值。
  3. `tests/hal_stub/stm32f4xx_hal.h:11` 将 `GPIOB`/`GPIOC` 设为 `enum` 整数而非 `GPIO_TypeDef *`，未能对真实 STM32F4 HAL 指针签名做编译期防呆。
  4. 构建脚本仅在 `-O0` 下编译运行，缺少 `-O2` 下的回归验证。
- **可复现反例输入**：
  - 注入一次 `HAL_SPI_ErrorCallback(&hspi1)` 后继续调用 `board_step()` 并触发页面刷新 → 当前实现 `busy` 永久卡死，后续帧数不再增长。
- **修复要求**：
  - 在 `stm32/display.c` 新增 `HAL_SPI_ErrorCallback()`（拉高 CS、清 `busy = false`、保留 `pending` 以便重试），并抽离独立的 `spi_release_cs()` 供失败路径调用。
  - `core/scheduler.c:25` 对 `error_ms` 按绝对值更新 `max_error_ms`。
  - `tests/hal_stub/stm32f4xx_hal.h` 将 `GPIOB`/`GPIOC` 升级为 `GPIO_TypeDef *` 指针宏；`tests/run_acceptance_sim.py` 增加 `-O2` 编译+执行回归（验证无优化期警告或行为漂移）。

---

## 四、模拟 vs 实物诚实边界核查表

> 核查结论：**诚实边界达标（无模拟冒充实测行为）**。`README.md`、`docs/ACCEPTANCE_REPORT.md`、`docs/WIRING_AND_TIMERS.md`、`docs/TIMER_TROUBLESHOOTING.md` 与 `sim/sim_main.c:79` 均显式标注了「PC 加速仿真」与 `UNVERIFIED_HW，未实测（待硬件上板验收）`，且如实保留了 M2 首跑测试脚本口径错误日志（`M2-first.log`）。

| 验收项目 | 当前验证环境 | 真实状态 | 备注与待补事项 |
|---|---|---|---|
| 核心调度 32 位 Tick 回绕（`0xFFFFFFF0 -> 0x00000010`）与 19-tick 启动 | PC (`unit.exe`) | **PC 已验证** | 需补 `-O2` 复测 |
| 2.0 ℃ 定点回差（`299→300→281→280→281`）、8 点 ADC 滤波、3 态 PWM | PC (`unit.exe` / `sim.exe`) | **PC 已验证** | 双向动态调阈值已覆测 |
| 连续 3 次故障与 OLED 3 页 / UART / 报警三端旧值阻断 | PC (`unit.exe` / `sim.exe` / `hal.exe`) | **PC 已验证** | 1/2 次失败保持锁存不报旧值，第 3 次进 FAULT |
| 按键 10 ms/30 ms 去抖、20 次采样窗内切页与真实 `key_lat_ms` (`30–39 ms`) | PC (`unit.exe` / `sim.exe`) | **PC 已验证** | 动态实测差值，非常量伪造 |
| 2 小时加速仿真（3600 样本、0 漏采样、4 次注入断线恢复） | PC 加速仿真 (`sim.exe`) | **PC 加速仿真已验证** | 已显式标注非实板 2 小时 |
| DHT11 83 截断点 `149 µs / 150 µs` 防拔线超时与校验和拒绝 | PC HAL 桩 (`hal.exe`) | **PC 桩已验证** | 覆盖全部 83 个边沿位置 |
| UART `HAL_BUSY` 重试、`HAL_UART_ErrorCallback` 清 ORE、空队列 ORE、TX 忙重发、SPI DMA 错误恢复 | PC HAL 桩 (`hal.exe`) | **UNVERIFIED（当前存在 P0/P1 缺陷）** | **本轮返工必补（先红后绿）** |
| `SET INTERVAL` 复合畸形超长参数优先级（`9999999999999abc`） | PC (`unit.exe`) | **FAIL（当前误报 `ERR RANGE`）** | **本轮返工必补** |
| STM32F407 真实烧录、DHT11 物理脉宽与实际拔插、逻辑分析仪抓波 | STM32F407 实物板 | **`UNVERIFIED_HW`** | 待硬件上板验收 |
| 115200 并发串口实测 ORE、DWT 单步耗时上界、SPI DMA 刷新与按键至 OLED 视觉延迟 | STM32F407 实物板 | **`UNVERIFIED_HW`** | 待硬件上板验收 |
| RTC 备份域掉电保持、真实 2 小时连续运行稳定性 | STM32F407 实物板 | **`UNVERIFIED_HW`** | 待硬件上板验收 |

---

## 五、给 Codex 的定向返工提示词（可直接复制投喂）

```markdown
【P02 定向返工任务 — Round 1 红队缺陷精准修复与先红后绿复测】
项目目录：`02-stm32`（请先阅读本目录 `audit/audit-round-01.md`）。

请严格遵守全局工程宪章，特别强调：
- **Rule #6**：完成修改与测试后直接交付原始编译与测试日志，**绝对禁止自行撰写代码审核报告或给分**；由独立审计官进行 Round 2 终审。
- **Rule #7（公开仓隐私卫生）**：所有源码、文档与日志严禁写入本机绝对路径（如 `D:\...`、`C:\Users\...`）或任何个人隐私信息，一律使用项目相对路径。

请仅做以下 5 项最小精准修复与回归测试，不要推翻已通过的核心状态机架构：

1. **修复 P0-1（UART `HAL_BUSY` 接收死锁 + 硬件 ORE 清错）**：
   - 修改 `stm32/board.c`：`uart_step()` 重武装 `HAL_UART_Receive_IT()` 时必须判断 `!= HAL_OK` 才保持重试（不能只判 `== HAL_ERROR`），确保遭遇 `HAL_BUSY` 后下一轮自动恢复。
   - 修改 `stm32/board.c`：`HAL_UART_ErrorCallback()` 中调用标准 STM32F4 HAL 清错宏（`__HAL_UART_CLEAR_OREFLAG` / `__HAL_UART_CLEAR_FEFLAG` / `__HAL_UART_CLEAR_NEFLAG` / `__HAL_UART_CLEAR_PEFLAG`），并在 `tests/hal_stub/stm32f4xx_hal.h` 中补充 `HAL_UART_ErrorCallback` 声明及对应清错宏桩实现（记录清错计数供断言验证）。

2. **修复 P1-1（消除裸 `volatile` SPSC 并发、非原子标志竞态与空队列 `overrun` 错杀）**：
   - 在 `stm32/board.c` 中引入 `<stdatomic.h>`，将 ISR 与主循环共享的 `head`、`tail`、`captured`、`listening`、`tx_busy`、`overrun`、`rx_restart`、`ticks` 升级为 `_Atomic`：
     - SPSC 队列（`rx` 与 `edges`）写载荷后用 `memory_order_release` 发布索引，读索引时用 `memory_order_acquire` 获取；
     - `rx_restart` 与 `overrun` 使用 `atomic_exchange_explicit(..., false, memory_order_acq_rel)` 原子消费，消除读改写丢标志窗口。
   - 将 `overrun` 处理移出 `else if (tail != head)` 块，在 `uart_step()` 顶部（重武装之后）优先处理；仅当存在未结束半行（`length > 0` 或队列非空）时置 `discard = true` 丢弃至下一 `\n`，若本身为空行且队列为空则直接清空状态准备接收下一条合法命令，避免误杀新命令。
   - 将 `drain_edges()` 的极短双指令 `BASEPRI` 快照保护覆盖 `RESPONSE` 至 `BIT_HIGH` 全部活跃接收阶段（保持 `PRIMASK` 屏蔽时间为 0 µs）。

3. **修复 P1-2（`command()` 复合畸形参数优先级 + `snprintf` 检查 + 命令回包 `HAL_BUSY` 重试）**：
   - 修改 `core/telemetry.c`：`command()` 改为先全串校验所有字符必须为 `'0'..'9'`（发现任一非数字立即返回 `"ERR FORMAT"`），再执行无溢出累加与 `>= 2000u` 校验（越界返回 `"ERR RANGE"`）。确保 `SET INTERVAL 9999999999999abc` 返回 `"ERR FORMAT"` 且 `interval_ms` 不变。
   - 对 `core/telemetry.c`、`core/oled_view.c`、`stm32/board.c` 中所有 `snprintf` 调用检查返回值（禁止忽略 `< 0` 或截断）。
   - 在 `stm32/board.c` 中为命令回复增加独立 `reply_pending` 与缓冲，在 `send_frame()` 返回 `false`（如 `HAL_BUSY`）时下轮重试发送，禁止静默丢包。

4. **修复 P2-1（SPI DMA 错误回调 + 负偏差绝对值 + HAL 桩指针签名 + `-O2` 回归）**：
   - 在 `stm32/display.c` 中实现 `HAL_SPI_ErrorCallback()`（拉高 CS、原子清 `busy = false`、保留 `pending = true` 等待重传），并拆出独立 `spi_release_cs()` 供启动失败路径调用；同步在 `tests/hal_stub/stm32f4xx_hal.h` 声明该回调。
   - 修改 `core/scheduler.c`：`start_sample()` 按绝对值更新 `max_error_ms`。
   - 修改 `tests/hal_stub/stm32f4xx_hal.h`：将 `GPIOB`/`GPIOC` 改为 `GPIO_TypeDef *` 指针类型以对齐真实 CubeF4 HAL 签名。

5. **补齐「先红后绿」故障复现证据与 `-O2` 全量复测**：
   - 先用未修复逻辑或独立复现记录输出一份 `evidence/sim/hal_fail_repro.log`，真实记录修复前以下反例失败现场：(a) `HAL_UART_Receive_IT` 返回 `HAL_BUSY` 导致接收死锁；(b) 空队列 `HAL_UART_ErrorCallback` 后合法命令被误杀；(c) `SET INTERVAL 9999999999999abc` 误报 `ERR RANGE`。
   - 修复后在 `tests/unit.c` 补齐 `SET INTERVAL` 边界用例（`9999999999999abc`、`4294967295`、`4294967296`、`000000000002000`、`+2000`、`-1`）及负偏差统计断言；在 `tests/hal_stub/test_board.c` 补齐 `HAL_BUSY` 接收重试、ORE 清错断言、空队列 ORE 后合法命令执行、命令回复 TX `HAL_BUSY` 重试、以及 `HAL_SPI_ErrorCallback` 恢复重试用例。
   - 更新 `tests/run_acceptance_sim.py`：在保留 `-O0` 全量构建测试的基础上，增加 `-std=c17 -Wall -Wextra -Wpedantic -Werror -O2` 的三目标编译与运行复测，保存完整原始日志到 `evidence/sim/` 并同步更新 `docs/ACCEPTANCE_REPORT.md`（继续保持 `UNVERIFIED_HW` 诚实标注）。
```

---

## 六、给本人的 3 道硬核答辩追问

1. **为什么 `stm32/board.c:55` 用 `BASEPRI = 0x30` 而不是 `__disable_irq()`（`PRIMASK = 1`），且只包住读取 `captured` 和 `micros()` 这两行？**
   - 追问点：在 `NVIC_PRIORITYGROUP_4` 下 `USART2=1`、`TIM3=2`、`EXTI9_5=3` 时，`BASEPRI=0x30` 实际屏蔽了哪些中断、放行了哪些中断？为什么如果像常见裸机教程那样在 DHT11 整帧 4–5 ms 期间关全局中断，115200 bps 串口必然发生 `ORE`（按 10 bit/字节计算每字节多长时间，F407 USART2 硬件 RX 缓冲区有几级）？为什么把 `BASEPRI` 缩到两行快照而不包住整个 `for` 解码循环？
2. **在 `core/alarm_fsm.c:14–28` 中，连续失败第 1 次、第 2 次和第 3 次的行为有什么本质区别？为什么要强调「三端阻断旧值」？**
   - 追问点：当系统原本处于 `ALARM_ACTIVE`（报警中），此时 DHT11 偶尔校验失败 1 次，你的代码里 `valid`、`temp_x10`、`state` 和 OLED/UART 输出分别是什么？如果此时电位器把阈值从 30.0 ℃ 拧到 40.0 ℃，`alarm_threshold()` 为什么直接 `return` 而不解除报警？直到连续失败第 3 次进入 `SENSOR_FAULT` 后，恢复为正常报警状态需要什么条件？
3. **为什么 `core/scheduler.c:63` 对 DHT11 的 18 ms 低电平起始信号写的是 `due(now, t->start_ms, 19u)` 而不是 `18u`，且 `due()` 写 `(uint32_t)(now_ms - last_ms) >= period_ms` 而不是 `now_ms >= last_ms + period_ms`？**
   - 追问点：当 1 ms `TIM3` tick 与主循环非同步时，如果在第 `N` 个 tick 的末尾 0.99 ms 发起拉低，写 `18u` 最坏实际低电平脉宽只有多少毫秒、为什么会违背 DHT11 数据手册的 ≥ 18 ms 最小起始脉宽？同时，32 位无符号毫秒计数器大约运行多少天会发生回绕？如果写成 `now_ms >= last_ms + period_ms` 在 `last_ms = 0xFFFFFFF0, period_ms = 20` 时会发生什么？
