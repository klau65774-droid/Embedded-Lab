# UNVERIFIED_HW — 待实物硬件实测说明

- **项目**：`05-py-serial-autotest`
- **当前状态**：尚未接入真实 STM32F407 开发板与物理 USB-UART 链路，本目录暂无实物实测证据。
- **待补齐实物签收证据清单**：
  1. `PySerialTransport` 对接真实 STM32F407（运行 P01 固件）的全量自动化回归报告（`results.json` / `trace.jsonl` / `report.md`，顶层显式标注 `Mode: HARDWARE`）。
  2. 真实串口 1000 次连续压测尾延迟统计（Min / P50 / P95 / P99 / Max 及零剔除失败计数）。
  3. `tests/test_manual_plug.py`（`@pytest.mark.manual_hw`）物理拔插 USB-UART 线缆触发 `TransportError` 的原始日志截图/抓包。
- **红线声明**：严禁将 `evidence/sim/` 下的虚拟设备或子进程管道压测成绩冒充本目录实物实测结果。
