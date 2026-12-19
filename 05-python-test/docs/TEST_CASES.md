# P05 自动化用例与独立人工项

对应 [冻结规格](SPEC_LOCK.md) 和 ISO/IEC/IEEE 29119-4:2021 §5.2.3（边界值分析）、§5.2.8（状态转换）。默认虚拟运行收集 32 个节点，下表前 31 行的文件为 `tests/test_device.py`，末行为 `tests/test_manual_plug.py`。节点名与 `results.json` 的 cases 键逐字对应。行号含参数化函数定义。

所有执行的用例共用同一条连接。前后各执行一次 RESET → OK RESET 和 STATUS → OK LED=OFF INTERVAL=2000。表中 D 表示这一默认状态回复。数值成功经 GET INTERVAL 复读，非法值必须保持 2000。正文长度不计 LF 或紧邻 LF 的 CR。

|节点|行|输入或转换|观察点|
|---|---:|---|---|
|test_01_connect|12|打开连接并 GET LED|OK LED=OFF|
|test_02_status|16|STATUS|D|
|test_03_on_loop|20|ON 两次，GET LED|OFF → ON → ON|
|test_04_off_loop|26|ON 后 OFF 两次，GET LED|ON → OFF → OFF|
|test_05_toggle|33|TOGGLE 两次，每次读回|OFF → ON → OFF|
|test_06_interval[below]|47|SET INTERVAL 99|ERR RANGE|
|test_06_interval[lower]|47|100|OK INTERVAL=100|
|test_06_interval[upper]|47|60000|OK INTERVAL=60000|
|test_06_interval[above]|47|60001|ERR RANGE|
|test_06_interval[zeros]|47|000500|OK INTERVAL=500|
|test_06_interval[overflow]|47|连续 30 个 9|ERR RANGE|
|test_06_interval[minus]|47|-1|ERR ARG|
|test_06_interval[plus]|47|+100|ERR ARG|
|test_06_interval[decimal]|47|1.5|ERR ARG|
|test_06_interval[suffix]|47|123abc|ERR ARG|
|test_06_interval[hex]|47|0x100|ERR ARG|
|test_07_case|52|status / LED on|ERR CMD / ERR ARG|
|test_08_arity|57|LED、GET LED ON、SET INTERVAL、RESET NOW、STATUS ON|各 ERR ARG|
|test_09_silence|62|LF、三个空格加 LF、CRLF|各自在读窗内零字节，随后 STATUS 为 D|
|test_10_spaces_crlf|68|首尾空格、GET 与 LED 间三空格、CRLF|OK LED=OFF|
|test_11_length[63]|73|STATUS 补空格至 63，加 CRLF|D，再读 D|
|test_11_length[64]|73|STATUS 补空格至 64，加 CRLF|ERR LONG，再读 D|
|test_12_control[nul]|80|LED 与 ON 间 0x00|ERR CHAR，D|
|test_12_control[tab]|80|中间 0x09|ERR CHAR，D|
|test_12_control[cr]|80|中间孤立 0x0D|ERR CHAR，D|
|test_13_split|85|SET INTERVAL 1234 加 CRLF，在第 15 字节后分两次写|OK INTERVAL=1234，读回 1234|
|test_14_timeout|90|只丢 TOGGLE 回复，保留副作用|TIMEOUT，单次翻转，LF、flush_input、STATUS 读到 ON / 2000|
|test_15_reset|101|ON / 123 → RESET 两次|每次 OK RESET、D|
|test_16_dirty|109|ON / 555，主体不清场|写入成功，专用演练在此中断|
|test_17_isolation|116|STATUS，默认排序紧随脏用例|D，乱序也须成立|
|test_18_error_priority|120|64 字节含 NUL，再发 64 空格|两次 ERR LONG，D|
|test_manual_plug|8|manual_hw，人工拔线、请求、重连|TransportError，重开同一端口后 D|

默认虚拟运行在第 14 组局部启用一次丢包。专用 `--inject-timeout-on=TOGGLE` 跳过正常双翻转组，使整份记录仅有一次 TOGGLE。P01 子进程及串口跳过依赖虚拟注入的第 14 组。人工项仅在硬件模式显式加 `--manual-hw` 时运行。独立对照脚本复用前两个节点，不新增验收节点。
