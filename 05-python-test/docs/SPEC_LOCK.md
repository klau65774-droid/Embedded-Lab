# P05 硬性规格冻结书（`SPEC_LOCK.md`）

> 项目：`05-py-serial-autotest`（Python 嵌入式设备自动化测试平台）
> 状态：**FROZEN**（仅允许增量追加学术标准条款，严禁改动命令字、错误码、边界值或验收条数）

---

## 1. 被测协议与运行环境

- **技术栈**：Python 3.10+、`pytest`、`pyserial`、`dataclasses` / `pydantic`。
- **被测协议（对齐 P01 ASCII 行协议）**：
  - 命令集：`STATUS`、`LED ON`、`LED OFF`、`LED TOGGLE`、`GET LED`、`SET INTERVAL n`、`GET INTERVAL`、`RESET`。
  - 响应格式：`OK ...` / `ERR ...`（以 `\n` 结尾）。
  - 关键边界：`INTERVAL` 合法范围 `100..60000`；单行合法上限 `63` 字节，`64` 字节越界。

## 2. 四层正交解耦架构红线

严禁将串口读写、协议解析与断言混写在同一个测试函数中：

1. **传输层（`src/autotest/transport/`）**：
   - 抽象基类 `BaseTransport`（`open` / `close` / `write_raw` / `read_line` / `flush_input`）。
   - 三种多态实现：`PySerialTransport`（`--port` / `--baud` / `--timeout`）、`SubprocessCliTransport`（对接 P01 `cli.exe` 二进制管道）、`VirtualDeviceTransport`（支持 `--inject-bug=range_upper`、`--inject-timeout-on=TOGGLE`、`--inject-delay-ms=5`）。
   - 严禁 `tests/` 直接 `import serial`。
2. **协议层（`src/autotest/protocol/`）**：
   - `DeviceClient`：封装命令收发，自动记录每条交互的原始字节（hex + escaped ASCII）、预期模式、实际返回、单次耗时 `elapsed_ms`（单调时钟 `time.perf_counter()`）与时间戳。
   - 严禁在协议层夹带 `assert`。
3. **测试与压测层（`tests/` & `src/autotest/stress.py`）**：
   - 自动化用例 **≥ 18 条**（覆盖连接初始化、状态读取、`LED ON/OFF` 幂等性、`LED TOGGLE` 连续翻转、`SET INTERVAL` 边界 `100`/`60000`/`000500`、越界 `99`/`60001`/30 位大数、非法格式 `-1`/`+100`/`1.5`/`123abc`/`0x100`、大小写敏感与参数个数错误、空行/空格/CRLF、`63`/`64` 字节边界、原始字节 NUL/Tab/孤立 CR、分段发送、超时安全恢复不重发 TOGGLE、`RESET` 状态一致性）。
   - 每个用例前后强制通过 Fixture 执行 `RESET` 清理脏状态，防止级联误报。
   - 人工拔插用例隔离至 `tests/test_manual_plug.py` 并标注 `@pytest.mark.manual_hw`，默认一键回归自动跳过并单列报告。
4. **报告层（`src/autotest/report/`）**：
   - 同步生成机器可读 `evidence/<sim|hw>/results.json` + `trace.jsonl`，以及人工可读 `evidence/<sim|hw>/report.md`。
   - 顶层元数据强制显式标注 `Mode: SIMULATED` 或 `Mode: HARDWARE`（`target_mode: sim | hardware`），严禁混账。

## 3. 故障归因与非幂等指令超时纪律

- **三类核心异常严格隔离**：
  - `TransportError`：串口不存在、权限不足、拔线或子进程异常退出（归类 `INFRA`）。
  - `DeviceTimeoutError`：超时无响应或未见 `\n` 行尾（归类 `TIMEOUT`）。
  - `ProtocolError` / `AssertionError`：帧格式违约或固件语义违背规格（归类 `SUT FAIL`）。
- **防盲目重试非幂等命令（P0 红线）**：
  - 实现 `recover_after_timeout(last_cmd)`：超时后先发 `\n` + `flush_input()` 清理残行，再发安全只读探针 `STATUS` 核对设备真实状态。
  - **绝对禁止对 `LED TOGGLE` 执行自动重试循环**（如 `for retry in range(3): send(cmd)`）。

## 4. 1000 次压测与缺陷注入闭环

- **压测口径**：单命令入口 `python -m autotest run --mode sim` 覆盖全量 `pytest` + `1000` 次压测；强制使用 `time.perf_counter()`（禁用 `time.time()`）；分母守恒 `total == ok + proto_fail + timeout + transport_err == 1000`；输出 `min / P50 / P95 / P99 / max`。
- **缺陷注入闭环**：用 `--inject-bug=range_upper` 跑通「失败捕获 (`evidence/sim/bug_repro/`) → 日志定位 → 修复 → 复测全绿 (`evidence/sim/bug_fixed/`)」并归档 `docs/DEFECT_POSTMORTEM.md`。
