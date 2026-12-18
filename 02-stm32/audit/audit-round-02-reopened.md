# P02 独立红队深度复核报告（Round 2 撤回重审）

- **状态变更**：原 Round 2 `APPROVED` 结论已**正式撤回**，重新判定为 **`APPROVED_WITH_FIXES`（深度重做）**。
- **核查结论**：
  1. **构建与日志真实性**：经实跑 `build/hal_fail_repro.exe`、`build/unit.O2.exe`、`build/hal.O2.exe` 及比对全目录秒级时间戳（`15:39:16` 失败复现 → `15:41:14` 源码修改 → `15:41:55–15:42:03` 双优化级别编译运行），Codex 确实真编译真运行，未伪造日志。
  2. **一轮即过的真正原因与深层漏网缺陷**：Round 1 提示词过于手把手，Codex 仅逐条补洞，且测试桩本身存在「同步回调假绿」盲区，掩盖了 4 项更深层的真实硬件并发与仿真有效性缺陷。

---

## 一、新增深度红队缺陷清单（必须重做）

### [P0-NEW] HAL 桩 `HAL_UART_Transmit_IT` 同步回调制造「假绿」，完全掩盖真实异步 TX 饿死 RX 环缓溢出缺陷
- **位置**：`stm32/board.c:121–149`（`uart_step`）、`tests/hal_stub/test_board.c:39–51`（`HAL_UART_Transmit_IT`）
- **缺陷根因**：
  1. `test_board.c:49` 在 `HAL_UART_Transmit_IT()` 返回前立刻同步调用 `HAL_UART_TxCpltCallback(u)`，导致整个 HAL 桩测试中 `tx_busy` **从未在多个 `board_step()` 之间保持为 `true`**，真实硬件上的异步串口发送状态被完全抹平。
  2. 在真实 STM32F407（115200 bps）上，发送一条约 170 字节的遥测帧需要 **~14.8 ms**，`tx_busy` 持续为 `true`。但 `stm32/board.c:121` 写死了 `if (tx_busy) return;`，将 RX 出队解析强行耦合在 TX 空闲分支之后！在这 14.8 ms 期间，主循环完全停止从 `rx[128]` 取字节，115200 bps 满速突发输入可达 ~170 字节，直接撑爆 127 字节可用容量的 `rx[128]` 引发必然溢出丢包！
- **可复现反例输入**：
  - 将 `test_board.c` 改为真实异步 TX 模型（`HAL_UART_Transmit_IT` 启动后置 `tx_in_flight = true`，经过若干 `board_step()` 模拟 15 ms 传输后再触发 `HAL_UART_TxCpltCallback`）；在遥测帧发送期间持续灌入 140 字节（例如 4 条合法命令）——当前实现必然触发 `overrun` 丢包！
- **修复要求**：
  - 将 `uart_step()` 的 RX 消费与 TX 状态解耦：只要 `!reply_pending`（回复缓冲区空闲），即使 `tx_busy == true`，每次 `board_step()` 也应持续从 `rx[128]` 排空字节（每步可消费多字节直至遇到 `\n` 产生一条 `reply_pending` 或队列空），彻底消除长帧发送期间的 RX 环缓饿死。
  - 改造 `tests/hal_stub/test_board.c` 的 `HAL_UART_Transmit_IT` 支持异步多步传输模型（按字节时间推进并在完成后触发 `HAL_UART_TxCpltCallback`），先复现异步发送期间 RX 溢出失败，再验证修复后零溢出通过。

### [P1-NEW-1] `board_start()` 二次初始化未清理静态状态 + `key_pending` 单槽标志在异步 TX 期间覆盖丢事件
- **位置**：`stm32/board.c:12–21, 127–133, 152–169, 187`
- **缺陷根因**：
  1. `board_start()` 重置了 `app` 与 `display_reset()`，却未清零 `head`、`tail`、`overrun`、`tx_busy`、`rx_restart`、`reply_pending`、`length`、`discard`、`key_pending`、`captured`、`listening`、`consumed`。若前序状态残留 `tx_busy = true` 或 `discard = true`，重入 `board_start()` 后直接带脏状态运行。
  2. `key_pending` 为单布尔标志且直接读取实时的 `app.key` / `app.page`；若在异步 TX 忙或连续 `HAL_BUSY` 期间发生再次按键，前一次按键事件被静默覆盖丢失。
- **修复要求**：
  - `board_start()` 在启动外设中断前统一重置所有模块静态状态与原子变量（并增加带脏状态重入 `board_start()` 的回归测试）。
  - 为按键事件增加小型定长 FIFO（例如 4 槽快照队列，记录 `pressed_ms` / `latency_ms` / `page`），异步 TX 忙期间连按不丢日志、不篡改前次切页编号。

### [P1-NEW-2] 2 小时仿真（`sim_main.c`）99.6% 时间静态空跑，未在中后段注入周期变更、故障与按键抖动压力
- **位置**：`sim/sim_main.c:24–28, 88–136`
- **缺陷根因**：
  - 3600 次采样中，除前 28 秒（前 14 次采样）外，剩余 7172 秒（3586 次采样）温度恒定 29.0 ℃、ADC 恒定 2048、零按键、零断线、零周期动态变更、零 tick 抖动注入——导致 2 小时统计指标 `min_ms=2000 max_ms=2000 max_error_ms=0` 缺乏说服力，近乎空转刷样本数。
- **修复要求**：
  - 在 `sim/sim_main.c` 2 小时仿真中分段设计贯穿全周期的动态工况（例如：前段回差与断线恢复 + 中段动态 `SET INTERVAL` 合法/非法命令与电位器跨回差调变 + 后段二次断线故障恢复与分散按键测试），同时保持确定性可复现与逐条断言校验。

### [P1-NEW-3] 裸 `_Atomic` 隐式 `seq_cst` 混用 + `snprintf` 截断回退分支覆盖率为 0%
- **位置**：`stm32/board.c:40, 64, 72, 77, 90–91, 97, 102, 105, 112, 121, 184`、`core/telemetry.c:34–35, 45–49`、`core/oled_view.c:13`
- **缺陷根因**：
  - `stm32/board.c` 混用显式 `memory_order_*` 与隐式 `seq_cst` 读写（在 Cortex-M4 上隐式 `seq_cst` 会在 ISR 内生成多余的全屏障指令）；
  - 新加的 `snprintf` / `vsnprintf` 防御截断分支在 `unit.c` 中覆盖率为 0%，属于未经验证的死路径。
- **修复要求**：
  - 统一 `stm32/board.c` 与 `stm32/display.c` 中所有 `_Atomic` 访问的显式最小足够内存序（`relaxed` / `acquire` / `release` / `acq_rel`），并逐条说明选型理由；
  - 对格式化边界或极限最大值（`UINT32_MAX` 全部计数器、超长输入）在 `unit.c` 中补齐验证断言，证明安全无越界。

---

## 二、透明思维链路交付强制要求（新增硬约束）

本轮重做要求 Codex 必须新增并交付 `docs/ENGINEERING_TRACE.md`（公开仓安全，严禁绝对路径与隐私），按以下 5 步完整展开真实工程推理链路（严禁只给结论）：
1. **缺陷根因与第一性原理推演**：逐条推导为什么原实现/原测试桩会触发或掩盖上述 4 类问题（含 115200 bps 字节时间、14.8 ms 遥测发送窗口与 127 B 环缓容量算式）。
2. **先红后绿反例设计**：展示改造为异步 TX 桩后，修复前 `board.c` 如何真实复现 RX 环缓溢出失败（留存原始 `evidence/sim/async_fail_repro.log`）。
3. **原子内存序逐变量论证表**：列出 `board.c` 与 `display.c` 中每个 `_Atomic` 变量的写者、读者、所选 `memory_order` 及防重排依据。
4. **备选方案权衡**：说明为什么选择「RX 与 TX 解耦 + 4 槽按键快照队列」而非增大 `rx[512]` 或引入全局关中断。
5. **全量复测命令与原始输出摘要**：保留 `-O0` 与 `-O2` 全量日志；继续严格遵守 **Rule #6（禁止自评/自判通过）**。
