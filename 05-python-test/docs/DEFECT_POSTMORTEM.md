# 缺陷复盘 · 合法上界被拒绝

## 现象与定位

在项目根目录用相同解释器与用例运行以下两条命令。第一条预期退出 1，第二条退出 0。两份报告都标为 SIMULATED。

```powershell
python -m autotest run --mode sim --inject-bug=range_upper
python -m autotest run --mode sim --archive=bug_fixed
```

[失败报告](../evidence/sim/bug_repro/report.md) 记录 30 通过、1 失败、1 人工跳过。失败点为 `tests/test_device.py:48` 调用的第 9 行等值断言。相邻的 99、100、60001 和前导零组均通过。测试收到合法错误帧，设备错误拒绝闭区间端点，故归入 SUT_LOGIC。

|原始事件|escaped ASCII|hex|
|---|---|---|
|两次 #48 TX|`SET INTERVAL 60000\n`|`53455420494e54455256414c2036303030300a`|
|[注入 #48 RX](../evidence/sim/bug_repro/trace.jsonl#L48)|`ERR RANGE\n`|`4552522052414e47450a`|
|[复测 #48 RX](../evidence/sim/bug_fixed/trace.jsonl#L48)|`OK INTERVAL=60000\n`|`4f4b20494e54455256414c3d36303030300a`|
|[复测 #49 TX](../evidence/sim/bug_fixed/trace.jsonl#L49)|`GET INTERVAL\n`|`47455420494e54455256414c0a`|
|复测 #49 RX|`OK INTERVAL=60000\n`|`4f4b20494e54455256414c3d36303030300a`|

## 修复与复测

`src/autotest/transport/virtual.py:80–86` 在正常闭区间判定外提供受控变异。开启时另行拒绝 n == 60000，等价于把上界判错为 n >= 60000。关闭注入即恢复 100 ≤ n ≤ 60000，保留开关供复现。用例、期望、解析器与 P01 固件均未修改。`--archive=bug_fixed` 仅选择输出目录。

[复测报告](../evidence/sim/bug_fixed/report.md) 记录 31 通过、0 失败、1 人工跳过。#49 读回复核写入。[P01 子进程报告](../evidence/sim/p01_cli/report.md) 中同一上界节点也通过。两轮各 1000 次 STATUS 均成功，这个只读负载不触及区间判断，不能替代写边界回归。该实验为虚拟设备缺陷注入与移除，未据此认定真实固件曾有该缺陷。

硬件状态为 UNVERIFIED_HW，未实测（待硬件上板验收）。
