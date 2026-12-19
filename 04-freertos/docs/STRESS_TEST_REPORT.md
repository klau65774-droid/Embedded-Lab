# [SIM] 压力实验与构建记录

**UNVERIFIED_HW，未实测（待硬件上板验收）**。所有 ms 均为虚拟时钟，所有栈值均为主机探针代理值。

## 第一轮返工 · 先红后绿

在业务代码修改前运行 `python tests/round1_probe.py red`，保留 [修前原始日志](../evidence/sim/p04_fail_repro.log)。该命令独占创建文件，不能覆盖基线。在修后工作树完成 M2、M3 重建后运行 `python tests/round1_probe.py`，见 [修后原始日志](../evidence/sim/p04_fixed_repro.log)。两次探针均在四种配置下编译运行。

| 观测 | 修前 | 修后 |
|---|---|---|
| 11 ms 注入 PING | 回包 20 ms，RTT 9 ms，wake_yields=0 | 回包 11 ms，RTT 0 ms，wake_yields=5 |
| TELE 快照读锁超时 | ERR，snapshot_miss=0 | ERR，snapshot_miss=1 |
| 首任务字段仅剩 5 字节 | cap=197，NUL 与哨兵完好 | cap=196，NUL 与哨兵完好 |
| 第二次 snprintf 返回负值 | 仍执行共 6 次 | 第 2 次终止 |
| M2 和 M3 共 8 个 monitor 的导入表 | 8 个依赖 libwinpthread-1.dll | 0 个依赖，保留 Windows 系统库 |

cap 由真实状态前缀长度决定，RTT 数字宽度改变了前缀长度。截断实验没有观察到越界。PE 导入表由 objdump -p 读取。Windows monitor 目标使用 -static。执行 `./tests/standalone.ps1`，将当前进程 PATH 限制为 Windows 系统目录，8 个程序分别运行 E5，退出码全部为 0，随后恢复 PATH。见 [PowerShell 记录](../evidence/sim/p04_standalone.log)。

## 构建与证据

项目根目录运行 `python tests/run.py 1`、`python tests/run.py 2`、`python tests/run.py 3`。GCC 16.2.0，C17，`-Wall -Wextra -Wpedantic -Werror`。U 代表附加 `-fsanitize=undefined -fsanitize-trap=undefined`。每个 M3 配置执行核心、行为桩、稳态、联合背压与隔离、锁超时及四个冻结进程，共 9 个进程，四组共 36 次退出码为 0。

| 构建 | M1 核心 | M2 加任务 | M3 全量 |
|---|---|---|---|
| -g -O0 | [日志](../evidence/sim/M1_O0_3.log) | [日志](../evidence/sim/M2_O0_3.log) | [日志](../evidence/sim/M3_O0_5.log) |
| -O2 | [日志](../evidence/sim/M1_O2_3.log) | [日志](../evidence/sim/M2_O2_3.log) | [日志](../evidence/sim/M3_O2_3.log) |
| -g -O0 U | [日志](../evidence/sim/M1_O0_ubsan_3.log) | [日志](../evidence/sim/M2_O0_ubsan_3.log) | [日志](../evidence/sim/M3_O0_ubsan_3.log) |
| -O2 U | [日志](../evidence/sim/M1_O2_ubsan_3.log) | [日志](../evidence/sim/M2_O2_ubsan_3.log) | [日志](../evidence/sim/M3_O2_ubsan_3.log) |

保留[早期稳态探针失败](../evidence/sim/M3_O0.log)及[本轮测试打印语句转义编译失败](../evidence/sim/M3_O0_4.log)。修正打印语句后重新执行全量实验。历史日志行号对应当时版本。

`python tests/arm.py` 使用 Arm Compiler 6.19、CubeF4 V1.26.2、FreeRTOS V10.3.1 和 CMSIS，编译三个 Cortex-M4F 硬浮点对象，[目标构建记录](../evidence/sim/ARM_3.log) 中 SDK 前缀替换为 `$CUBE_F4`。没有链接内核、运行板级固件或采集硬件数据。

## E1 · 稳态

0 到 10000 ms 含首尾样本，周期 50 ms，201 条全部写入，间隔最小/最大 50/50 ms，抖动 0/0 ms，Raw/Store 峰值 1/1。无原始丢失、满丢、快照或发送失败。此时尚无有效 RTT 窗口，STATUS 中的初始零值不用于比较。

| 任务 | O0 Words/Bytes | O2 Words/Bytes | O0 U Words/Bytes | O2 U Words/Bytes |
|---|---:|---:|---:|---:|
| Watchdog | 712/2848 | 720/2880 | 713/2852 | 720/2880 |
| Sample | 692/2768 | 696/2784 | 693/2772 | 692/2768 |
| Comm | 1452/5808 | 1456/5824 | 1453/5812 | 1436/5744 |
| Process | 672/2688 | 672/2688 | 673/2692 | 668/2672 |
| Store | 704/2816 | 712/2848 | 705/2820 | 712/2848 |

主机探针按任务预算减去已观察调用深度折算 Words。目标代码读取 `uxTaskGetStackHighWaterMark`，剩余 Bytes = Words × 4。真板需再测全部任务余量是否超过 25%。

## E2 · 慢写、恢复、停产与排空

20 ms 采样，主动使第 42 次写失败一次。3001 ms 发送 `SLOW_STORE 300`，8001 ms 发 `SLOW_STORE 0`，8041 ms 发 `STOP_PROD`。本场景在 LF 到达时处理，表中为测试读取统计的时刻。已开始的 300 ms 写不被取消。

| 观测 ms | 阶段 | submitted | write_ok | write_fail | dropped_full | in_queue_now | Raw/Store |
|---:|---|---:|---:|---:|---:|---:|---:|
| 2688 | 正常 | 135 | 134 | 1 | 0 | 0 | 0/0 |
| 6178 | 积压 | 309 | 160 | 1 | 139 | 9 | 0/8 |
| 8011 | 恢复指令生效 | 401 | 166 | 1 | 225 | 9 | 0/8 |
| 8051 | 停产 | 403 | 166 | 1 | 227 | 9 | 0/8 |
| 10000 | 排空 | 403 | 175 | 1 | 227 | 0 | 0/0 |

共尝试 176 次写入，Raw 丢失 0，峰值 1/8。最终 **403 = 175 + 1 + 227**，误差 0。满载时 8 条排队加 1 条在途。TELE 返回 seq=351、filtered=242、alarm=0，存储完成序号仅 213。RAM 末 64 条按序回读，有 16 处间隙，末条 393。间隙处数不等于丢弃条数。

## E3 · 通信隔离

到达时间取 LF 的 ISR 事件时间，终点为 TX 复制成功。按处理时物理 Store 深度是否至少 4 分类，各自保存最近 128 次成功响应。沿用 21 ms 间隔，每段 128 个 PING。修前 10 ms 周期轮询，两段 P95 均为 10 ms（[旧日志](../evidence/sim/M3_O0_3.log)）。修后每段各有 640 次真唤醒，128 个回包均落在 0 ms 桶。独立直方图复算第 ceil(0.95×128)=122 项，正常和积压 P95 均为 0 ms，差 0 ms。此处 0 表示在同一虚拟 tick 内完成，逐条核对 PONG 与时间戳。背压期间采样间隔 20/20 ms。未计 UART 线速、主机墙钟和实际 ISR 开销。

## E4 · 四次独立故障

999 ms 冻结一个线程，第一窗已经报到，1000 ms 仍正常刷新。2000 ms 为首个缺失窗末，3000 ms 再拒喂。每次都检查寄存器替身没有新刷新。

| 缺失任务 | 位图 | 首个缺失窗口起累计刷新 / 拒喂 |
|---|---|---|
| Task_Store | 0x01 | 0 / 2 |
| Task_Process | 0x02 | 0 / 2 |
| Task_Comm | 0x04 | 0 / 2 |
| Task_Sample | 0x08 | 0 / 2 |

## E5 · 行为桩端到端

五个真实任务入口分别运行。默认采样 2000 ms，三条写入，前四窗等待 4 次并刷新 4 次。191 次 ISR 投递尝试，191 次 yield 调用中 52 次为真，16 次 Mutex 获取、2 次优先级提升。Process 持快照锁时注入 TELE 验证抢占，另在空闲时注入双命令，11 ms 同 tick 完成两次回复。另测 RX 溢出残帧拒绝、非法慢写、启动状态忙超时、malloc 钩子触发后禁喂、栈溢出钩子关中断停机。主机以 longjmp 捕获停机。没有在 PC 触发真实 MCU 栈溢出或复位。

## 受控锁超时

单独执行 `./build/monitor_M3_O2.exe locks`。外部持有者跨过 2 tick 截止时间，模拟内核按实际等待路径超时。四种配置均执行下列断言。

| 操作 | 观测 |
|---|---|
| TELE 读快照锁 | 1 ms 发出，2 ms 尚未回复，3 ms 返回 ERR，snapshot_miss=1 |
| TX 锁超时 | 无成功回包，tx_lost=1 |
| tx_copy 返回 false | 无成功回包，tx_lost=2 |
| SPI 锁超时 | 21 ms 尚在途，22 ms 记 write_fail=1，未调用存储回调 |
| Process 写快照锁超时 | snapshot_miss=2，存储分支照常执行 |
| STOP_PROD 后排空 | submitted=3，write_ok=2，write_fail=1，dropped_full=0，in_queue_now=0，误差 0 |

任务和行为桩行号见 [工程链路](ENGINEERING_TRACE.md)。独立复审由外部执行。
