# P01 规格冻结文档（SPEC_LOCK）

> **项目**：`01-c-cli`（可移植 C 命令行与 STM32 串口控制终端）  
> **状态**：开工前规格已冻结（所有实现与审计必须逐字遵守，禁止擅自修改回复文本或错误优先级）

---

## 1. 开工前 4 项拍板工程决策（源自 `01.md` 第 3 节）

1. **输入通道统一采用「逐字节状态机 `line_feed(uint8_t byte)`」**
   - 严禁 PC 版用 `fgets()` 而板端用逐字节接收。
   - 统一从 `stdin` 使用 `fgetc()`（或 `fread` 缓冲后逐字节喂给 `line_feed`）与板端从环形队列 `ring_pop()` 逐字节喂给 `line_feed`，原生、100% 一致地捕获嵌入 `NUL (0x00)`、孤立 `CR`、63/64 字节精确截断以及 `CRLF` 组合。
2. **明确 SPSC 环形缓冲区并发同步契约**
   - 单核 Cortex-M4 上，ISR 仅写 `head`，主循环仅写 `tail`。仅靠 `volatile` 无法阻止编译器/CPU 乱序（例如先更新 `head` 后写入 `buf[head]`）。
   - 必须在写入数据与更新 `head` 之间、读取数据与更新 `tail` 之间显式插入内存屏障（C11 `<stdatomic.h>` `memory_order_release`/`memory_order_acquire` 或 CMSIS `__DMB()`），并在 `RX_OVERFLOW` 恢复期间采用原子标志位清零同步（如 `atomic_exchange`），防止丢事件或死锁。
3. **锁定回复缓冲区与错误优先级契约**
   - `cli_execute` 输出缓冲固定为 **128 字节**（足够容纳最长的 `OK HELP VERSION STATUS LED GET SET RESET\n`），且严格检查 `snprintf` 返回值（`< 0 || (size_t)n >= out_cap`）防止截断静默通过。
   - 同一坏行同时触发多类异常时，严格执行 **`ERR RX_OVERFLOW` > `ERR LONG` > `ERR CHAR` > `ERR CMD` / `ERR ARG` / `ERR RANGE`** 的单一错误回报原则，且在看到下一个 `LF (0x0A)` 前保持丢弃态。
4. **明确 PC 版 EOF 残行与 Windows 控制台换行处理**
   - Windows 下 `stdin` 默认文本模式会自动把 `\r\n` 转成 `\n` 并在 `0x1A (Ctrl+Z)` 提前触发 EOF。
   - PC 端入口必须调用 `_setmode(_fileno(stdin), _O_BINARY)`，确保原始字节测试 `T08`/`T10`（含 `NUL`、`CR`、原始字节）100% 真实有效；EOF 时若存在无换行残行则静默丢弃并正常退出。

---

## 2. 协议、字符集与行边界硬性规格

- **串口参数（STM32F407 B 版）**：`115200 8N1`，无硬件流控。
- **字符集**：仅接受可打印 ASCII（`0x20–0x7E`），命令严格区分大小写。
- **行边界**：
  - 接受 `LF (\n)` 与 `CRLF (\r\n)`，一组 `CRLF` 只触发 1 条命令；孤立 `CR`（`\r` 后不跟 `\n`）属非法字符，返回 `ERR CHAR`。
  - 制表符 `\t`、`NUL (\0)` 及其他控制/非 ASCII 字节均返回 `ERR CHAR`。
  - 每行正文上限严格为 **63 字节**（含首尾及词间原始空格，不含 `LF` 或紧邻 `LF` 的末尾 `CR`；缓冲 `64` 字节含 `\0`）。**必须先判长度再分词/判空行**（64 字节全空格行返回 `ERR LONG`）。
  - 首尾普通空格忽略，连续普通空格合并为单个分隔符；空行和全普通空格的合法长度行静默忽略，无输出。
  - 无启动横幅、无提示符、无回显、调试日志禁止混入 `stdout`/UART 协议流。
- **初始状态（仅存 RAM）**：`LED=OFF`，`INTERVAL=2000`。
- **错误保护**：任何错误必须保持原设备状态不变；同一坏行只报一次错误，丢弃至下一个 `LF` 后恢复同步。

---

## 3. 命令清单（11 种形式，逐字锁定）

| # | 输入命令 | 期望回复 | 约束说明 |
| :--- | :--- | :--- | :--- |
| 1 | `HELP` | `OK HELP VERSION STATUS LED GET SET RESET` | 无参 |
| 2 | `VERSION` | `OK VERSION 1.0.0` | 无参 |
| 3 | `STATUS` | `OK LED=<ON\|OFF> INTERVAL=<n>` | 无参 |
| 4 | `LED ON` | `OK LED=ON` | 同步驱动平台 LED 回调 |
| 5 | `LED OFF` | `OK LED=OFF` | 同步驱动平台 LED 回调 |
| 6 | `LED TOGGLE` | `OK LED=<ON\|OFF>` | 翻转逻辑状态并输出新态 |
| 7 | `GET LED` | `OK LED=<ON\|OFF>` | 查询 LED |
| 8 | `GET INTERVAL` | `OK INTERVAL=<n>` | 查询周期 |
| 9 | `SET INTERVAL <n>` | `OK INTERVAL=<n>` | 纯十进制 `100..60000`，允许前导零（输出去前导零）；符号/小数/十六进制/尾随杂字符报 `ERR ARG`；纯数字越界或溢出报 `ERR RANGE` |
| 10 | `RESET` | `OK RESET` | 恢复 `LED=OFF`、`INTERVAL=2000`，不重启 MCU |
| 11 | `EXIT` | PC：`OK BYE`（退出码 0）；STM32：`ERR CMD` | 平台差异明确锁定 |

---

## 4. 编译、内存与队列硬约束

- **编译选项**：`gcc -std=c17 -Wall -Wextra -Wpedantic -Werror -g -O0` 零警告。
- **禁用原语**：核心层 `core/` 严禁 `atoi`/`sscanf`/`fgets`/`malloc`/`free`/`printf`。
- **SPSC 环形队列**：固定 `128` 字节数组，预留 1 格，有效容量严格 `127` 字节。
