# P01 独立红队审计报告（Round 1）

- **审计对象**：`01-c-cli`
- **审计基准**：`docs/SPEC_LOCK.md`、`03_gemini_p01_p10_v2.md`（通用独立审核宪章 + P01 v2 反例清单）
- **审计范围**：`core/`、`pc/`、`stm32/`、`tests/`、`docs/`、`README.md`、`evidence/sim/M1.log`–`M7.log`、`evidence/sim/A.log`

## 一、审核结论

**`APPROVED_WITH_FIXES`**

A 版可移植核心（`core/line.c`、`core/cli.c`、`pc/main_pc.c`）与 M6 无锁 SPSC 队列（`stm32/ring_buffer.c`）实现精炼、证据真实、虚实边界诚实，但 B 版 `stm32/uart_cli_port.c` 存在 **1 个 P0 阻塞级 UART 接收永久死锁缺陷**与 **1 个 P1 `huart->Lock` 并发锁冲突缺陷**，必须完成定向修复并补齐回归测试后方可归档放行。

## 二、五维量化评分（总分 81 / 100）

| 维度 | 满分 | 得分 | 扣分精确依据（文件 / 函数 / 行号） |
| :--- | ---: | ---: | :--- |
| 需求与协议一致性 | 25 | 23 | A 版 11 条命令、5 态行状态机、两阶段十进制解析与事务提交完全符合 `SPEC_LOCK.md`；扣 2 分：`stm32/uart_cli_port.c` `HAL_UART_RxCpltCallback:53–56` 与 `HAL_UART_ErrorCallback:79–84` 未满足非 ORE 错误后的可恢复通信契约（-1.5），且 `docs/` 缺少真实失败案例复盘记录（-0.5）。 |
| 边界与异常安全 | 25 | 16 | `core/line.c` 与 `stm32/ring_buffer.c` 边界与内存序严谨；扣 9 分：`stm32/uart_cli_port.c:53–56, 79–84` 存在非 ORE 错误后永久接收死锁 P0 缺陷（-5）；`stm32/uart_cli_port.c:22–30, 89–93, 112` 存在 `HAL_UART_Transmit` 锁冲突误报与循环内重挂饥饿 P1 缺陷（-3）；`core/cli.c:142`、`core/device.h:14`、`stm32/uart_cli_port.c:32` 缺 `NULL` 指针保护及 `uart_cli_port.c:73–74` 未判 `SR.ORE` 即无条件读 `DR`（-1）。 |
| 架构与可移植性 | 20 | 18 | `core/` 零动态内存、零禁用原语、零平台依赖；`pc/main_pc.c:12–13` 正确启用 `_O_BINARY`；`stm32/ring_buffer.c:3` 强制 `_Static_assert(ATOMIC_INT_LOCK_FREE == 2)`；扣 2 分：`stm32/uart_cli_port.c:112` 阻塞 TX 与 ISR `HAL_UART_Receive_IT` 争用同一 `huart->Lock` 未处理（-1.5）；`README.md:13, 27` 硬编码 `C:\Python314\python.exe` 影响跨机复现（-0.5）。 |
| 测试证据真实与完备度 | 20 | 16 | `M1.log`–`M7.log`、`A.log` 与 `acceptance.json/md` 全程 `-std=c17 -Wall -Wextra -Wpedantic -Werror` 退出码 0，且 B 版诚实标注 `UNVERIFIED_HW`；扣 4 分：`tests/hal_stub/stm32f4xx_hal.h` 与 `tests/test_uart_port.c` 未建模 `FE/NE/PE` 与 `huart->Lock` 导致 P0/P1 漏检（-2.5）；`tests/test_line.c` 与 `tests/run_acceptance_pc.py` 缺 `63B + \r + 'A' + \n` 与“第 5 字节 `\t`、总长 70 字节”显式回归用例（-1.5）。 |
| 工程可维护与答辩就绪度 | 10 | 8 | 模块划分干净、文档克制清晰、`README.md:36` 主动披露 `snprintf` 的 MISRA Rule 21.6 偏离；扣 2 分：缺 1 个真实红队失败案例复盘（-1.5），`stm32/uart_cli_port.c:112` 存在 `(uint8_t *)reply` 去 `const` 强转（-0.5）。 |

## 三、缺陷清单（P0 阻塞 / P1 重要 / P2 建议）

### [P0-1 阻塞] 非 ORE 串口错误（FE/NE/PE）导致 STM32 UART 接收永久死锁
- **位置**：`stm32/uart_cli_port.c`：`HAL_UART_RxCpltCallback()`（第 53–56 行）、`HAL_UART_ErrorCallback()`（第 70–85 行）
- **缺陷根因**：
  1. 在真实 STM32F4 HAL（`stm32f4xx_hal_uart.c`）中，当发生非阻塞 `FE`/`NE`/`PE`（不含 `ORE`）时，HAL 会置位 `huart->ErrorCode`（如 `HAL_UART_ERROR_FE`），维持 `huart->RxState == HAL_UART_STATE_BUSY_RX`，并调用 `HAL_UART_ErrorCallback()`，且**不会**在错误回调后自动将 `ErrorCode` 清零（`ErrorCode` 通常仅在下次调用 `HAL_UART_Receive_IT()` 时复位）。
  2. 当前 `HAL_UART_ErrorCallback()` 第 80 行判断 `if (overrun || uart->RxState == HAL_UART_STATE_READY)` 为假，因此跳过 `arm_rx()`，导致 `uart->ErrorCode` 保持非零。
  3. 紧接着下一有效字节到达时，`HAL_UART_IRQHandler` 接收该字节、关闭 `RXNEIE`、将 `RxState` 置为 `HAL_UART_STATE_READY`，并调用 `HAL_UART_RxCpltCallback()`（本字节无硬件错误，**不会**再触发 `HAL_UART_ErrorCallback()`）。
  4. `HAL_UART_RxCpltCallback()` 第 53–56 行检测到残留的 `uart->ErrorCode != HAL_UART_ERROR_NONE`，调用 `ring_mark_overflow(&rx)` 后**直接 `return`**，既没有调用 `arm_rx()`，也没有置位 `retry_rx = 1`。至此 `RxState == READY`、`RXNEIE == 0`、`retry_rx == 0`，串口接收永久死亡，直到硬件复位。
- **可复现反例输入**：
  - 序列：`uart_cli_init()` 正常挂接 → 注入 `uart.ErrorCode = HAL_UART_ERROR_FE` 且保持 `uart.RxState = HAL_UART_STATE_BUSY_RX` → 触发 `HAL_UART_ErrorCallback(&uart)` → 收到下一正常字节 `'A'`（`uart.RxState = HAL_UART_STATE_READY`，触发 `HAL_UART_RxCpltCallback(&uart)`）→ 调用 `uart_cli_poll()` → 检查接收槽是否重新挂接（结果：永远不再挂接，后续发 `\nSTATUS\n` 彻底无响应）。
- **修复要求**：
  1. 在 `HAL_UART_ErrorCallback()` 中：处理完错误并标记 `ring_mark_overflow(&rx)` 后，若 `uart->RxState == HAL_UART_STATE_BUSY_RX`（HAL 保留原接收进行中），必须显式清零已处理的错误码 `uart->ErrorCode = HAL_UART_ERROR_NONE;`（或在 `overrun || uart->RxState == HAL_UART_STATE_READY` 分支执行 `arm_rx()`）。
  2. 在 `HAL_UART_RxCpltCallback()` 第 53–56 行中：遇到 `uart->ErrorCode != HAL_UART_ERROR_NONE` 返回前，**必须同时置位 `atomic_store_explicit(&retry_rx, 1u, memory_order_release)`** 作为最后防线——确保即使 `ErrorCallback` 未在之后触发，主循环 `uart_cli_poll()` 看到 `RxState != HAL_UART_STATE_BUSY_RX` 时仍能无条件拉起接收链条，彻底杜绝接收死锁。

### [P1-1 重要] 阻塞 `HAL_UART_Transmit` 持有 `huart->Lock` 引发 ISR 重挂 `HAL_BUSY` 误报与循环内重挂饥饿
- **位置**：`stm32/uart_cli_port.c`：`arm_rx()`（第 22–30 行）、`uart_cli_poll()`（第 87–116 行）
- **缺陷根因**：
  1. STM32F4 HAL 的 `HAL_UART_Transmit()`（第 112 行）在阻塞发送期间全程持有 `huart->Lock = HAL_LOCKED`（发一条 41 字节 `HELP` 回复约 3.56 ms，超时上限 100 ms）。
  2. 若发送期间串口收到 1 字节，ISR `HAL_UART_RxCpltCallback()` 调用 `arm_rx()` → `HAL_UART_Receive_IT()` 会因锁冲突直接返回 `HAL_BUSY`，此时 `arm_rx()`（第 25 行）立即无条件置位 `ring_mark_overflow(&rx)`，导致正常全双工/粘包输入误报 `ERR RX_OVERFLOW` 并清空队列中尚未消费的合法命令。
  3. 更严重的是，`uart_cli_poll()` 仅在函数入口第 89–93 行检查一次 `retry_rx`，而**未在 `for (;;)` 循环内 `HAL_UART_Transmit()` 返回之后立即检查重挂**；若队列中积压多条命令连续发送回复，或第 113 行 TX 失败提前返回 `false`，RX 将跨多次发送保持未挂接状态，必然诱发真实硬件 `ORE`。
- **可复现反例输入**：
  - 在 `tests/test_uart_port.c` 中模拟 `HAL_UART_Transmit()` 执行期间置位 `tx_locked = true`（此时 `HAL_UART_Receive_IT` 返回 `HAL_BUSY`），在 TX 钩子内触发 1 次 `HAL_UART_RxCpltCallback`：当前实现既会在多条排队命令间丢失后续合法命令，又不会在本次 `HAL_UART_Transmit` 解锁后立即重挂 RX。
- **修复要求**：
  1. 抽取 `static bool service_rx_retry(void)` 辅助函数，在 `uart_cli_poll()` 入口**以及每次 `HAL_UART_Transmit()` 返回之后（无论 `HAL_OK` 还是失败返回 `false` 之前）**都立即执行重挂尝试，缩短 RX 断流窗口到单条回复之内。
  2. 区分 `HAL_BUSY`（`huart->Lock` 暂时被 TX 占用，已入队的当前字节并未丢失）与其它错误：当 `HAL_UART_Receive_IT()` 返回 `HAL_BUSY` 时，至少先置位 `retry_rx = 1` 交由 TX 解锁后立刻重挂，并由真实硬件 `ORE` 或下一次重挂仍失败时再触发 `ring_mark_overflow(&rx)`；同时在 `stm32/BUILD_STM32.md` 中明确记录阻塞 TX 持有 `huart->Lock` 的约束（以及实板高全双工场景切换 `HAL_UART_Transmit_IT` / DMA 的演进边界）。

### [P2-1 建议] 关键红队反例未纳入自动化回归测试套件
- **位置**：`tests/test_line.c`、`tests/run_acceptance_pc.py`、`tests/hal_stub/stm32f4xx_hal.h`、`tests/test_uart_port.c`
- **缺陷根因**：
  1. `core/line.c` 逻辑本身可通过，但 `tests/test_line.c` 与 `tests/run_acceptance_pc.py` 缺少两条高阶反例的显式断言：① `63 个可打印字符 + \r + 'A' + \n`（验证 `PENDING_CR` 溢出回退为 `ERR LONG` 而非 `ERR CHAR`）；② `4 个可打印字符 + \t + 65 个可打印字符 + \n`（精确覆盖 v2 USENIX Security 2023 反例：第 5 字节 `\t` 触发 `DISCARD_CHAR`，总长 70 字节单调升级为单次 `ERR LONG`）。
  2. `tests/hal_stub/stm32f4xx_hal.h` 缺少 `HAL_UART_ERROR_FE` / `NE` / `PE` 常量、`USART_SR_ORE` 位掩码及 `tx_locked` 锁冲突模拟，`tests/test_uart_port.c` 未覆盖非 ORE 错误与 TX 锁冲突路径。
- **可复现反例输入**：上述两条行状态机反例输入字节流，以及 P0-1 / P1-1 的 HAL 桩回归用例。
- **修复要求**：在 `tests/test_line.c`、`tests/run_acceptance_pc.py`（T09）补齐上述两条行状态机断言；在 `tests/hal_stub/stm32f4xx_hal.h` 与 `tests/test_uart_port.c` 补齐 `FE` 非阻塞错误恢复回归测试与 `HAL_UART_Transmit` 锁冲突重挂测试。

### [P2-2 建议] `HAL_UART_ErrorCallback` 二次无条件读 `DR`、公共 API 空指针防呆与去 `const` 强转
- **位置**：`stm32/uart_cli_port.c:32, 71–77, 112`、`core/cli.c:142`、`core/device.h:14`
- **缺陷根因**：
  1. `uart_cli_port.c:73–74` 未判断 `(sr & USART_SR_ORE) != 0u` 即无条件读取 `DR`；在标准 STM32CubeF4 HAL 中 `HAL_UART_IRQHandler` 通常已先清 `ORE`，二次无条件读 `DR` 可能吞掉新落入的同步 `LF`。
  2. `core/cli.c:142`（`cli_execute`）、`core/device.h:14`（`device_init`）、`stm32/uart_cli_port.c:32`（`uart_cli_init`）未对入参及 `dev->set_led` 做 `NULL` 检查。
  3. `uart_cli_port.c:112` 对 `const char *reply` 使用 `(uint8_t *)reply` 去掉 `const` 限定，与 `tests/hal_stub/stm32f4xx_hal.h:17` 及新版 CubeF4 HAL 的 `const uint8_t *` 原型不一致。
- **可复现反例输入**：调用 `cli_execute(NULL, &dev, out, sizeof out)` 或 `uart_cli_init(NULL, &gpio, 1, false)` 立即触发解引用崩溃；在 `HAL_UART_ErrorCallback` 中当 `SR.ORE == 0` 且 `DR == '\n'` 时误吞同步字节。
- **修复要求**：在 `HAL_UART_ErrorCallback` 读取 `sr = uart->Instance->SR` 后仅在 `(sr & USART_SR_ORE) != 0u` 时读 `DR`（并在 `hal_stub` 中定义 `USART_SR_ORE` 验证读取顺序）；为公共入口补充 `NULL` 防呆返回错误码；在 `uart_cli_port.c:112` 直接传 `(const uint8_t *)reply`（或用明确宏说明兼容旧版 HAL）。

### [P2-3 建议] 补齐真实失败案例复盘并解除 README Python 绝对路径硬编码
- **位置**：`README.md:13, 27`、`docs/ACCEPTANCE_REPORT.md`
- **缺陷根因**：`README.md` 复现命令硬编码 `C:\Python314\python.exe`；且 `docs/ACCEPTANCE_REPORT.md` 尚未记录至少 1 个真实失败案例的“复现步骤 → 根因 → 修复 → 复测”闭环。
- **修复要求**：将本轮 P0-1（非 ORE 接收死锁）的“先写红队复现测试变红 → 修复代码 → 复测变绿”完整记录到 `docs/ACCEPTANCE_REPORT.md` 的失败案例复盘小节中，并将 `README.md` 中的 Python 命令改为通用 `python`（附注本机实测版本为 Python 3.14.3）。

## 四、模拟 vs 实物诚实边界核查表

| 验收项目 | 当前证据来源 | 实际验证环境 | 诚实性核查 | 审计状态 |
| :--- | :--- | :--- | :--- | :--- |
| A 版 `T01`–`T12`（含 50 组 `TOGGLE+GET` 100 行） | `evidence/sim/A.log`、`acceptance.json/md` | Windows MinGW-w64 GCC 16.2.0 + Python 3.14.3 原始字节管道 | 诚实标注 PC 验收，`_O_BINARY` 真实生效 | **PC PASS** |
| M6 环形队列 + `rx_line` 集成测试 | `evidence/sim/M6.log` | Windows PC 顺序驱动单测（无真实中断抢占） | 诚实标注“采用顺序驱动，未测真实抢占” | **PC PASS** |
| M7 `uart_cli_port` 适配层桩测试 | `evidence/sim/M7.log` | Windows PC `tests/hal_stub` 替身 | 诚实标注“PC HAL stub only - no STM32 hardware” | **FAIL（修复 P0/P1 后复测）** |
| B 版 `T01`–`T10` 板端复测 | 无 | 待 STM32F407 + 115200 8N1 实板 | 诚实标注 `UNVERIFIED_HW` | **UNVERIFIED_HW** |
| B 版 `T13`–`T16`（含真实 `ORE` 与 50 组一问一答） | 无 | 待 STM32F407 + ARM 交叉编译与实物串口实测 | 诚实标注 `UNVERIFIED_HW`，无虚构 ARM 构建 | **UNVERIFIED_HW** |

> 诚实边界结论：**未发现任何模拟冒充实测的失信行为**（`README.md`、`docs/ACCEPTANCE_REPORT.md`、`stm32/BUILD_STM32.md` 与 `M7.log` 四处保持 100% 一致）。

## 五、给 Codex 的定向返工提示词

```markdown
【P01 Round-1 独立红队审计定向返工指令】
工作目录：01-c-cli

独立审计发现 1 个 P0 阻塞缺陷、1 个 P1 重要缺陷及 3 项 P2 改进项。请你严格按以下最小改动范围完成修复、补测并落盘新证据。
注意：严格遵守全局铁律 #6——修复、编译、运行测试并保存日志后直接结束汇报，禁止自行做 Code Review 或自我打分。

### 1. 先复现再修复（记录真实失败案例闭环）
1. 在 `tests/hal_stub/stm32f4xx_hal.h` 中增补：
   - `HAL_UART_ERROR_PE = 1`, `HAL_UART_ERROR_NE = 2`, `HAL_UART_ERROR_FE = 4`, `HAL_UART_ERROR_ORE = 8`；
   - `USART_SR_ORE = 0x00000008u`；
   - 允许在 `tests/test_uart_port.c` 中模拟两类真实 STM32F4 HAL 行为：
     (a) **P0-1 复现用例**：注入非阻塞 `HAL_UART_ERROR_FE`（`RxState` 保持 `HAL_UART_STATE_BUSY_RX`），调用 `HAL_UART_ErrorCallback(&uart)`，再由下一有效字节触发 `HAL_UART_RxCpltCallback(&uart)`（`RxState = HAL_UART_STATE_READY`）并调用 `uart_cli_poll()`，断言接收链条必须恢复挂接且后续 `\nSTATUS\n` 返回 `ERR RX_OVERFLOW\nOK LED=OFF INTERVAL=2000\n`；
     (b) **P1-1 复现用例**：模拟 `HAL_UART_Transmit()` 执行期间持有 `huart->Lock`（使回调内 `HAL_UART_Receive_IT()` 返回 `HAL_BUSY`），发送多条连续命令时在 TX 期间触发 1 次 `RxCpltCallback`，断言 TX 解锁后 `uart_cli_poll()` 必须在循环内立即重挂 RX，且不丢失已在队列中的合法命令。
2. 先在修复 `stm32/uart_cli_port.c` 之前编译运行 `test_uart_port.exe`，将复现失败的真实输出保存到 `evidence/sim/M7_fail_repro.log`（作为 Spec 真实失败案例复盘证据）。

### 2. 定向代码修复（仅改必要位置，不破坏 A 版契约）
1. **`stm32/uart_cli_port.c`**：
   - 修复 P0-1：
     - 在 `HAL_UART_ErrorCallback()` 中，若未重挂（即 `uart->RxState == HAL_UART_STATE_BUSY_RX` 且非 `overrun`），显式清除已处理错误码 `uart->ErrorCode = HAL_UART_ERROR_NONE;`；
     - 在 `HAL_UART_RxCpltCallback()` 中，若因 `uart->ErrorCode != HAL_UART_ERROR_NONE` 提前返回，必须先执行 `atomic_store_explicit(&retry_rx, 1u, memory_order_release);` 兜底，防止任何路径下接收链条永久死锁。
   - 修复 P1-1：
     - 抽取 `static bool service_rx_retry(void)`，在 `uart_cli_poll()` 入口以及每次 `HAL_UART_Transmit()` 返回之后（无论 `HAL_OK` 还是 TX 失败返回 `false` 之前）立即尝试重挂；
     - 在 `arm_rx()` 中区分 `HAL_BUSY`（仅置位 `retry_rx = 1` 等待主循环 TX 解锁后立即重挂，不立即误置 `ring_mark_overflow`）与其他非 `HAL_OK` 错误（置位 `ring_mark_overflow` 且置位 `retry_rx = 1`）。
   - 修复 P2-2：
     - 在 `HAL_UART_ErrorCallback()` 中读取 `sr = uart->Instance->SR`，仅当 `(sr & USART_SR_ORE) != 0u` 时再读取 `uart->Instance->DR`；
     - 在 `uart_cli_init()` 补充 `uart == NULL || port == NULL` 空指针检查；
     - `HAL_UART_Transmit()` 处去掉多余的去 `const` 强转（与 `const uint8_t *` 对齐，保留兼容旧版 HAL 的简短注释）。
2. **`core/cli.c` 与 `core/device.h`**：
   - 为 `cli_execute()`（`line == NULL || dev == NULL || (out_cap > 0 && out_buf == NULL) || dev->set_led == NULL`）和 `device_init()`（`set_led != NULL` 判空保护）补充最小 `NULL` 防呆，不得引入任何动态内存或破坏既有回复语义。

### 3. 补齐高阶反例回归测试与文档更新
1. 在 `tests/test_line.c` 和 `tests/run_acceptance_pc.py`（T09）中显式新增两条反例断言：
   - `63 个可打印字符 + \r + 'A' + \n` → `ERR LONG`（验证 `PENDING_CR` 溢出回退优先级）；
   - `4 个可打印字符 + \t + 65 个可打印字符 + \n`（第 5 字节 `\t`，总长 70 字节）→ 单次 `ERR LONG`（验证 `DISCARD_CHAR -> DISCARD_LONG` 单调升级）。
2. 在 `docs/ACCEPTANCE_REPORT.md` 末尾新增「失败案例复盘（Round-1 红队缺陷闭环）」小节，如实记录 P0-1 的复现命令、`M7_fail_repro.log` 现象、根因、修复位置与复测结果；在 `stm32/BUILD_STM32.md` 补充 `HAL_UART_Transmit` `huart->Lock` 锁冲突处理说明；在 `README.md` 将 `C:\Python314\python.exe` 替换为 `python`（注明实测环境为 Python 3.14.3）。

### 4. 强制全量重编译与全套复测
- 使用 `-std=c17 -Wall -Wextra -Wpedantic -Werror -g -O0` 重新编译全部单测与 `cli.exe`（零警告通过）；
- 重新运行 `test_line.exe`、`test_cli.exe`、`test_ring_buffer.exe`、`test_rx_line.exe`、`test_uart_port.exe` 与 `tests/run_acceptance_pc.py`，更新 `evidence/sim/A.log`、`M2.log`、`M4.log`、`M6.log`、`M7.log` 及 `acceptance.json/md`；
- 保持 B 版全部硬件实测项标记为 `UNVERIFIED_HW`；完成后直接汇报改动清单与测试日志路径，不要做自我评审。
```

## 六、给本人的 3 道硬核答辩追问

1. **`core/line.c` 的 `PENDING_CR` 与 `before_cr` 为什么必须成对存在？**
   如果去掉 `before_cr` 字段，在收到 `'\r'` 后再收到 `'\n'` 时直接恢复为 `NORMAL`，当输入为 `"\t\r\n"`（第 1 字节非法 `\t` 后紧跟合法换行 `\r\n`）时会发生什么协议漏洞？请结合 `core/line.c` 第 36–41 行与第 55–57 行口述推演。
2. **`stm32/ring_buffer.c` 中 `ring_push` 与 `ring_pop` 的内存序为何分别写 `relaxed`、`acquire`、`release`，能否全部简化为 `volatile` 或全部改成 `relaxed`？**
   请沿着 Cortex-M4 单核 ISR 抢占场景与 GCC `-O2` 编译器重排两个维度说明：如果把第 27 行 `atomic_store_explicit(&q->head, next, memory_order_release)` 降级为 `memory_order_relaxed`，主循环在 `ring_pop()` 第 38 行读到什么脏数据？为什么 `ring_take_overflow()` 必须用 `atomic_exchange_explicit(..., memory_order_acq_rel)` 而不能写成 `if (q->overflow) { q->overflow = 0; }`？
3. **真实 STM32F4 HAL 下，`HAL_UART_Transmit()`（阻塞轮询）与 `HAL_UART_Receive_IT()`（中断接收）为什么会在全双工场景打架？如果面试官追问“把 `HAL_UART_Transmit` 改成 `HAL_UART_Transmit_IT` 就能彻底解决吗？”，你应该怎么回答？**
   提示：核对 STM32F4 HAL 结构体中 `huart->Lock` 的保护范围（`TX` 和 `RX` 共享同一把句柄锁 vs. 改用独立 TX 环形队列或直接寄存器操作 `USART_CR1_TXEIE`），以及 `HAL_UART_Transmit_IT` 异步发送时 `char out[CLI_REPLY_CAP]` 局部变量生命周期悬空的风险！
