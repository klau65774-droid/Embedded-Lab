# P03 · I²C 温度采集与 SPI NOR 顺序记录仪

STM32F407 目标应用以 BME280 温度为输入，在 W25Q64/128 上顺序追加 16 B 记录。PC 端共用驱动与存储代码，用寄存器模型和 NOR 指令仿真器做确定性测试。**全部真实硬件项目均为 UNVERIFIED_HW，未实测（待硬件上板验收）。**

## 复现

在本目录使用可从 PATH 调用的 GCC 与 Python 3.9+，无需第三方包。

```sh
python tests/run_acceptance_sim.py
```

默认 M3，包含 M1 驱动与仿真、M2 日志验收和 M3 HAL 桩。单独复现可用 `--stage 1` 或 `--stage 2`。两种构建均启用 C17、Wall、Wextra、Wpedantic、Werror，分别加 `-g -O0` 和 `-O2`。输出写进 [evidence/sim](evidence/sim/)，重跑自动追加编号。每份日志含命令、编译器版本、原始合并输出和退出码。验收范围见 [报告](docs/ACCEPTANCE_REPORT.md)。

## 规格与依据

依照 [冻结规格](docs/SPEC_LOCK.md) 和 [架构决策](docs/ADR_ACADEMIC.md)，文献键见 [refs.bib](docs/refs.bib)。

| 标准或研究方向 | 工程约束与引用键 |
|---|---|
| Bosch Rev. 1.23 | 0xD0 应读到 0x60，0x88 起小端校准，20 位温度定点补偿。p03_bosch2022bme280 |
| NXP UM10204 Rev. 7.0 §3.1.16 | SDA 低时最多 9 个 SCL 恢复脉冲。释放后补 STOP，NACK 终止事务。p03_nxp2021um10204 |
| Winbond Rev. F | 256 B 页内 PP，每次写擦重发 WREN，BUSY 上限 10/1000 ms，4 KiB 扇区。p03_winbond2018w25q128jv |
| 顺序存储研究 | ELF、Coffee、CFFS 提供资源受限存储背景。本项目固定 16 B、无 GC、写满停写。p03_dai2004elf、p03_tsiftes2009coffee、p03_kachman2025cffs |
| 仿真与故障恢复 | NOR 行为仿真和 I²C 故障缓解的研究背景见 p03_loeck2026nor、p03_albalooshi2023i2c |

论文沿用 ADR 的「仅摘要核实」标记。工程数值以规格及本项目测试为准。

## 接入与证据

- [寄存器与接入](docs/REGISTER_NOTES.md) · [存储格式](docs/STORAGE_FORMAT.md) · [工程依据与算式](docs/ENGINEERING_TRACE.md)
- [采集步骤](docs/LOGIC_ANALYZER_GUIDE.md) · [上板证据目录](evidence/hw/) · [面试问答](docs/INTERVIEW_QA.md)
- 板端编译 drivers、storage、stm32 的 C 文件，使用实际 CubeF4 头文件和 BSP。排除 sim、tests 及桩头文件。应用不自动擦除 Flash。
