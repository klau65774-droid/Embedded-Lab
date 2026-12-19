# P03 验收记录

## 第一轮定向返工

| 复现项 | 修前实测 FAIL | 根因与修后代码位置 | 修后实测 PASS |
|---|---|---|---|
| A 启动链路 | start=2，SPI 调用 0，未挂载，sample=31 | 原 tests/hal_stub/hal_stub.c:24–34 固定读错误、写超时，无法通过 ID 校验。现 :70 mem_access 转交寄存器模型，:121 exchange、:128 HAL_SPI_Transmit、:142 HAL_SPI_Receive 转交 NOR 模型 | start=0，SPI 调用 17，已挂载，sample=0，next=2 |
| B 序号回退 | 合法 CRC 的 50→10 导致 last=10、next=11、坏槽 0 | storage/datalog.c:56 log_mount 原先只处理编码损坏，:69 增加 r.seq ≤ last_valid_seq 检查，:70–73 报告并跳过 | last=50、next=51、坏槽 1 |
| C ADC 越界 | FFFFFFFF 得到 511948，低 20 位得到 73 | drivers/bme280.c:59 bme280_compensate_temp_int32 原先直接移位，输入高位破坏 20 位运算范围。:61 先与 0xFFFFF，契约见 drivers/bme280.h:16–17 | 同一校准条件下两者均为 73 |
| D 运行期忙 | rc=1，尝试 1 次，SDA 未释放 | stm32/hal_bus_port.c:4 transfer 原先将 HAL_BUSY 归入 BUS_IO，:14 单独映射。stm32/app_datalogger.c:16 logger_sample 原先直接返回错误，:22–26 仅遇 BUS_BUSY 时清总线并重试一次 | rc=5 即 BUS_BUSY，尝试 2 次，SDA 已释放 |

[修前原始日志](../evidence/sim/p03_fail_repro.log) 与 [修后同组日志](../evidence/sim/p03_fixed_repro.log) 使用同一 tests/p03_repro.c 和编译选项。四个判据分别见第 37、52、61、71 行。修前先运行再改业务代码，两个程序退出码依次为 4、0。

### 实际命令与结果

在 03-drivers 目录使用 GCC 16.2.0。所有构建使用 -std=c17 -Wall -Wextra -Wpedantic -Werror。两组全量回归各运行 -g -O0 和 -O2。UBSan 组增加 -fsanitize=undefined -fsanitize-trap=undefined。所有日志保留相对路径和实际命令，首次证据不覆盖。

| 执行命令 | 编译退出码 | 运行退出码 | 证据 |
|---|---|---|---|
| python -B tests/run_p03_repro.py --baseline | 0 | 4，四项修前失败 | [修前](../evidence/sim/p03_fail_repro.log) |
| python -B tests/run_p03_repro.py | 0 | 0，四项修后通过 | [修后](../evidence/sim/p03_fixed_repro.log) |
| python tests/run_acceptance_sim.py --stage 3 --ubsan | 0 / 0 | 0 / 0 | [O0](../evidence/sim/M3_O0_ubsan.log) · [O2](../evidence/sim/M3_O2_ubsan.log) |
| python tests/run_acceptance_sim.py --stage 3 | 0 / 0 | 0 / 0 | [O0](../evidence/sim/M3_O0_2.log) · [O2](../evidence/sim/M3_O2_2.log) |

--baseline 只选择日志前缀。修前结果来自原实现，当前实现重跑应通过。原始版本查询退出码全部为 0。四次全量回归均无编译警告和错误，M3 PASS，UBSan 运行没有触发陷阱。

| 验收对象 | 四次全量 PC 结果 | 证据判据 |
|---|---|---|
| 原 1a–e、2a–f、3–7 及 HAL 故障路径 | PASS | 黄金向量、负温、NACK/STOP、9 脉冲、跨页与 WEL、超时、300 条读写、断电、CRC 和满盘历史保持 |
| R1 序号倒退及重复 | PASS | 50、10、50 后跳过两槽，51 写到 832 |
| R2 首槽撕裂 | PASS | 7 B 撕裂，坏槽数 1，在 16 写入 1，保留原槽 |
| R3 连续撕裂 | PASS | 32 和 48 各撕裂 7 B，64 续写 3，前 64 B 不变 |
| R4 动态状态 | PASS | bit0 忙读 3 次、bit3 忙读 4 次，均恢复，得到 2508 |
| R5 ADC 边界 | PASS | 输入 0、0xFFFFF、0xFFFFFFFF 分别得到 −14088、18755、18755 |
| R6 NULL 和 WEL | PASS | 非零长度拒绝、零长度无操作，PP/SE 均返回 W25Q_ERR_WEL，解除后可写 |
| HAL 端到端 | PASS | tests/hal_stub/hal_stub.c:182 hal_stub_test 启动后连续写 18 条，复位重挂载，地址 288 续写 19，:148 check_record 逐条核对四字段 |
| HAL 单次及持续忙 | PASS | :155 busy_test 一次恢复后第 20 条只提交一次，持续忙最多 2 次尝试、1 次清总线且无新增记录 |
| HAL_ERROR、HAL_TIMEOUT | PASS | 无 BUSY 重试，记录数不变，保留 AF/STOP、CS 释放验收 |

[工程依据及行号](ENGINEERING_TRACE.md) 包含复现参数和状态转换。UBSan 结论仅覆盖已执行路径。STM32F407 目标编译、BME280 与两种 W25Q 实物、物理断电、逻辑分析仪均为 **UNVERIFIED_HW，未实测（待硬件上板验收）**。

## 首次交付记录（历史证据）

仅覆盖 PC。复现命令在 P03 根目录执行。日志内包含编译、执行命令和各自 exit，首次运行文件保留，重跑有编号。判定通过需两份日志均以对应阶段 PASS 和 exit=0 收尾。

| 阶段 | 命令 | 原始输出 |
|---|---|---|
| M1 | python tests/run_acceptance_sim.py --stage 1 | [O0](../evidence/sim/M1_O0.log) · [O2](../evidence/sim/M1_O2.log) |
| M2 | python tests/run_acceptance_sim.py --stage 2 | [O0](../evidence/sim/M2_O0.log) · [O2](../evidence/sim/M2_O2.log) |
| M3 | python tests/run_acceptance_sim.py --stage 3 | [O0](../evidence/sim/M3_O0.log) · [O2](../evidence/sim/M3_O2.log) |

| 测试 | PC 结果 | 对应断言 |
|---|---|---|
| 1a–e | PASS (M1/M2) | 128422、2508、−1264、错误 ID、IO、NACK/STOP、1–9 脉冲及未释放 |
| 2a–f | PASS (M1/M2) | 双容量、WEL、回绕、AND、擦除、整段预检、8+8、10/1000 ms 超时 |
| 3 | PASS (M2) | 300 条跨 19 页和 2 扇区，独立字节与字段比对 |
| 4 | PASS (M2) | 4800 续写 301 |
| 5 | PASS (M2) | 7 B 撕裂，坏槽 800，计数 1，在 816 续写 51 |
| 6 | PASS (M2) | 第 37 条在 576，单比特错误只报一槽 |
| 7 | PASS (M2) | 512 条写满，重启前后拒写，首扇区变化 0 B |
| M3 | 以本页下方执行记录为准 | 1–7 回归以及 HAL 开漏、重初始化、AF/STOP、超时、CS |

**UNVERIFIED_HW，未实测（待硬件上板验收）**。STM32F407 目标编译与上板、传感器实读、两种 NOR 实物、真实掉电、实际超时及逻辑分析仪证据均未验收。

## M3 执行记录

**PASS**。GCC 16.2.0。M1 → M2 → M3 顺序执行，三个 Python 命令退出码均为 0。每阶段 -g -O0 与 -O2 的版本查询、严格 C17 编译、程序退出码均分别为 0、0、0，零编译警告。M3 两轮均输出 1a–e、2a–f、3–7、HAL stub 通过，末行为 M3 PASS 和 exit=0。仅证明 PC 测试通过。
