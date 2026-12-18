# P01 验收记录

Windows MinGW-w64 GCC 16.2.0、Python 3.14.3。A 版 12/12 PASS，23 个独立进程退出码均为 0，stderr 为空。逐次原始输入、预期与实际输出详见 [Markdown](../evidence/sim/acceptance.md) 和 [十六进制 JSON](../evidence/sim/acceptance.json)。每个编号的子用例均从默认状态开始。

|编号|输入或动作|预期与实际结果|状态|
|---|---|---|---|
|T01|HELP、VERSION、STATUS|3 行精确匹配，版本 1.0.0，初始 OFF / 2000|PASS|
|T02|ON 两次、GET LED、OFF 两次|ON × 3，OFF × 2|PASS|
|T03|TOGGLE 两次、STATUS|ON → OFF，周期 2000|PASS|
|T04|100、60000、000500、查询及 RESET 交叉验证|读回 500，复位后 OFF / 2000|PASS|
|T05|99、60001、30 个 9，另测 0 和溢出值|均 ERR RANGE，周期仍为 2000|PASS|
|T06|符号、小数、杂字符、十六进制、超大数带字母|均 ERR ARG，保留原状态|PASS|
|T07|小写命令、缺参、多参、错误子命令|未知命令 ERR CMD，其余 ERR ARG|PASS|
|T08|空行、空格、混合 LF 和 CRLF|仅一次 OK LED=ON|PASS|
|T09|63/64 字节、全空格、63 字节后接 CR 和 A、第 5 字节 Tab 的 70 字节行、长行恢复|63 正常，超长各一次 ERR LONG，后续 STATUS 正常|PASS|
|T10|NUL、Tab、孤立 CR、0x1A、DEL、高位字节|每条坏行一次 ERR CHAR，LED 仍 OFF|PASS|
|T11|EXIT、EOF 残行及退出后追加输入|OK BYE 后停止，残行静默，4 次退出码均为 0|PASS|
|T12|连续 50 组 TOGGLE + GET LED|逐字节匹配 100 行，最终 OFF|PASS|
|T13|板端分段 LED ON、连续两次 STATUS、EXIT|待验换行才执行、两次状态、ERR CMD 后继续通信|UNVERIFIED_HW|
|T14|实物 LED 开关、翻转、设 500、RESET|待验灯态与查询一致，复位灭灯、周期 2000|UNVERIFIED_HW|
|T15|暂停消费至溢出，恢复后发同步 LF，再发 STATUS|待验不执行残行，仅一次 ERR RX_OVERFLOW 后恢复|UNVERIFIED_HW|
|T16|板端一问一答 50 组翻转与查询|待验 100 行顺序和值，最终 OFF，记录工具、时间、失败数|UNVERIFIED_HW|

B 版 T01–T10 的板端复测及 T13–T16 全部 **UNVERIFIED_HW，未实测（待硬件上板验收）**。没有 ARM 固件构建、下载、实物或串口证据。PC 替身测试只注入软件分支，无法证明真实寄存器副作用、中断时序或电气行为。

## 证据索引

|日志（evidence/sim/）|覆盖范围|
|---|---|
|M1.log|备份与脚手架哈希、工具版本、课堂程序构建与运行|
|M2.log|CRLF、孤立 CR、错误优先级和重新同步|
|M3.log|多文件构建和正常会话原始字节断言|
|M4.log|输出容量边界、回调与状态保护、数字溢出和禁用 EXIT|
|M5.log|重新构建与 NUL、Ctrl+Z、超长、格式优先级管道测试|
|M6.log|独立队列及队列与行解析集成测试|
|A.log|PC 再构建与 T01–T12 逐进程结果|
|M7.log|主机 HAL 替身构建与运行记录，具体结果以该日志为准|

M6 PC PASS。空读不修改接收值，127 字节可写，第 128 字节拒绝。读 64 写 64 后读回 64..190。溢出原子标志消费、清积压、新事件及 65536 对写读通过。另测分段 CRLF、连续命令、旧 LF 丢弃、同步后 STATUS 恢复。采用顺序驱动，未测真实抢占。

## 失败案例复盘（Round-1 红队缺陷闭环）

以下均为 PC HAL 替身注入，硬件仍为 UNVERIFIED_HW，未实测（待硬件上板验收）。复现时只改测试替身及其用例，原 uart_cli_port.c 的 SHA-256 为 `7BF5FB9A92E4C5FDA22E166378994529494DA8F2421DB0599BD5E7AB719153F6`。在项目根目录执行以下命令，每项独立运行。使用修复后的源码执行同组命令可复测。

~~~powershell
gcc -std=c17 -Wall -Wextra -Wpedantic -Werror -g -O0 -Itests/hal_stub core/line.c core/cli.c stm32/ring_buffer.c stm32/rx_line.c stm32/uart_cli_port.c tests/test_uart_port.c -o evidence/sim/test_uart_port.exe
.\evidence\sim\test_uart_port.exe P0-1
.\evidence\sim\test_uart_port.exe P1-1
~~~

[原始失败记录](../evidence/sim/M7_fail_repro.log) 中编译退出码为 0，两项断言各以 -1073740791 退出。[修复后记录](../evidence/sim/M7.log) 中两项独立复测及完整适配层测试均退出 0。

### P0-1 非阻塞 FE 后接收停止

注入 FE 时保留 BUSY_RX，随后让一个有效字节完成接收并轮询。原输出为 `armed=0 busy_rx=0 error=4`。错误回调保留了旧 FE，下一次完成回调因 ErrorCode 非零提前返回，且没有安排重试。修复位置为 stm32/uart_cli_port.c 的 HAL_UART_ErrorCallback 与 HAL_UART_RxCpltCallback。保留接收时清除已处理的非阻塞错误，异常提前返回前原子置位 retry_rx。复测得到 `armed=1 busy_rx=1 error=0`。发送 `\nSTATUS\n` 后精确收到 `ERR RX_OVERFLOW\nOK LED=OFF INTERVAL=2000\n`。

### P1-1 TX 锁冲突误清队列

排队 GET LED、GET INTERVAL、STATUS，在首条 TX 持锁期间注入字符 S，令重挂返回 HAL_BUSY。原逻辑将临时忙判为溢出，只在轮询入口重试。原输出为 `conflicts=1 armed=0 pending_tx_check=1 bytes=11`。修改 arm_rx 区分 HAL_BUSY 与其他错误，在轮询入口和每次发送返回后调用 service_rx_retry。复测得到 `conflicts=1 armed=1 pending_tx_check=0 bytes=53`，第二次 TX 前接收已恢复，三条回复均保留。再补入 TATUS 与 LF 得到正确状态回复。发送失败时也验证了返回 false 前完成接收重挂。
