# P01 · 可移植 C 命令行与 STM32 串口控制终端

A 版 Windows 原始字节验收 12/12 PASS，M6 在 PC 上通过。B 版为单 UART HAL 移植模板，**未实测（待硬件上板验收）**。仅保存 RAM 状态，无定时上报。课堂文件已备份于 [legacy](legacy/)，根目录 main.c 和 notes.md 保持原样。不要用旧课堂单文件任务覆盖 cli.exe。

## PC 构建与验收

直接运行以下 PowerShell 命令。需要 MinGW-w64 GCC 和 Python 3.10+（实测 Python 3.14.3），无 pip 依赖。已有 evidence/sim 目录，首次从无证据的副本构建时先创建该目录。每个 gcc 命令须成功后再运行相应程序。以下按复现用途汇总，实际分阶段顺序以日志为准。

~~~powershell
# 在 01-c-cli 目录下执行
# 若 gcc 未在 PATH 中，请先将 MinGW-w64 bin 目录加入 PATH
gcc --version
python --version
gcc -std=c17 -Wall -Wextra -Wpedantic -Werror -g -O0 legacy/main.c -o evidence/sim/lesson.exe
.\evidence\sim\lesson.exe
gcc -std=c17 -Wall -Wextra -Wpedantic -Werror -g -O0 core/line.c tests/test_line.c -o evidence/sim/test_line.exe
.\evidence\sim\test_line.exe
gcc -std=c17 -Wall -Wextra -Wpedantic -Werror -g -O0 core/line.c core/cli.c pc/device_pc.c pc/main_pc.c -o cli.exe
gcc -std=c17 -Wall -Wextra -Wpedantic -Werror -g -O0 core/cli.c tests/test_cli.c -o evidence/sim/test_cli.exe
.\evidence\sim\test_cli.exe
gcc -std=c17 -Wall -Wextra -Wpedantic -Werror -g -O0 stm32/ring_buffer.c tests/test_ring_buffer.c -o evidence/sim/test_ring_buffer.exe
.\evidence\sim\test_ring_buffer.exe
gcc -std=c17 -Wall -Wextra -Wpedantic -Werror -g -O0 core/line.c stm32/ring_buffer.c stm32/rx_line.c tests/test_rx_line.c -o evidence/sim/test_rx_line.exe
.\evidence\sim\test_rx_line.exe
gcc -std=c17 -Wall -Wextra -Wpedantic -Werror -g -O0 -Itests/hal_stub core/line.c core/cli.c stm32/ring_buffer.c stm32/rx_line.c stm32/uart_cli_port.c tests/test_uart_port.c -o evidence/sim/test_uart_port.exe
.\evidence\sim\test_uart_port.exe
python tests/run_acceptance_pc.py
~~~

交互使用 `.\cli.exe`，逐行输入 STATUS、LED ON、SET INTERVAL 500、GET INTERVAL、RESET、EXIT。精确回复见 [协议](docs/PROTOCOL.md)，实测与证据见 [验收报告](docs/ACCEPTANCE_REPORT.md)。板端配置见 [BUILD_STM32](stm32/BUILD_STM32.md)。

## 实现与标准依据

- `core/line.c` 的五态机在判定 CRLF 前保留 CR，正文最多写下标 62，提交时在下标 0–63 写终止符。按 SEI CERT STR31-C / STR32-C 管理空间和终止。窗口内输入用二进制模式，EOF 不提交。
- `core/cli.c` 先验证全串数字，再用 `val > (UINT32_MAX - d) / 10u` 防乘加回绕，对应 INT30-C / ERR34-C。固定 128 B 回复，统一检查 snprintf 返回值负数或不小于容量（ERR33-C / Rule 17.7）。格式化成功后才提交状态与回调。
- 按 MISRA C:2023 Dir 4.12、Rule 21.3 / 21.7 约束应用核心，显式堆分配 0 B。按冻结规范保留有界 snprintf，涉及 Rule 21.6 的标准 I/O 偏离，须由目标工程记录和评估。这里没有证明运行库内部零分配、完整 MISRA 合规或标准认证。
- `stm32/ring_buffer.c` 按单生产者/单消费者约束实现。ISR 在载荷写完后 release 发布 head，主循环 acquire 读 head 后取数据，再 release 发布 tail。ISR acquire 读 tail 后才可复用槽位。每表达式只读一次同一原子对象（CON40-C），主循环用 acq_rel exchange 取走溢出标志。要求 ATOMIC_INT_LOCK_FREE == 2。Armv7-M DDI 0403E 为架构背景，volatile 仅用于硬件寄存器等访问。
- 参考 [ADR](docs/ADR_ACADEMIC.md) 与 [BibTeX](docs/refs.bib) 中 Lamport 1983、Giacomoni 等 2008、Eide 与 Regehr 2008（DOI 10.1145/1450058.1450093）及 Shi 等 2023。沿用脚手架“仅摘要核实”的范围，未重新核定各条目版本与全文。具体 ORE 顺序见 [ST RM0090 USART Overrun error](https://www.st.com/resource/en/reference_manual/rm0090-stm32f407-advanced-armbased-32bit-mcus-stmicroelectronics.pdf#page=978)。
