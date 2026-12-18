# P01 独立红队审计报告（Round 2 · 终审）

- **审计对象**：`01-c-cli`
- **复核范围**：Round-1 全部 P0/P1/P2 修复项、新增回归用例、`evidence/sim/M7_fail_repro.log`、`M2.log`、`M4.log`、`M6.log`、`M7.log`、`A.log`、`docs/ACCEPTANCE_REPORT.md`、`stm32/BUILD_STM32.md`、`README.md`

## 一、审核结论

**`APPROVED`**

Round-1 检出的 1 项 P0 接收永久死锁、1 项 P1 `huart->Lock` 锁冲突及 3 项 P2 建议已全部完成最小精准修复，具备“原源码哈希 → 失败复现日志（红）→ 修复复测（绿）”完整闭环；A 版 12/12（23 个独立进程）与全套单测在 `-std=c17 -Wall -Wextra -Wpedantic -Werror` 下零警告通过，B 版硬件项继续保持 100% 诚实的 `UNVERIFIED_HW` 标注，准予 P01 软件与仿真阶段归档放行。

## 二、五维量化评分（总分 96 / 100）

| 维度 | 满分 | 得分 | 评审依据（文件 / 函数 / 行号） |
| :--- | ---: | ---: | :--- |
| 需求与协议一致性 | 25 | 25 | 全部 11 条命令、5 态行状态机、两阶段十进制解析、事务提交与真实失败案例复盘闭环全部达标。 |
| 边界与异常安全 | 25 | 24 | `stm32/uart_cli_port.c:22–33, 52–136` 完整闭合 P0-1 非阻塞 FE 死锁与 P1-1 TX 锁冲突重挂（且 `if (!service_rx_retry() \|\| tx != HAL_OK)` 保证 TX 失败路径也先重挂 RX）；`ORE` 读取已先判 `sr & USART_SR_ORE`；`cli_execute:144`、`device_init:18`、`uart_cli_init:38` 均已加判空。客观扣 1 分：`uart_cli_poll()` 仍依赖外部先成功调用 `uart_cli_init()` 的调用前置契约（未在入口检查 `channel == NULL`）。 |
| 架构与可移植性 | 20 | 20 | 分层零耦合、`_O_BINARY`、`_Static_assert(ATOMIC_INT_LOCK_FREE == 2)`、`(const uint8_t *)reply` 去强转与 `README.md` 通用 `python` 命令全部到位。 |
| 测试证据真实与完备度 | 20 | 18 | `M7_fail_repro.log` 真实记录了修复前 `uart_cli_port.c`（SHA-256 `7BF5FB9A...`）在 `P0-1` 与 `P1-1` 上的断言失败（`exit=-1073740791`）；`M7.log`、`M2.log`、`M4.log`、`M6.log`、`A.log`（23 进程全绿）完整复测；客观扣 2 分：`tests/test_cli.c` 未对新增 `NULL` 判空补 1 条断言，且 B 版 `T01–T10` 板端复测与 `T13–T16` 仍客观处于 `UNVERIFIED_HW` 待实板验收。 |
| 工程可维护与答辩就绪度 | 10 | 9 | 代码精简克制、`docs/ACCEPTANCE_REPORT.md` 失败复盘与 `stm32/BUILD_STM32.md` 锁冲突说明结构清晰；保留 1 分待后续真实 STM32F407 上板日志补齐。 |

## 三、Round-1 缺陷关闭核查表

| 缺陷编号 | 复核结果 | 源码与证据核验点 |
| :--- | :--- | :--- |
| **P0-1** 非阻塞 FE/NE/PE 接收死锁 | **CLOSED** | `stm32/uart_cli_port.c:92–94`（`BUSY_RX` 路径清 `ErrorCode`）+ `59–63`（异常早退前原子置 `retry_rx = 1`）；`M7_fail_repro.log` 复现 `armed=0 busy_rx=0 error=4` → `M7.log` 复测 `armed=1 busy_rx=1 error=0`。 |
| **P1-1** TX 锁冲突误报与重挂饥饿 | **CLOSED** | `stm32/uart_cli_port.c:24–30`（区分 `HAL_BUSY` 不误置 `overflow`）+ `97–105, 109, 132`（`service_rx_retry` 在入口与每次 TX 返回后含失败路径即时重挂）；`M7_fail_repro.log` 复现 `armed=0 bytes=11` → `M7.log` 复测 `armed=1 pending_tx_check=0 bytes=53` 且 `test_uart_port.c:160–164` 验证 TX 失败前重挂。 |
| **P2-1** 高阶反例回归缺口 | **CLOSED** | `tests/test_line.c:17–27` 与 `tests/run_acceptance_pc.py:51–52`（`T09.3`/`T09.4`）已覆写并经 `M2.log`、`A.log`（23 进程）通过；`hal_stub` 与 `test_uart_port.c` 已补 `PE/NE/FE/ORE`、`USART_SR_ORE` 与 `HAL_LOCKED`。 |
| **P2-2** `ORE` 读 `DR` / 判空 / 去 `const` | **CLOSED** | `uart_cli_port.c:80–84, 38–40, 131`、`core/cli.c:144–146`、`core/device.h:18–20` 全部修改完毕，零警告编译通过。 |
| **P2-3** 失败复盘与 `README` 路径 | **CLOSED** | `docs/ACCEPTANCE_REPORT.md:41–59` 完整记录红→绿闭环；`stm32/BUILD_STM32.md:36–38` 补充锁冲突说明；`README.md:13, 27` 改用通用 `python` 并经 `A.log:28–33` 实测通过。 |

## 四、模拟 vs 实物诚实边界核查表

| 验收项目 | 当前证据 | 验证环境 | 最终状态 |
| :--- | :--- | :--- | :--- |
| A 版 `T01–T12`（含 T09.3/T09.4 与 50 组 100 行） | `evidence/sim/A.log`、`acceptance.json/md` | Windows GCC 16.2.0 + Python 3.14.3 原始字节流 | **PC PASS（23/23 进程）** |
| M6 SPSC 队列 + `rx_line` 集成 | `evidence/sim/M6.log` | Windows PC 顺序驱动单测 | **PC PASS** |
| M7 `uart_cli_port` 适配层桩测（含 P0-1/P1-1 红→绿闭环） | `evidence/sim/M7_fail_repro.log`、`M7.log` | Windows `tests/hal_stub` 软件注入 | **PC STUB PASS（诚实标注非实板）** |
| B 版 `T01–T10` 板端复测与 `T13–T16` | 无硬件日志 | 待 STM32F407 + 115200 8N1 实板验收 | **UNVERIFIED_HW（待实板）** |

## 五、给 Codex 的定向返工提示词

本轮结论为 **`APPROVED`**，无需返工。

## 六、进入 P02 前的答辩自检提示

上一轮留给你的 3 道硬核追问（`before_cr` 状态回退、`ring_buffer` `release/acquire` 与 `atomic_exchange`、`HAL_UART_Transmit_IT` 锁与栈悬空风险）仍有效，建议结合本轮刚完成的 `P0-1`（非阻塞 FE 死锁）和 `P1-1`（`huart->Lock` 冲突）复盘讲一遍——这 2 个真实红队缺陷比任何教材例子都更适合直接写进面试项目亮点。
