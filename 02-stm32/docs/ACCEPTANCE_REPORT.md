# P02 验收记录

执行环境为 Windows MinGW-w64 GCC 16.2.0（x86_64-w64-mingw32）、Python 3.14.3。使用 `python tests/run_acceptance_sim.py`，强制 C17、Wall、Wextra、Wpedantic、Werror，分别使用 -g -O0 与 -O2。报告末尾由脚本从两组实际输出抽取。原始日志均在 [evidence/sim](../evidence/sim/)。

|验收对象|判据与证据|
|---|---|
|三个 PC 目标|round2_rework.log 含命令、退出码，六份 *.build.log 保存编译输出|
|回绕与延迟|unit.log，0xFFFFFFF0 到 0x00000010，周期 20，差 32；另注入 7 ms 偏差|
|回差、动态滤波和 PWM|unit.log，299、300、299、295、281、280、281；sim.log 中 POT 两段各两次切换|
|连续失败和旧值屏蔽|unit.log，失败两次后成功清零，三页与遥测和报警同步断开；sim.log 第 8–11 次断线，第 12 次有效恢复，第 3590–3593 次断线，第 3594 次恢复|
|串口下限|unit.log，1999 保留 3500，2000 接受；hal.log 对应测试另走 UART 回调|
|按键|unit.log 去抖及长按不重复；sim.log 记录 26 个采样窗口内的实际按下、切页与延迟，核对页面编号|
|两小时 PC 加速仿真|sim.log，预热 2000 ms 后观察 7200000 ms，首样不计间隔，八次失败为主动注入。主机时钟测单步，虚拟时钟测采样和切页|
|HAL 桩|hal.log，83 个截断点，149 µs 等待与 150 µs 退出，坏校验不恢复，新有效帧恢复，模拟备份域再启动计数加一|

M2 首次测试预期错误与修正见[排障记录](TIMER_TROUBLESHOOTING.md)。M2-sim.log 为修正后该阶段的独立快照。运行 HAL 桩不会编译板厂启动文件或生成 ARM 固件。仿真按毫秒推进，在 5400000 ms 注入一次 7 ms 调度延迟，物理边沿以虚拟时间戳重放，未建模电气噪声、真实中断抢占或总线拥塞。

|实板验收项|状态|
|---|---|
|F407 编译、下载、引脚电平及 ADC、PWM|UNVERIFIED_HW，未实测（待硬件上板验收）|
|DHT11 启动、脉宽、实际拔插与恢复|UNVERIFIED_HW，未实测（待硬件上板验收）|
|UART 并发 ORE、TIM 抖动、单步上界、备份域|UNVERIFIED_HW，未实测（待硬件上板验收）|
|OLED 三页、按键至可见图像延迟|UNVERIFIED_HW，未实测（待硬件上板验收）|
|实板连续两小时遥测与重启情况|UNVERIFIED_HW，未实测（待硬件上板验收）|

## Round 1 定向复测

[修复前原始日志](../evidence/sim/hal_fail_repro.log) 记录了生产代码修改前的三项反例。严格编译退出 0，测试退出 3。RX 连续两次 HAL_BUSY 后 8 次轮询无重试，空队列报错后 2500 被拒绝，超长数字尾随 abc 被判为范围错误。自动复测不改写该文件。

|复测项|判据|
|---|---|
|接收恢复与清错|连续两次 HAL_BUSY 后恢复接收；ORE、FE、NE、PE 分别注入及组合注入；空队列保留新命令，有半行或排队数据则丢弃至 LF|
|原子交接和快照|接收期 83 个截断点检查 BASEPRI 进入和退出；PC 桩不能证明真实中断并发行为|
|命令及回包|畸形尾缀、UINT32_MAX 及其后一值、前导零、正负号；OK 与 ERR RANGE 发送遇忙各重试一次|
|SPI DMA|启动忙释放 CS；传输中错误后重发窗口与图像|
|采样统计|直接调用与生产共用的统计函数，1987−2000 为 −13 ms，最大绝对偏差为 13 ms；未让调度器提前采样|

[复测命令和退出码](../evidence/sim/round1.log)。O0 日志为 unit.log、sim.log、hal.log，O2 日志为 unit.O2.log、sim.O2.log、hal.O2.log，编译输出使用同名前缀加 .build.log。双优化级别运行均为 PC 测试。全部上板项目仍为 UNVERIFIED_HW，未实测（待硬件上板验收）。

## Round 2 撤回后重做

[工程记录与行号](ENGINEERING_TRACE.md) · [修复前原始记录](../evidence/sim/async_fail_repro.log) · [定向复测](../evidence/sim/async_fixed.log) · [双优化级别总控记录](../evidence/sim/round2_rework.log)

旧生产代码编译退出 0，异步反例程序退出 1。虚拟 TX 为 175 B，耗时 15191 µs。期间输入 171 B，旧路径峰值 127 B，丢弃 44 B，正确回复 5/9。修改后的同一实验及回归输出如下。H 桩使用 P02_PROBE 直接包含 board.c 以观测私有索引，单测用 P02_FORMAT_PROBE 包含 oled_view.c 测试行截断。旧的非定时桩用例在 board_step 返回后交付完成通知。按键积压用例单独注入延迟回调。

|阶段|复测条件|
|---|---|
|早段|回差边界、4 次断线、恢复、调阈、8 次按键|
|中段|按 3000、1999、2000 顺序输入周期命令，拒绝中间值，保留 4 个 3000 ms 间隔，跨回差调阈与 9 次按键|
|晚段|调度延迟 7 ms、二次 4 连断及恢复、9 次按键|
|格式边界|计数器最大值和有符号 64 位两端值，正常及故障遥测截断回退，三页和 30 列行格式化的边界哨兵|
|重入与排队|重入前外部事务已静止。注入软件脏标志，检查首次新命令。另延迟 TX 完成回调，检查两个不同时间和页号的 KEY|

本轮复用 unit、sim、hal 及其 .O2 前缀的运行与构建日志。M1–M3、round1.log 和首轮失败日志保留历史含义。所有实物与 ARM 目标项均为 UNVERIFIED_HW，未实测（待硬件上板验收）。

## 双优化级别 PC 原始输出摘要

<!-- PC_RESULTS -->

```text
-O0
regions early=8 middle=9 late=9 commands=3
keys=26 responses=26 missed=0 min_ms=30 max_ms=39 pot_transitions=4
samples=3598 gaps=3597 min_ms=2000 max_ms=3000 max_error_ms=7 max_step_us=28 failures=8 restarts=0
PASS PC simulation
PASS busy_steps=171 RX peak=19 dropped=0 replies=9 correct=9 expected=9 interval=2900
PASS FIFO first KEY pressed=61 switch=100 key_lat_ms=39 page=2
PASS FIFO second KEY pressed=155 switch=190 key_lat_ms=35 page=3
PASS dirty restart tx_busy/discard/reply_pending cleared, first command=OK
PASS empty ORE -> SET INTERVAL 2500 expected=OK interval=2500 actual=OK
PASS SET INTERVAL 9999999999999abc expected=ERR FORMAT interval=2500 actual=ERR FORMAT
PASS RX HAL_BUSY x2 -> 8 ready steps retries=1 armed=1 SET INTERVAL 3000 interval=3000 reply=OK
PASS clear ORE=2 FE=1 NE=1 PE=1 including combined error
PASS partial and queued lines discarded through LF
PASS TX HAL_BUSY attempts=2 reply=OK
PASS TX HAL_BUSY attempts=2 reply=ERR RANGE
PASS SPI startup busy and DMA error: CS high, windows=2 completed=1
PASS 83 disconnect positions, checksum reject and recover, UART, OLED frames=174, backup restart=2

-O2
regions early=8 middle=9 late=9 commands=3
keys=26 responses=26 missed=0 min_ms=30 max_ms=39 pot_transitions=4
samples=3598 gaps=3597 min_ms=2000 max_ms=3000 max_error_ms=7 max_step_us=125 failures=8 restarts=0
PASS PC simulation
PASS busy_steps=171 RX peak=19 dropped=0 replies=9 correct=9 expected=9 interval=2900
PASS FIFO first KEY pressed=61 switch=100 key_lat_ms=39 page=2
PASS FIFO second KEY pressed=155 switch=190 key_lat_ms=35 page=3
PASS dirty restart tx_busy/discard/reply_pending cleared, first command=OK
PASS empty ORE -> SET INTERVAL 2500 expected=OK interval=2500 actual=OK
PASS SET INTERVAL 9999999999999abc expected=ERR FORMAT interval=2500 actual=ERR FORMAT
PASS RX HAL_BUSY x2 -> 8 ready steps retries=1 armed=1 SET INTERVAL 3000 interval=3000 reply=OK
PASS clear ORE=2 FE=1 NE=1 PE=1 including combined error
PASS partial and queued lines discarded through LF
PASS TX HAL_BUSY attempts=2 reply=OK
PASS TX HAL_BUSY attempts=2 reply=ERR RANGE
PASS SPI startup busy and DMA error: CS high, windows=2 completed=1
PASS 83 disconnect positions, checksum reject and recover, UART, OLED frames=174, backup restart=2
```
