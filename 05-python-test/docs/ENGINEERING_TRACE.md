# P05 工程链路与原始记录索引

target_mode: SIMULATED

UNVERIFIED_HW，未实测（待硬件上板验收）。当前记录来自 Windows 主机、Python 3.14.3、pytest 9.1.0、pyserial 3.5。项目声明 Python ≥3.10，此次没有执行其他解释器版本。所有路径以 P05 根目录为基准。独立审核另行进行。

## M1 · 层间接口与源码位置

|边界|实现与行号|责任|
|---|---|---|
|传输|[base.py](../src/autotest/transport/base.py#L16) 16–35，[physical.py](../src/autotest/transport/physical.py#L10) 10–46、49–125|五个抽象操作，串口 read_until(LF) 与二进制子进程。读线程将字节和 EOF 通知放入队列，主线程按剩余时间限读。|
|模拟端|[virtual.py](../src/autotest/transport/virtual.py#L35) 35–54、55–91|分段缓冲至 LF，合法行应答、延后交付、执行后丢包、区间变异。模拟端与客户端解析独立。|
|协议|[protocol/__init__.py](../src/autotest/protocol/__init__.py#L17) 17–42、45–99、101–120|命令分类、完整帧语法、交互记录、超时恢复。正常返回交给测试比对，协议内无业务断言。|
|测试|[conftest.py](../tests/conftest.py#L21) 21–54，[test_device.py](../tests/test_device.py#L7) 7–123，[人工项](../tests/test_manual_plug.py#L7) 7–20|共享连接，按例复位，业务期望与断言。只操作客户端及传输抽象。|
|压测|[stress.py](../src/autotest/stress.py#L8) 8–15、18–50|独立 STATUS 循环、分类与双分布。|
|报告|[report/__init__.py](../src/autotest/report/__init__.py#L6) 6–48、51–61|只序列化结果与交互，给 JSONL 添加连续 seq、目标模式。|
|装配|[__main__.py](../src/autotest/__main__.py#L16) 16–53、56–107、110–154|pytest 阶段与例外、模式和归档选择、执行与进程退出码。|

P01 主机端用现有 `../01-c-cli/cli.exe`，SHA-256 为 `1F8623F34EB08B7431ACF0B7E0279A7DB651CDD696854AD3390D03C21C47A253`。本次未重编该文件。[二进制管道记录](../evidence/sim/p01_cli/trace.jsonl) 覆盖原始控制码、分段、CRLF 和行长。虚拟模型覆盖 P05 指定的命令子集，未实现 P01 的 HELP、VERSION、EXIT 或 MCU 接收环溢出。

## M2 · 状态转换与恢复

设备状态为 (LED, interval)，初始 D = (OFF, 2000)。STATUS / GET 为 Safe 自环。ON、OFF、SET 和 RESET 为 Idempotent，写绝对值或回到 D，重复执行保持终态。TOGGLE 为 Non-idempotent，两次执行会还原。无效输入不改变状态。合法空行保持静默，读窗内零字节才算符合预期。部分帧缺 LF 保留已收字节并记超时。

客户端按“发送 → 等待 LF → 解析 → 交给测试”运行。超时切换为“同步 LF → 清输入 → 一次 STATUS → 上抛原超时”，对账结果在异常的 recovered 字段中。探针直接调用底层交换，失败时保留异常原因，不递归恢复。只有丢包测试显式期望超时，其他命令超时即使恢复也仍计失败。单主独占、无事务号，极晚到达的同形 STATUS 仍可能无法区分，探针不能证明外部物理 LED 的亮灭。

[专用超时轨迹](../evidence/sim/timeout_toggle/trace.jsonl#L159) 中 #158 为 D，#159 唯一一次 TX `4c454420544f47474c450a`，无 RX，212.0354 ms，TIMEOUT。#160 发 `0a`，#161 flush_input，#162 发 `5354415455530a`，收到 `OK LED=ON INTERVAL=2000\n`。#163–164 恢复 D。此处 0.2 s 是等待预算，主机调度可能使观测时长略高。默认全量中另有正常双向翻转，单发证明取专用档案。

[脏状态演练](../evidence/sim/dirty_failure/trace.jsonl#L185) #185–186 写 ON / 555 后故意中断。#187–188 执行 teardown RESET 与核验，#189–190 下一例再执行 setup RESET 与核验，#191 正文读到 D。对应 [结果](../evidence/sim/dirty_failure/results.json) 把人为中断记为 HARNESS。种子 1–5 产生五种顺序，155 次自动化执行中观察到 0 次失败，观察比例 0/155。未把人工跳过纳入分母。

[errors.py](../src/autotest/errors.py#L20) 20–30 区分 TransportError → INFRA、DeviceTimeoutError → TIMEOUT、ProtocolError → PROTOCOL、AssertionError → SUT_LOGIC、FixtureSetupError → FLAKY。前后置失败在用例层记 FLAKY，底层故障仍可在原始事件中查看。未知脚本错误单列 HARNESS。端口打不开时保存运行级 INFRA，无有效连接不编造 1000 条样本。

## M3 · 单调计时与分母

每轮回归后连续发送 1000 个 STATUS。单样本使用协议层 perf_counter 差值，从写入前到收帧解析结束或失败，毫秒保留六位小数。UTC 时间戳仅用于定位。每个 stress-NNNN 只计 action=request，按调用前的事件索引取时长。恢复事件留在原始记录，消耗包含于 duration_s，不叠入原请求的 RTT 或样本数。完整但状态错误归入 proto_fail 并保留 SUT_LOGIC。failure_rate 含全部非成功，timeout_rate 单算超时。

对升序序列 x₁…xₙ，nearest-rank 取 x⌈pn⌉，无插值。1000 个样本的 P50、P95、P99 分别取第 500、950、990 个。R99/50 = P99 ÷ P50。空集各值为 null，P50 为零时比值为 null。成功集只含 ok，全集保留所有尝试。

|归档|ok + proto_fail + timeout + transport_err|集合|Min ms|P50|P95|P99|Max|R99/50|
|---|---|---|---:|---:|---:|---:|---:|---:|
|sim|1000 + 0 + 0 + 0|两者|0.0020|0.0024|0.0033|0.0047|0.0206|1.9583|
|p01_cli|1000 + 0 + 0 + 0|两者|0.0572|0.1200|0.2713|0.3661|0.5769|3.0508|
|delay_5ms|1000 + 0 + 0 + 0|两者|5.7251|11.2620|19.0339|22.4432|24.2734|1.9928|
|mixed|996 + 2 + 1 + 1|成功 996|0.0022|0.0025|0.0035|0.0102|0.0519|4.0800|
|mixed|996 + 2 + 1 + 1|全部 1000|0.0022|0.0025|0.0036|0.0102|25.2128|4.0800|

注入 5 ms 设定的是虚拟回复最早可交付时间，实际等待受宿主调度影响。独立 [混合对照](../checks/mixed.py#L15) 先让首次 RESET 返回 ERR CMD，验证 FLAKY 与下一例成功，再在第 101、301、501、701 次分别注入坏帧、无响应、传输异常、合法帧错误状态。失败率 0.4%，超时率 0.1%。[重算脚本](../checks/replay.py#L8) 对每份 trace 按整数秩重算两组统计，并核对逐条字节、夹具和超时动作。[实际输出](../evidence/sim/replay.log) 每行依次为目录、事件条数、ok、proto_fail、timeout、transport_err、分位数比对结果。

首次混合演练中，夹具初始化失败后的清理提前完成，原报告错误地指向清理结束的 #3。报告关联逻辑改为匹配用例、执行阶段与异常类别。重新执行混合对照后，[结果](../evidence/sim/mixed/results.json) 指向 [#1 的 ERR CMD](../evidence/sim/mixed/trace.jsonl#L1)，脚本额外断言 seq == 1。默认回归和 mixed 目录采用修正后的最后一次运行，其他独立场景保留当时的原始记录。

## M4 · 缺陷与证据边界

[上界故障复盘](DEFECT_POSTMORTEM.md) 包含注入、失败、移除变异和回读。每轮 results.json、trace.jsonl 与 report.md 同目录保存。统计表与序号对应本次快照，重复运行会更新对应目录。模拟结果不包含 USB-UART、电气、固件中断、时钟误差、拔插或 MCU 内部执行时间。实板待办由 [硬件清单](../evidence/hw/UNVERIFIED_HW.md) 单列。
