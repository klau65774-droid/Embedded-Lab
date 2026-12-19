# P05 学术背书架构决策记录（`ADR_ACADEMIC.md`）

> 来源：`deepsearch_output/sections/P05.md`（完整 BibTeX 见 `docs/refs.bib`）

| 核心设计决策 | 权威标准条款 / 论文 DOI 背书 | 对应验收红线 |
| :--- | :--- | :--- |
| **四层解耦 + 模拟/实物双轨隔离**（`BaseTransport` 多态承接虚拟/管道/串口，报告隔离 `SIMULATED`/`HARDWARE`） | Garousi et al. (2018), *IST* `10.1016/j.infsof.2018.06.016` `[仅摘要核实]`；Zhao et al. (2026), *EmbedGym* `arXiv:2611.21845`（99.7% 编译通过仍有 19.9% 运行期失败，虚拟与 HIL 一致率 98.3%）`[仅摘要核实]` | `tests/` 零 `import serial`，`protocol/` 零 `assert`；报告顶层强制标明 `target_mode`，模拟证据禁冒充实物签收 |
| **Fixture 前后强制 `RESET` + 确定性行读取**（禁用硬编码 `sleep`，隔离 `@pytest.mark.manual_hw`） | Luo et al. (2014), *ACM FSE* `10.1145/2635868.2635920`（异步等待 45%、并发 20%、顺序依赖 12% 占 Flaky 故障 77%）`[仅摘要核实]`；Jodat et al. (2026), *IEEE TSE* `10.1109/TSE.2026.3685556` `[仅摘要核实]` | 连续 5 轮乱序回归 Flaky 率 `0%`；前序用例失败后不污染后续用例；一键回归自动跳过人工拔插用例 |
| **非幂等 `LED TOGGLE` 超时禁盲目重发，改 `STATUS` 对账**（`recover_after_timeout` 先发 `\n` 再查只读探针） | **IETF RFC 9110 (STD 97) §9.2.1–9.2.2** `10.17487/RFC9110` `[官方标准/开放全文核实]`；Ramalingam & Vaswani (2013), *ACM POPL* `10.1145/2429069.2429100` `[仅摘要核实]` | `--inject-timeout-on=TOGGLE` 下 `trace.jsonl` 证实 `LED TOGGLE` 仅发 1 次；源码零出现通用重试循环重发非幂等指令（P0 红线） |
| **1000 次压测单调时钟 + 分位尾延迟统计**（`time.perf_counter()`、分母守恒、输出 P50/P95/P99） | Dean & Barroso (2013), *CACM*《The Tail at Scale》`10.1145/2408776.2408794`（$P=1-(1-p)^N$，1% 尾延迟经 100 次交互放大至 63.4%）`[仅摘要核实]` | 禁用 `time.time()`；`ok + fail + timeout + transport_err == 1000`；`min <= P50 <= P95 <= P99 <= max` 且同步输出失败/超时率 |
| **≥18 条黑盒边界用例 + 非侵入故障注入闭环**（`--inject-bug=range_upper` 对比基准态） | **ISO/IEC/IEEE 29119-4:2021 §5.2.3 & §5.2.8** `10.1109/IEEESTD.2021.9591574` `[仅摘要核实]`；Abboush et al. (2022), *Sensors* `10.3390/s22041360` `[仅摘要核实]` | 覆盖 `{99,100,60000,60001}` 与 `{63B,64B}` 边界；`bug_repro/` 与 `bug_fixed/` 双份原始 trace 闭环归档至 `DEFECT_POSTMORTEM.md` |
