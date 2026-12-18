# P01 学术背书与架构决策记录（ADR_ACADEMIC）

> 本表提炼自 `deepsearch_output/sections/P01.md`，完整 BibTeX 见 [refs.bib](refs.bib)。标注 `[仅摘要核实]` 的文献仅核实了官方摘要与元数据。

| 核心设计决策 | 权威标准条款 / 论文 DOI 背书 | 对应 P01 验收红线 |
| :--- | :--- | :--- |
| **SPSC 128B 无锁环形队列强制 C11 原子序或 `__DMB()`，禁用裸 `volatile`** | Lamport (1983, *ACM TOPLAS*, `10.1145/69624.357207`) `[仅摘要核实]`；Giacomoni et al. (2008, *ACM PPoPP*, `10.1145/1345206.1345215`) `[仅摘要核实]`；Eide & Regehr (2008, *ACM/IEEE EMSOFT*, `10.1145/1450058.1450093`) `[仅摘要核实]` 证实 13 款主流 C 编译器均存在 `volatile` 误编译；SEI CERT `CON40-C`；Armv7-M DDI 0403E。 | `stm32/ring_buffer.c` 128B 固定数组（有效 127B），`head` 仅 ISR 写、`tail` 仅主循环写，读写索引配 `memory_order_release`/`acquire`（或 `__DMB()`），溢出标志用原子 `exchange` 消费；`test_ring_buffer.c` 100% PASS。 |
| **PC 与 STM32 统一采用显式五态逐字节 FSM `line_feed()`，禁用 `fgets()`** | Shi et al. (2023, *USENIX Security*, `usenixsecurity23/presentation/shi-qingkai`) `[仅摘要核实]` 揭示隐式循环解析易藏匿边界漏洞；SEI CERT `STR31-C` / `STR32-C`（防 NUL 截断与缓冲越界）。 | `core/line.c` 显式维护 `NORMAL`/`PENDING_CR`/`DISCARD_*`，63B 上限（64B 含 `\0`），先判长度再判空行；PC 入口调用 `_setmode(_fileno(stdin), _O_BINARY)`；`T01–T12` 原始字节管道 100% PASS。 |
| **手写纯十进制前置溢出守卫解析 + 128B 固定回复缓冲，禁用 `atoi`/`sscanf`/`malloc`** | Song et al. (2024, *IEEE Access*, `10.1109/ACCESS.2024.3479971`) `[仅摘要核实]` 审计 16 个 RTOS 检出 ~69 处/KLOC MISRA 违规；Lipp et al. (2022, *ACM ISSTA*, `10.1145/3533767.3534380`) `[仅摘要核实]` 证实静态分析漏报 47%–80% 真实漏洞（含 CWE-190 整数溢出传播）；MISRA C:2023 Dir 4.12 / Rule 21.3 / 21.7 / 17.7 / 21.6 `[仅摘要核实]`；CERT `INT30-C` / `ERR33-C` / `ERR34-C`。 | `-std=c17 -Wall -Wextra -Wpedantic -Werror` 零警告；`000...500`→`OK INTERVAL=500`，30 个 `9`→`ERR RANGE`，`+100`/`-1`/`0x100`/`100abc`→`ERR ARG`；`snprintf` 双界检查 `< 0 \|\| >= out_cap`；错误不改原状态。 |
| **STM32 USART `ORE` 双步读清与溢出重同步** | ST RM0090 (Rev. 23, 2026) 规定清除 `USART_SR.ORE` 须顺序执行“先读 `SR` 再读 `DR`”；Armv7-M DDI 0403E。 | `HAL_UART_ErrorCallback` 显式处理 `ORE`、置溢出标志并重启 `HAL_UART_Receive_IT`；触发 `ERR RX_OVERFLOW` 后新行 `STATUS\n` 可无损恢复（B 版 `T13–T16` 诚实标 `UNVERIFIED_HW`）。 |
