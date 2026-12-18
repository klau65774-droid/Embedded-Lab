# P01 1.0.0 线协议

PC 二进制 stdin/stdout，F407 为 115200 8N1 无流控。两端共用 core。输入只允许 0x20–0x7E，区分大小写，以 LF 或 CRLF 结束。输出一律 LF，无启动信息、提示符、回显或诊断。PC EOF 丢弃任何残行。每次启动 OFF / 2000 ms，仅 RAM。

按原始正文计数，包含所有空格，排除 LF 与紧靠 LF 的一个 CR。最多 63 字节。先检查长度，再折叠连续普通空格、忽略首尾普通空格。空行、合法全空格行无输出。

|输入|回复正文|
|---|---|
|HELP|OK HELP VERSION STATUS LED GET SET RESET|
|VERSION|OK VERSION 1.0.0|
|STATUS|OK LED=&lt;ON或OFF&gt; INTERVAL=&lt;n&gt;|
|LED ON|OK LED=ON|
|LED OFF|OK LED=OFF|
|LED TOGGLE|OK LED=&lt;翻转后的 ON 或 OFF&gt;|
|GET LED|OK LED=&lt;ON或OFF&gt;|
|GET INTERVAL|OK INTERVAL=&lt;n&gt;|
|SET INTERVAL &lt;n&gt;|OK INTERVAL=&lt;n&gt;|
|RESET|OK RESET|
|EXIT|PC 返回 OK BYE 并以 0 退出，板端返回 ERR CMD 继续运行|

尖括号内为占位说明。n 只允许十进制数字，100–60000 含端点，允许前导零，回复无前导零。RESET 恢复默认值，不重启 MCU。STATUS 反映逻辑命令状态。

每条坏行仅一次错误，状态不变，按以下优先级判定。

1. ERR RX_OVERFLOW。队满或接收失步后丢弃不可信积压，直到重新收到 LF 才报错，连续失步在同步前合并。恢复消费后发送独立 LF，收到错误再发送下一条命令。
2. ERR LONG。正文超过 63 字节，包括 64 个空格。
3. ERR CHAR。孤立 CR、Tab、NUL、DEL、其他控制或非 ASCII 字节。
4. ERR CMD。未知首词，包括板端 EXIT。
5. ERR ARG。参数个数、子命令或数字格式不合法，包括带正负号、小数点、0x 或尾随杂字符。
6. ERR RANGE。纯数字超范围或累乘将溢出。
