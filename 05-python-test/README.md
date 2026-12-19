# P05 · Python 嵌入式设备自动化测试平台

面向 [P01 ASCII 行协议](../01-c-cli/docs/PROTOCOL.md)。同一套黑盒用例通过传输接口连接虚拟设备、P01 PC 程序或真实串口。默认入口运行 pytest 和 1000 次 STATUS，保留请求、响应、恢复动作以及成功和全样本两套延迟统计。

**SIMULATED** · 虚拟设备 31 通过，人工拔插 1 跳过。P01 真子进程 30 通过，虚拟丢包和人工拔插 2 跳过。两者各 1000 次 STATUS 均成功。五轮乱序合计 155 次自动化执行，观察到 0 次失败。[模拟报告](evidence/sim/report.md) · [真管道报告](evidence/sim/p01_cli/report.md) · [原始记录重算](evidence/sim/replay.log)

**UNVERIFIED_HW，未实测（待硬件上板验收）**。无 STM32F407 串口与拔插结果。独立审核由外部执行。

## 安装与运行

在本目录使用 Python 3.10+。依赖声明见 [pyproject.toml](pyproject.toml)。首次安装可按以下 PowerShell 命令操作。已有项目环境时直接用 `.\.venv\Scripts\python.exe` 替代 python 即可。

```powershell
python -m venv .venv
.\.venv\Scripts\Activate.ps1
python -m pip install -e .
python -m autotest run --mode sim
```

入口按模式选择 `evidence/sim/` 或 `evidence/hw/`。每轮生成 [results.json](evidence/sim/results.json)、[trace.jsonl](evidence/sim/trace.jsonl)、[report.md](evidence/sim/report.md)。同参数重跑会刷新对应目录。只运行 `python -m pytest -q` 可快速检查默认虚拟用例，不生成压测归档。完整入口遇到回归失败仍执行压测，任一环节失败返回非零。打不开设备则记录 INFRA 并停止。

### 模拟复现

```powershell
python -m autotest run --mode sim --cli-bin ../01-c-cli/cli.exe
python -m autotest run --mode sim --inject-bug=range_upper
python -m autotest run --mode sim --archive=bug_fixed
python -m autotest run --mode sim --inject-timeout-on=TOGGLE
python -m autotest run --mode sim --dirty-failure
foreach ($seed in 1..5) { python -m autotest run --mode sim --seed $seed }
python -m autotest run --mode sim --inject-delay-ms=5
python checks/mixed.py
python checks/replay.py
```

|模拟子目录|操作及退出语义|
|---|---|
|p01_cli|相对路径指向现有 P01 PC 可执行文件，二进制 stdin/stdout。|
|bug_repro、bug_fixed|故意拒绝合法上界时退出 1。关闭变异复测，归档参数只选择目录。|
|timeout_toggle|仅让丢包用例执行 TOGGLE，整份 trace 中该命令只出现一次。|
|dirty_failure|写入 ON / 555 后故意中断，预期退出 1，下一例应读到 OFF / 2000。|
|shuffle_1 至 shuffle_5|分别按种子打乱用例顺序。|
|delay_5ms|虚拟交付延后 5 ms，本次主机 P50 为 11.262 ms，含调度开销。|
|mixed|独立负对照故意制造 1 次夹具错误及 4 个失败样本，脚本核对预期计数后退出 0。|

各专用实验单独运行。重算脚本读取已有模拟档案，不产生设备流量。命令行 timeout 单位为秒。默认 0.2 秒。空行按协议在等待窗内保持静默。

### 接入实物

使用运行 P01 的 STM32F407 和独占 USB-UART，115200 8N1，无流控。替换示例端口，执行会多次 RESET、切换 LED 和修改 RAM 中的间隔。人工拔插需有人在场，按提示断开并接回同一端口。实物模式禁止虚拟注入，报告顶层为 `target_mode: HARDWARE`。

```powershell
python -m autotest run --mode hw --port COM3 --baud 115200 --timeout 0.5
python -m autotest run --mode hw --port COM3 --baud 115200 --timeout 0.5 --manual-hw
```

## 架构、标准与证据

传输层只负责字节与限时读取。协议层识别回复、记录十六进制和转义 ASCII，处理同步恢复。测试与压测层判断状态、聚合耗时。报告层写入双格式结果。完整文献键见 [docs/refs.bib](docs/refs.bib)，依据范围见 [ADR](docs/ADR_ACADEMIC.md)。

- ISO/IEC/IEEE 29119-4:2021 §5.2.3、§5.2.8（`p05_iso29119_4_2021`）用于区间、长度边界与状态转换设计。故障注入和正常对照参考 `p05_abboush2022`。
- 借用 [RFC 9110 / STD 97 §9.2.1–9.2.2](https://www.rfc-editor.org/rfc/rfc9110.html#section-9.2.1) 的安全与幂等语义（`p05_rfc9110_2022`、`p05_ramalingam2013`）。本项目对非幂等 TOGGLE 禁止自动重发。超时仅发送同步 LF、清空输入并用 STATUS 对账。该策略是项目对 HTTP 原则的类比应用。
- 分层和虚实区分参考 `p05_garousi2018`、`p05_zhao2026`。夹具隔离与按行等待参考 `p05_luo2014`、`p05_jodat2026`。尾延迟统计参考 `p05_dean2013`。文献仅作为设计背景，核实程度沿用 ADR 标注，未据此声称标准认证。

[冻结规格](docs/SPEC_LOCK.md) · [用例矩阵](docs/TEST_CASES.md) · [工程链路、源码行号与分位数](docs/ENGINEERING_TRACE.md) · [缺陷复盘](docs/DEFECT_POSTMORTEM.md) · [答辩材料](docs/INTERVIEW_QA.md) · [实物清单](evidence/hw/UNVERIFIED_HW.md)
