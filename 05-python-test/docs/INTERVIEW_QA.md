# P05 技术面试与红队答辩高频题库（`INTERVIEW_QA.md`）

> 精确 5 题，融合原任务书答辩要求与 `deepsearch_output/sections/P05.md` 学术级追问。

---

## Q1：为什么要做四层解耦和虚拟模拟设备，而不是写个简单 `pySerial` 脚本直接测？

- **第一性原理回答要点**：
  - 嵌入式软件缺陷集中发生在软硬件接口边界。**Garousi et al. (2018, *IST*)** 对 312 篇文献的系统综述指出，测试框架必须沿 SIL/PIL/HIL 分层解耦，避免无板卡阻塞回归；**Zhao et al. (2026, *EmbedGym*)** 在 598 个固件任务上量化证实，即使编译通过率达 99.7%，仍有 19.9% 的固件在运行期因交互缺陷失败，而虚拟仿真与物理 HIL 的评测一致率可达 98.3%。
  - 通过 `BaseTransport` 将 `transport / protocol / tests / report` 正交解耦，同一套 ≥18 条 `pytest` 用例可零修改对接 `VirtualDeviceTransport`、`SubprocessCliTransport`（P01 `cli.exe`）与 `PySerialTransport`，同时在报告顶层硬隔离 `Mode: SIMULATED` 与 `Mode: HARDWARE`。
- **诚实边界提醒**：
  - 协议级模拟器不执行 STM32 ARM 机器码，无法暴露 UART Overrun Error、DMA/时钟树误差或 USB-TTL 电平毛刺（即便指令级仿真也存在约 1.7% 虚实残差），因此 `evidence/sim/` 绝对不能替代 `evidence/hw/` 实板签收。

## Q2：为什么 `LED TOGGLE` 超时后绝对不能自动重试？应该怎么恢复？

- **第一性原理回答要点**：
  - 依据 **IETF RFC 9110 (STD 97) §9.2.1–9.2.2** 与 **Ramalingam & Vaswani (2013, *ACM POPL*)** 的幂等容错理论，串口超时在观测上无法区分“下行请求丢失”与“MCU 已执行但上行响应丢失”。
  - `LED ON`/`SET INTERVAL` 满足 $\delta(\delta(s,c),c)=\delta(s,c)$，重发仍收敛到同一终态；而 `LED TOGGLE` 是布尔取反 $\delta(\delta(s,\text{TOGGLE}),\text{TOGGLE})=s$，在响应丢失场景下盲目重发会把已翻转的 LED 再次翻回原态，造成静默状态损坏或假通过。
  - 正确策略是 `recover_after_timeout(last_cmd)`：先发 `\n` + `flush_input()` 清理残行，再发安全只读探针 `STATUS` 对账真实状态，在 `trace.jsonl` 中完整记录恢复轨迹，绝不自动重发 `TOGGLE`。
- **诚实边界提醒**：
  - 客户端 `STATUS` 对账仅在单主独占串口下成立；若未来演进为多控制端并发访问，单靠 `STATUS` 无法区分状态变化来自哪台主机，必须升级协议改用幂等绝对设定（`LED SET 0/1`）或带递增事务号的幂等键。

## Q3：自动化测试为什么经常出现“偶发失败（Flaky）”？P05 如何系统性消除？

- **第一性原理回答要点**：
  - **Luo et al. (2014, *ACM FSE*)** 对 201 个 Flaky 修复提交的实证表明，异步等待（45%）、并发竞态（20%）与测试顺序依赖（12%）合计占全部不稳定故障的 **77%**；**Jodat et al. (2026, *IEEE TSE*)** 也指出缺乏前置条件校验的 CPS 测试极易诱发假通过。
  - P05 通过三项硬约束根除 Flaky：(1) 每个用例 Fixture 前后强制执行 `RESET` 并核验默认态，消除顺序依赖；(2) `read_line()` 基于 `\n` 终止符 + 有界超时，禁用硬编码 `time.sleep()`；(3) 严格分离 `TransportError`、`DeviceTimeoutError`、`ProtocolError` 与 `AssertionError`，并将人工拔插用例隔离至 `@pytest.mark.manual_hw`。
- **诚实边界提醒**：
  - Fixture `RESET` 依赖设备自身处于可响应状态；若被测固件已完全死锁或 USB 线松脱，应立刻抛出 `TransportError`/`DeviceTimeoutError` 标为 `INFRA` 故障中止，而非无限重试掩盖环境异常。

## Q4：1000 次连续压测为什么要报告 P50/P95/P99 而不是只看平均耗时？为何禁用 `time.time()`？

- **第一性原理回答要点**：
  - **Dean & Barroso (2013, *CACM*《The Tail at Scale》)** 给出尾延迟放大公式 $P=1-(1-p)^N$：即使单次交互仅 1% 落入慢尾，100 次连续交互触发至少一次慢尾的概率就高达 63.4%。宿主机调度、Python GC 与 USB-UART 驱动缓冲刷新会造成重尾右偏分布，算术均值会彻底掩盖这些长尾毛刺。
  - 计时必须使用单调高分辨率时钟 `time.perf_counter()`，因为 `time.time()` 受 NTP 校时或墙钟回拨影响，可能产生负耗时或虚假毛刺；同时必须保证分母守恒（`ok + fail + timeout + transport_err == 1000`），严禁剔除超时样本制造低延迟假象。
- **诚实边界提醒**：
  - Python 运行在非实时通用操作系统（GPOS）上，`perf_counter()` 测得的是包含 OS 调度与 USB 1 ms 帧轮询的**端到端宿主机视角 RTT**，而非 MCU 内部纯固件执行耗时；微秒级固件抖动需靠逻辑分析仪或硬件定时器实测。

## Q5：≥18 条用例和故障注入演练是如何保证测试套件本身“真能抓到 Bug”的？

- **第一性原理回答要点**：
  - 用例矩阵严格对齐 **ISO/IEC/IEEE 29119-4:2021 §5.2.3（边界值分析）与 §5.2.8（状态转换测试）**，对 `INTERVAL` 覆盖内外边界 `{99, 100, 60000, 60001}`，对行长覆盖 `{63B, 64B}`，并覆盖非法格式与控制字符。
  - 借鉴 **Abboush et al. (2022, *Sensors*)** 的非侵入故障注入与“黄金基准运行（Golden Running）”对比思路，通过 `VirtualDeviceTransport --inject-bug=range_upper` 在不改断言代码的前提下注入 `>= 60000` 边界缺陷，沉淀 `bug_repro/`（失败抓包）与 `bug_fixed/`（复测全绿）双份原始 trace 闭环证据。
- **诚实边界提醒**：
  - ISO 29119-4 黑盒用例无法自动证明 C 固件内部所有分支（如硬件 ORE 中断分支）的白盒覆盖率，量产级验证需与主机端 `gcov/lcov` 及静态分析互补。
