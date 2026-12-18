# P02 独立红队审计报告（Round 3 终审）

- **审计对象**：`02-stm32`（P02｜STM32 非阻塞环境采集与报警终端）
- **审计基准**：`03_gemini_p01_p10_v2.md` + Round 2 撤回重审清单（`audit/audit-round-02-reopened.md`）+ 独立本机实跑核验
- **隐私与公开仓检查**：全部源码、工程思维链路文档、验收文档与测试日志零个人隐私及本机绝对路径残留（符合 Rule #7）。

---

## 一、审核结论

**`APPROVED`**

Round 2 撤回重审提出的 4 项深层缺陷（异步 TX 饿死 RX + HAL 桩同步假绿、`board_start()` 重入脏状态与 4 槽按键快照 FIFO、2 小时仿真全周期动态工况、全量显式最小内存序与格式化极限哨兵测试）全部高质量闭环；`docs/ENGINEERING_TRACE.md` 给出了完整可核验的第一性原理定量推导、逐变量原子内存序表与架构权衡；所有构建产物（`async_fail_repro.exe`、`unit.O2.exe`、`hal.O2.exe`、`sim.O2.exe`）均已在本地实跑核验通过，且虚实边界全程诚实标注 `UNVERIFIED_HW`。

---

## 二、五维量化评分（总分 98 / 100）

| 维度 | 满分 | 得分 | 核销与扣分精确依据 |
|---|---:|---:|---|
| **1. 需求与协议一致性** | 25 | **25** | 核心协议、回差、三端旧值屏蔽、复合畸形参数优先级与全双工异步命令回复（8 槽 `const char *` 回复队列 + 4 槽按键快照 FIFO）全部通过验证；2 小时仿真覆盖早/中/晚动态调周期（`3000 / 1999 / 2000`）、双向调阈（4 次切换）、7 ms 注入抖动与两段 4 连断故障恢复。 |
| **2. 边界与异常安全** | 25 | **25** | `stm32/board.c:115–169` 彻底解耦 RX 消费与 `tx_busy`，按 `head` 快照有界排空并支持 8 条待发回复，15191 µs 异步 TX 期间灌入 171 B 峰值仅 19 B、丢弃 0 B；`test_board.c:46` 主动校验在途发送缓冲零篡改；`board.c` 与 `display.c` 全部 11 个 `_Atomic` 变量 100% 使用显式最小内存序（零隐式 `seq_cst`）；`board_start()` 启动前全量清零静态状态与原子标志；`unit.c:12–50` 用左右哨兵字节实测 `UINT32_MAX` / `INT64_MIN/MAX` 与 30 列 OLED 截断回退零越界。 |
| **3. 架构与可移植性** | 20 | **20** | `core/` 与 `stm32/` 彻底解耦，零 `HAL_Delay`、零 `__disable_irq()`、零动态内存；`P02_PROBE` / `P02_FORMAT_PROBE` 仅存在于测试翻译单元，不污染生产固件接口；HAL 桩使用 `GPIO_TypeDef *` 对齐真实 CubeF4 签名。 |
| **4. 测试证据真实与完备度** | 20 | **18** | 具备完整的两轮「先红后绿」实跑证据：`hal_fail_repro.exe`（exit 3）与 `async_fail_repro.exe`（exit 1，`RX peak=127 dropped=44 correct=5/9`）均经本机独立复跑确认；`-g -O0` 与 `-O2` 共 6 目标零警告（6 份 `.build.log` 为 0 字节）且实跑全绿。<br>**-2（客观硬件边界扣分）**：STM32F407 真板烧录、ARM 机器码内存屏障、真实 EXTI/UART 抢占、物理 DHT11 拔插与 2 小时真板长跑仍为 `UNVERIFIED_HW`。 |
| **5. 工程可维护与答辩就绪度** | 10 | **10** | `docs/ENGINEERING_TRACE.md` 完整记录定量算式、先红后绿实验步骤、11 变量并发契约表、4 方案权衡与未验证硬件条件，行号与源码一一对应，具备极高可审计性与答辩穿透力。 |
| **合计** | **100** | **98** | **所有 PC/HAL 桩可验证项全部闭环，正式放行归档。** |

---

## 三、Round 2 撤回缺陷逐项核销记录

| 缺陷编号 | 级别 | 修复位置 | 本机独立实跑核验结果 | 状态 |
|---|---|---|---|---|
| **P0-NEW** | P0 阻塞 | `stm32/board.c:16–19, 115–169`、`tests/hal_stub/test_board.c:38–62, 286–331` | 实跑 `async_fail_repro.exe` 退出 1（`peak=127 dropped=44 correct=5/9 interval=2600`）→ 实跑 `hal.O2.exe` 退出 0（`busy_steps=171 RX peak=19 dropped=0 replies=9 correct=9 interval=2900`）且验证在途 TX 缓冲零改写 | **已闭环** |
| **P1-NEW-1** | P1 重要 | `stm32/board.c:20–22, 157–207, 226–231`、`test_board.c:333–388` | 实跑 `hal.O2.exe` 通过 4 槽按键快照 FIFO（`61→100 ms page=2`、`155→190 ms page=3`）与全脏状态重入 `board_start()` 清零后首条 `SET INTERVAL 2500 -> OK` | **已闭环** |
| **P1-NEW-2** | P1 重要 | `sim/sim_main.c:24–46, 75–96, 112–190` | 实跑 `sim.O2.exe` 退出 0：`regions early=8 middle=9 late=9 commands=3`、`pot_transitions=4`、`samples=3598 gaps=3597 min_ms=2000 max_ms=3000 max_error_ms=7 failures=8`（数学精确对齐 `3592×2000+4×3000+2007+2000=7200007 ms`） | **已闭环** |
| **P1-NEW-3** | P1 重要 | `stm32/board.c`（全 8 变量）、`stm32/display.c`（全 3 变量）、`tests/unit.c:12–50`、`docs/ENGINEERING_TRACE.md` 第 3 节 | 零隐式 `_Atomic` 读写；实跑 `unit.O2.exe` 退出 0，覆盖 `UINT32_MAX`、`INT64_MIN/MAX`、正常/故障遥测回退与 30 列 OLED 截断哨兵校验 | **已闭环** |

---

## 四、模拟 vs 实物诚实边界核查表

| 验收项目 | 当前环境 | 状态 |
|---|---|---|
| 32 位回绕、19-tick 启动、正负误差绝对值、2.0 ℃ 回差、8 点 ADC 滤波、3 态 PWM、格式哨兵回退 | PC (`-O0` & `-O2`) | **PC 已验证（本机实跑核验）** |
| 全周期 2 小时动态仿真（早/中/晚 26 次按键、周期动态切换、4 次调阈切换、7 ms 注入抖动、两段 4 连断恢复） | PC 加速仿真 (`-O0` & `-O2`) | **PC 仿真已验证（本机实跑核验）** |
| 异步 TX 占线 15.19 ms 全双工突发 171 B、在途缓冲只读校验、4 槽按键 FIFO、脏重入、ORE/FE/NE/PE 清错、SPI DMA 恢复、83 截断点超时 | PC HAL 桩 (`-O0` & `-O2`) | **PC 桩已验证（含两轮先红后绿实跑）** |
| STM32F407 真板编译烧录、ARM 内存屏障指令、物理 DHT11 脉宽与拔插、真实硬件 ORE、OLED 光学延迟、RTC 备份域掉电与 2 小时实板长跑 | STM32F407 实物板 | **`UNVERIFIED_HW`** |

---

## 五、给 Codex 的定向返工提示词

结论已为 **`APPROVED`**，P02 无需继续返工。

---

## 六、给本人的 3 道硬核答辩追问（终审压轴）

1. **为什么在 15.19 ms 异步发送 175 B 遥测帧、同时涌入 9 条 19 B 命令（共 171 B）时，只把 RX 和 TX 解耦但保留“单槽 `reply_pending`”依然会溢出？为什么改成 8 槽 `const char *` 指针队列就能把 `RX peak` 从 127 压到 19？**
   - 追问点：算出 `171 - 19 = 152 B > 127 B` 与 `171 - 8 × 19 = 19 B` 的边界条件；如果某天 `command()` 改成返回动态拼装的局部变量字符串（而非字符串字面量），这个 8 槽 `const char *` 指针队列会发生什么致命 Bug？
2. **在 `stm32/board.c:117` 和 `121` 中，消费 `rx_restart` 与 `overrun` 时用的是 `atomic_exchange_explicit(..., false, memory_order_acquire)` 而不是 `memory_order_acq_rel`，这在并发内存模型上为什么是成立的？**
   - 追问点：`release` 语义是给谁看的？在这两个标志上，ISR 只写不读、主循环交换清零后不向 ISR 发布新载荷，为什么只需要 `acquire` 同步 ISR 在置 `true` 之前的写操作？如果将来改成主循环写完某缓冲后再通过另一个原子标志通知 ISR，还能只用 `acquire` 吗？
3. **在 `stm32/board.c:171–207` 中，`board_start()` 清零了全部软件队列与原子标志，为什么 `docs/ENGINEERING_TRACE.md` 特意写明“前提是调用方已静止旧外设与中断，不负责取消仍在硬件执行中的旧事务”？**
   - 追问点：如果 STM32 正在用 DMA 往 SPI1 或 USART2 发送旧数据时，软件直接清零 `busy`/`tx_busy` 和 `memset(tx, 0)` 会发生什么硬件级故障？真实 MCU 工程中应该通过什么方式做软复位或中止外设传输？
