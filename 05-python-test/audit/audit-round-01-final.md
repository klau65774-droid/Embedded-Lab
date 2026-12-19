# P05（05-python-test）第一轮独立红队审核报告（终审放行）

- **审核对象**：`05-python-test`（Python 嵌入式设备四层自动化测试平台、1000 次压测、故障注入闭环与 P01 子进程管道实测）
- **审核轮次**：Round 1（一次通过终审）
- **审核结论**：**`APPROVED`（96 / 100）**
- **隐私与反模式扫描（Rule #7 & P05 红线）**：
  - 全仓 67 个 Git 纳管文件隐私、真实邮箱、本机绝对路径扫描：**0 命中**（`.venv/` 已由 `.gitignore` 排除）；
  - `time.time()`：**0 命中**（100% `time.perf_counter()`）；
  - `tests/` 中 `import serial`：**0 命中**；
  - `src/autotest/protocol/` 中 `assert`：**0 命中**；
  - `src/` 中 `time.sleep`：**0 命中**。

---

## 一、五维量化评分（总分 96 / 100）

| 评估维度 | 得分 | 核查依据 |
| :--- | :---: | :--- |
| 需求与协议一致性 | **25 / 25** | 31 个自动化 pytest 节点（`test_01`–`test_18` 参数化，1:1 映射 `docs/TEST_CASES.md`）+ 1 个隔离 `@pytest.mark.manual_hw`；完整覆盖 ISO 29119-4 边界值与状态转换、RFC 9110 三类命令划分与非幂等 `LED TOGGLE` 禁重发 |
| 边界与异常安全 | **23 / 25** | 五类故障归因隔离（`INFRA`/`TIMEOUT`/`PROTOCOL`/`SUT_LOGIC`/`FLAKY`）并经 `checks/mixed.py` 负对照实证；`-1` 异步串口下 `recover_after_timeout` 中 `sync -> flush_input` 存在微秒级回包竞态（P2 建议）；`-1` 硬件真串口未实测 |
| 架构与可移植性 | **20 / 20** | `transport` / `protocol` / `tests+stress` / `report` 四层零越界；同时支持 `PySerialTransport`、`VirtualDeviceTransport` 与真实二进制管道 `SubprocessCliTransport`（已实测对接 `../01-c-cli/cli.exe`） |
| 测试证据真实与完备度 | **18 / 20** | 13 份 `evidence/sim/**` 档案全部通过 `checks/replay.py` 独立重算校验（含 `bug_repro`→`bug_fixed`、`timeout_toggle` 单发 `LED TOGGLE`、`dirty_failure`、`shuffle_1..5` 155/155 零 Flaky、`p01_cli` 真子进程与 `mixed` 负对照）；`-1` 沙盒无外部 Python 解释器仅逐行核验代码与原始 trace；`-1` 硬件项待上板 |
| 工程可维护与答辩就绪度 | **10 / 10** | `README.md`、`TEST_CASES.md`、`DEFECT_POSTMORTEM.md`、`ENGINEERING_TRACE.md` 精确标注行号、原始 hex/ASCII 证据与 `UNVERIFIED_HW` 诚实边界 |
| **总分** | **96 / 100** | **零 P0、零 P1 缺陷，达到一次放行标准** |

---

## 二、P05 四大红队反例陷阱专项核验

| 红队反例 | 核查对象与证据 | 结论 |
| :--- | :--- | :---: |
| **反例 1**：`LED TOGGLE` 超时盲目重发 | `src/autotest/protocol/__init__.py:107-120` 捕获 `DeviceTimeoutError` 后仅执行 `sync(\n) → flush_input → probe(STATUS)` 并重抛原超时；`evidence/sim/timeout_toggle/trace.jsonl:159-162` 实证整份 trace 仅发送 1 次 `4c454420544f47474c450a`，对账返回 `OK LED=ON INTERVAL=2000` | **PASS** |
| **反例 2**：压测分母作弊与墙钟污染 | 全仓零 `time.time()`，100% `time.perf_counter()`；`stress.py:45-46` 强制 `total == ok + proto_fail + timeout + transport_err == 1000`；`mixed` 档案实证 `996 + 2 + 1 + 1 = 1000` 且同时输出 `latency_ok_ms`、`latency_all_ms` 与 `R_99_50` | **PASS** |
| **反例 3**：脏状态级联污染 | `tests/conftest.py:21-54` 前后双 `RESET + STATUS` 核验；`dirty_failure` 中断后下一例读到默认态；5 组独立乱序 `shuffle_1..5` 共 155 次执行 0 失败 | **PASS** |
| **反例 4**：虚实混账与越权断言 | `tests/` 零 `import serial`，`protocol/` 零 `assert`；所有 `results.json`、`trace.jsonl`、`report.md` 顶层显式声明 `target_mode: SIMULATED` 与 `UNVERIFIED_HW，未实测（待硬件上板验收）` | **PASS** |

---

## 三、非阻塞 P2 工程建议（留作硬件上板阶段优化）

1. **[P2-1] `src/autotest/protocol/__init__.py:118-120`（异步串口同步竞态）**：在真实 115200 bps USB-UART 或 `SubprocessCliTransport` 上，若因前序残帧超时触发 `recover_after_timeout`，发送 `b"\n"` 后立即执行 `flush_input()` 可能早于 MCU 回发残帧 `ERR` 到达宿主机，导致随后的 `STATUS\n` 读到残余 `ERR` 帧。上板实测时建议在 `sync` 后增加有界排空读（drain until silence）再发 `STATUS` 探针。
2. **[P2-2] 仓库证据体积管理**：`evidence/sim/` 下 13 份全量 `trace.jsonl` 合计约 6.9 MB，当前公开库仍可控，后续长期演进时可按需仅保留核心代表场景的全量 trace。
