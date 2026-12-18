# P02 · STM32 非阻塞环境采集与报警终端

**硬件状态为 UNVERIFIED_HW，未实测（待硬件上板验收）**。PC 端共享实际的 C17 调度、脉宽解码、报警和视图代码。设备层面向 CubeMX 生成的 STM32F407 HAL 工程。

## 复现

在项目根目录运行，确保 MinGW-w64 GCC 和 Python 3.10+ 在 PATH 中。无第三方 Python 依赖。

```powershell
python tests/run_acceptance_sim.py
```

可用 `--stage 1` 仅运行核心单测，`--stage 2` 加入虚拟总线和两小时加速仿真，默认阶段 3 再编译并运行 HAL 桩。每次重建使用 `gcc -std=c17 -Wall -Wextra -Wpedantic -Werror -g -O0`。原始 stdout/stderr 位于 [evidence/sim](evidence/sim/)，重跑会更新同名目标日志与验收报告末尾的结果。M1、M2、M3 命令记录保留初次交付现场。

## 数据流与操作

TIM3 提供 1 ms tick。主循环调用 `board_step()`，按键切换实时、阈值、诊断三页。ADC 每 10 ms 推入 8 点滑动平均，按有效点数预热，一次四舍五入映射到 150–450。温度、湿度和阈值均按十分之一单位记录。正常慢呼吸、报警快闪、传感器故障双闪。

串口使用 115200 8N1，唯一命令为 `SET INTERVAL n`，LF 或 CRLF 结尾。无符号十进制毫秒值 2000 至 4294967295 返回 `OK`，越界返回 `ERR RANGE`，语法错误返回 `ERR FORMAT`。修改相对上次启动生效。每次采样输出 tick、temp、humi、th、alarm、sensor_state、STATE、fail_cnt、key_lat_ms、samples、failures、restarts、gap_ms、err_ms、max_us。单独的 KEY 行记录每次切页。故障和无效帧不发送历史温湿度。

## 设计依据

按[冻结规格](docs/SPEC_LOCK.md)和[架构决策](docs/ADR_ACADEMIC.md)实现。以下键均指向 [refs.bib](docs/refs.bib)，论文及标准沿用脚手架的核实范围。

- TTC/TTH 的释放抖动和任务分解参照 p02_phatrapornnant2006reducing、p02_gendy2008automatically。项目采用的界与测量口径见[状态图](docs/STATE_DIAGRAM.md)。
- 依据 p02_aosong_dht11 的启动、应答和 40 位脉宽时序，结合 p02_st_pm0214 的 BASEPRI 优先级屏蔽机制，采用双边沿记录和逐段超时，避免屏蔽串口与 tick。
- IEC 62682:2022、ANSI/ISA-18.2 的报警管理与死区设计思想，以及 p02_iec62682_2022、p02_wang2016overview、p02_wang2023alarm 支持抖动控制设计。2.0 ℃ 和 8 点滤波取自本项目规格，不声称标准规定了这些数值或已通过认证。
- p02_attarha2024assuresense 提供边缘传感器故障检测背景。连续三次失败及三端屏蔽是本项目的具体规则。

[接线与定时器](docs/WIRING_AND_TIMERS.md) · [定时排障](docs/TIMER_TROUBLESHOOTING.md) · [验收报告](docs/ACCEPTANCE_REPORT.md) · [上板证据清单](evidence/hw/UNVERIFIED_HW.md) · [答辩题](docs/INTERVIEW_QA.md)
