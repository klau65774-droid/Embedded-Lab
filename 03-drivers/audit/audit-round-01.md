# P03 独立红队审计报告（Round 1）

- **审计对象**：`03-drivers`（P03｜I²C 传感器驱动与 SPI Flash 数据记录仪）
- **审计基准**：`03_gemini_p01_p10_v2.md`（通用独立审核宪章 + P03 专项 8 大底层致命点与 v2 4 项高阶反例陷阱）
- **实跑与隐私核验**：已本机独立实跑 `build/M1_O2.exe`、`build/M2_O2.exe`、`build/M3_O2.exe`（全部退出码 0，输出与 `evidence/sim/M*_O2.log` 逐行一致）；全文扫描本机绝对路径与个人隐私 **0 命中**（符合 Rule #7）。

---

## 一、审核结论

**`APPROVED_WITH_FIXES`**

P03 核心算法与物理仿真器底座扎实：BME280 小端无符号移位防 UB、`scaled()` 防有符号右移定点补偿（黄金向量 `t_fine=128422, T=2508` 逐比特吻合）、W25Q 跨页拆写与双次 `0x06 (WREN)`、MISO 悬空 `10/1000 ms` 有限超时、16 B 显式序列化与第 7 字节断电恢复均已通过 `-O0/-O2` 实跑验证，且虚实边界诚实标注 `UNVERIFIED_HW`。但审计发现 **1 项 P0 级测试盲区（`hal_stub.c` 硬编码必错导致 `stm32/app_datalogger.c` 完整链路与 `hal_bus_port.c` 正常读写路径覆盖率为 0%）** 以及 **3 项 P1 级边界与安全缺陷**（`log_mount` 缺少 `seq` 单调递增校验、公有 `bme280_compensate_temp_int32` 超 20-bit `adc_T` 有符号溢出 UB、I²C `delay_ms` 无 `ctx` 致测量状态机假绿及运行期缺少 `HAL_BUSY` 自愈），须定向返工并补齐先红后绿复现证据后进入 Round 2 终审。

---

## 二、五维量化评分（总分 83 / 100）

| 维度 | 满分 | 得分 | 扣分项与精确依据 |
|---|---:|---:|---|
| **1. 需求与协议一致性** | 25 | **22** | **-2**：`storage/datalog.c:75–76`（`log_mount()`）直接用 `r.seq` 覆盖 `last_valid_seq`，未校验 `r.seq > log->last_valid_seq`，若分区存在非单调/回退序号槽位会导致 `next_seq` 倒退并产生重复序号。<br>**-1**：`drivers/bme280.c:59`（`bme280_compensate_temp_int32()`）与 `drivers/w25qxx.c:44, 76` 缺少公有入口参数范围/空指针校验。 |
| **2. 边界与异常安全** | 25 | **19** | **-3**：`drivers/bme280.c:59–68` 接受 `uint32_t adc_T` 但未限制 20-bit（`<= 0xFFFFFu`），传入超界值（如 `0xFFFFFFFFu`）时第 63 行 `magnitude * magnitude` 触发无符号 32 位回绕，第 64 行 `scaled()` 触发 C17 有符号 32 位整数溢出 UB。<br>**-2**：`stm32/hal_bus_port.c:14–19` 遇 STM32F4 `HAL_BUSY`（SDA 锁低）仅笼统返回 `BUS_IO`，且 `stm32/app_datalogger.c:16–25`（`logger_sample()`）运行期遇总线异常未联动 `hal_i2c_clear()` 尝试恢复。<br>**-1**：`drivers/w25qxx.c:60–74` 未对跨页写第二段发生 `W25Q_ERR_WEL` 或中途超时做回归验证；`w25q_read`/`w25q_write_bytes` 未拦截 `n > 0 && data == NULL`。 |
| **3. 架构与可移植性** | 20 | **19** | **-1**：`drivers/hal_bus.h:14` `hal_i2c_bus_t.delay_ms` 签名为 `void (*delay_ms)(uint32_t)`（缺少 `void *ctx`，与 `hal_spi_bus_t.delay_ms(void *, uint32_t)` 不对称），导致 `sim/mock_bme280.c:48` 无法在 `delay` 中推进虚拟时钟模拟 `0xF3` bit3 从测量中变为就绪。 |
| **4. 测试证据真实与完备度** | 20 | **14** | **-4（P0）**：`tests/hal_stub/hal_stub.c:24–61` 硬编码 `HAL_I2C_Mem_Read` 永远返回 `HAL_ERROR`、`HAL_SPI_Receive` 永远返回 `HAL_TIMEOUT`，导致 `stm32/app_datalogger.c:11–13`（`w25q_init` + `log_mount`）、`logger_sample():20–24`（采集 → 写 Flash）以及 `stm32/hal_bus_port.c` 全部 `HAL_OK` 读写路径覆盖率为 **0%**。<br>**-2**：缺少「先红后绿」失败复现日志，且缺少首槽半写入撕裂、连续双脏槽撕裂、非单调序号拦截与 `W25Q_ERR_WEL` 注入用例。 |
| **5. 工程可维护与答辩就绪度** | 10 | **9** | **-1**：`docs/ENGINEERING_TRACE.md` 推导清晰克制，但第 4 节未如实披露 `hal_stub.c` 仅测错误路径、未跑通 `logger_start` / `logger_sample` 成功链路这一测试盲区。 |
| **合计** | **100** | **83** | 核心 PC 驱动与物理 Flash 仿真通过率高，但 STM32 绑定层端到端验证存在 P0 空洞，且需封堵 3 项边界安全漏洞。 |

---

## 三、缺陷清单（P0 / P1 / P2）

### [P0-1 阻塞] `tests/hal_stub/hal_stub.c` 硬编码必错，`stm32/app_datalogger.c` 端到端链路与 `hal_bus_port.c` 正常读写路径覆盖率为 0%
- **位置**：`tests/hal_stub/hal_stub.c:24–81`、`stm32/hal_bus_port.c:4–20, 62–77`、`stm32/app_datalogger.c:4–25`
- **缺陷根因**：`hal_stub.c` 将 `HAL_I2C_Mem_Read` 写死为只断言 `addr == 0xee && reg == 0xd0` 并永远返回 `HAL_ERROR`，将 `HAL_SPI_Receive` 写死为永远返回 `HAL_TIMEOUT`。结果 `logger_start()` 走到第 10 行即失败返回，`w25q_init()`、`log_mount()`、`logger_sample()`（采集 → `INT16_MIN..INT16_MAX` 越界守卫 → `log_append` → `HAL_SPI_Transmit` 写 Flash → 满盘 `LOG_ERR_FULL`）以及 `hal_bus_port.c` 所有 `HAL_OK` 路径在全套测试中**一次都未运行过**。
- **可复现反例输入**：在 `hal_stub.c` 中挂载 `mock_bme280` 与 `mock_w25q` 作为底层 HAL 后端，通过 `board_i2c` + `board_spi` 调用 `logger_start(&logger, &pins, 0x76, 0, 2, NULL)` 并连续调用 `logger_sample()` —— 当前测试桩完全无法运行该链路。
- **修复要求**：
  - 将 `tests/hal_stub/hal_stub.c` 升级为可切换「故障注入模式 + 真实接入 `mock_bme280`/`mock_w25q` 的全链路正常模式」；
  - 端到端跑通 `logger_start()` → `logger_sample()`（含正常温度写入、负温写入、`temp` 超 `int16_t` 范围拒绝、写满返回 `LOG_ERR_FULL`、以及 `HAL_BUSY` 总线锁死自愈），同时保留原有 `NACK/STOP`、开漏恢复、I²C/SPI 超时与 `CS` 拉高断言。

### [P1-1 重要] `storage/datalog.c:75–76` `log_mount()` 未校验 `seq` 严格单调递增，且缺首槽/连续双脏槽撕裂边界测试
- **位置**：`storage/datalog.c:56–80`、`tests/test_datalogger.c:199–244`
- **缺陷根因**：`log_mount()` 读到有效槽位后直接执行 `log->last_valid_seq = r.seq; log->next_seq = log->last_valid_seq + 1;`，未校验 `r.seq > log->last_valid_seq`。若槽 0 为 `seq=50`、槽 1 为合法 CRC 但 `seq=10`（或重复 `seq=50`），`log_mount()` 会把 `next_seq` 倒退回 `11`（或 `51`），破坏日志单调递增不变式并产生重复序号。此外测试未覆盖「空分区首槽（地址 0）即为半写入脏槽」与「尾部连续 2 个半写入脏槽」。
- **可复现反例输入**：
  1. 槽 0 写入有效 `seq=50`，槽 1 写入合法 CRC 但 `seq=10`，调用 `log_mount()` → 当前 `log.last_valid_seq == 10, log.next_seq == 11`（预期将槽 1 判为损坏槽位、`corrupt_cnt == 1`、保持 `last_valid_seq == 50, next_seq == 51`）。
  2. 空分区槽 0 仅写前 7 字节断电，重启挂载 → 验证 `corrupt_cnt == 1, last_valid_seq == 0, next_seq == 1, write_addr == 16`。
- **修复要求**：
  - 在 `log_mount()` 中增加单调性检查：若 `r.seq <= log->last_valid_seq`，按损坏槽位处理（累加 `corrupt_cnt`、记录 `last_corrupt_addr`、触发 `report` 回调）并保持 `last_valid_seq` / `next_seq` 不倒退。
  - 在 `tests/test_datalogger.c` 补齐「非单调序号拦截」「首槽 7 B 撕裂」「尾部连续 2 槽撕裂」回归用例，并先留存修复前非单调序号倒退的失败复现日志。

### [P1-2 重要] `drivers/bme280.c:59–68` 公有补偿函数未限制 20-bit `adc_T` 触发有符号溢出 UB + `drivers/w25qxx.c` 缺少空指针与 `W25Q_ERR_WEL` 回归覆盖
- **位置**：`drivers/bme280.c:59–68`、`drivers/w25qxx.c:44–98`、`tests/test_datalogger.c`
- **缺陷根因**：
  1. `bme280_compensate_temp_int32(bme280_t *d, uint32_t adc_T)` 作为头文件公有接口未对 `adc_T` 做 20-bit 截断/上限防呆（`adc_T & 0xFFFFFu` 或显式钳位）；传入 `adc_T = 0xFFFFFFFFu` 时，第 63 行 `magnitude * magnitude` 触发 32 位无符号乘法溢出截断，第 64 行 `scaled(x, d->dig_T2, 2048)` 内部 `(x / 2048) * 26435` 超出 `INT32_MAX` 触发 C17 有符号整数溢出 UB。
  2. `w25q_read()` / `w25q_write_bytes()` 未检查 `n > 0 && !data`；`drivers/w25qxx.c:71` 的 `W25Q_ERR_WEL` 分支在全套测试中 0% 覆盖（未测试写保护芯片或 WEL 无法置位时驱动能否在跨页第二段安全中止并返回 `W25Q_ERR_WEL`）。
- **可复现反例输入**：
  1. 直接调用 `bme280_compensate_temp_int32(&d, 0xFFFFFFFFu)`（配合 `-fsanitize=undefined` 或手动边界验证）触发溢出 UB。
  2. 在 `mock_w25q` 注入「写保护/WEL 不可置位」故障后调用 `w25q_write_bytes()`，验证返回 `W25Q_ERR_WEL` 且无写操作发生。
- **修复要求**：
  - 在 `bme280_compensate_temp_int32()` 入口显式限定 `adc_T &= 0xFFFFFu;`（20-bit 硬件寄存器有效位宽），并检验 `d != NULL`；同时对 `bme280_init`/`bme280_sample`/`w25q_read`/`w25q_write_bytes` 补齐必要空指针检查。
  - 在 `sim/mock_w25q.c` 增加 `wel_blocked`（模拟硬件写保护/WEL 无法置位）故障开关，在 `test_datalogger.c` 覆盖 `W25Q_ERR_WEL` 与超 20-bit `adc_T` 防护断言。

### [P1-3 重要] `hal_i2c_bus_t.delay_ms` 缺 `ctx` 致 `mock_bme280` 无法模拟动态测量就绪 + STM32 运行期缺少 `HAL_BUSY` 总线自愈
- **位置**：`drivers/hal_bus.h:14`、`sim/mock_bme280.c:48`、`stm32/hal_bus_port.c:14–19, 59`、`stm32/app_datalogger.c:16–25`
- **缺陷根因**：
  1. `hal_i2c_bus_t.delay_ms` 未传 `void *ctx`（与 `hal_spi_bus_t.delay_ms(void *, uint32_t)` 不一致），导致 `mock_bme280.c:48` 只能写成空函数，无法在延迟后自动清除 `0xF3` bit0（校准复制中）与 bit3（测量中），使得 `bme280_init` 与 `bme280_sample` 的“先忙后就绪”轮询路径从未被真实测过。
  2. `stm32/hal_bus_port.c:14–19` 未区分 `HAL_BUSY`（STM32F4 I²C 常见锁死态），且 `logger_sample()` 遇 `BUS_TIMEOUT`/`BUS_STUCK` 未调用 `hal_i2c_clear()` 尝试自愈并重试一次。
- **可复现反例输入**：在 `mock_bme280` 中设 `0xF3` bit3 在 3 ms 后清零（模拟真实 BME280 测量耗时），观察 `bme280_sample()` 轮询次数与延迟推进；并在运行期注入 SDA 锁低后调用 `logger_sample()` 验证自动触发 `hal_i2c_clear()` 恢复。
- **修复要求**：
  - 将 `hal_i2c_bus_t.delay_ms` 统一为 `void (*delay_ms)(void *, uint32_t)`；在 `mock_bme280.c` 实现测量忙倒计时并在 `test_datalogger.c` 验证“先忙 3 ms 后成功读出温度”路径。
  - 在 `stm32/hal_bus_port.c` 中将 `HAL_BUSY` 显式映射为 `BUS_STUCK`（或先检总线电平），在 `logger_sample()` 遇 `BUS_STUCK`/`BUS_TIMEOUT` 时自动调用一次 `hal_i2c_clear()` 后重试采样，并在 `hal_stub.c` 中实测该自愈路径。

---

## 四、模拟 vs 实物诚实边界核查表

诚实边界整体合格，无模拟冒充实测行为（`README.md`、`ACCEPTANCE_REPORT.md`、`REGISTER_NOTES.md`、`LOGIC_ANALYZER_GUIDE.md`、`ENGINEERING_TRACE.md` 均显式标注 `UNVERIFIED_HW`）。

| 验收项目 | 当前验证环境 | 真实状态 | 备注与待补事项 |
|---|---|---|---|
| BME280 黄金向量（`t_fine=128422, T=2508`）、负温、错误 ID、NACK/STOP、9-SCL Bus Clear | PC (`M1–M3`, `-O0/-O2`) | **PC 已验证** | 需补超 20-bit `adc_T` 防溢出与动态 `0xF3` 忙→就绪轮询 |
| W25Q 跨页 `0x00F8+16B` 双次 `0x06` WREN、页回绕、AND 约束、4 KB 擦除、MISO `0xFF` 超时 | PC (`M1–M3`, `-O0/-O2`) | **PC 已验证** | 需补 `W25Q_ERR_WEL` 与空指针防呆测试 |
| 16 B 显式序列化、300 条跨 19 页 2 扇区比对、正常重启、第 7 B 半写入恢复、1-bit CRC、满盘不覆盖 | PC (`M2–M3`, `-O0/-O2`) | **PC 已验证** | 需补非单调 `seq` 拦截、首槽/双脏槽撕裂与先红后绿失败日志 |
| `stm32/app_datalogger.c` + `stm32/hal_bus_port.c` 端到端正常读写与 `HAL_BUSY` 运行期自愈 | PC HAL 桩 (`M3`) | **UNVERIFIED（当前覆盖率 0%）** | **本轮返工 P0 必补** |
| STM32F407 真板编译烧录、BME280/W25Q 实物通信、逻辑分析仪 I²C/SPI 抓波、真实掉电撕裂 | STM32F407 实物板 | **`UNVERIFIED_HW`** | 待硬件上板验收 |

---

## 五、给 Codex 的定向返工提示词（可直接复制投喂）

```markdown
【P03 定向返工任务 — Round 1 红队缺陷精准修复与先红后绿复测】
项目目录：`03-drivers`（请先完整阅读 `audit/audit-round-01.md`）。

请严格遵守全局工程宪章，特别强调：
- **Rule #6**：完成修改与测试后直接交付原始编译与测试日志，**绝对禁止自行撰写代码审核报告或给分**；由独立审计官进行 Round 2 终审。
- **Rule #7**：所有源码、文档与日志严禁写入本机绝对路径或个人隐私信息，一律使用项目相对路径。

请仅做以下 5 项最小精准修复与回归测试，不要破坏已通过的核心算法与物理仿真器：

1. **先红后绿失败复现（修复生产代码前执行）**：
   - 在修改 `storage/datalog.c` 与 `drivers/bme280.c` 之前，编写并运行最小复现用例，把原始失败现场保存到 `evidence/sim/p03_fail_repro.log`，真实记录：(a) `log_mount()` 遇到槽 0 `seq=50` + 槽 1 合法 CRC 但 `seq=10` 时将 `next_seq` 倒退为 `11` 的失败现象；(b) `bme280_compensate_temp_int32()` 传入超 20-bit `adc_T`（未掩码）越界异常表现。

2. **修复 P0-1（打通 `hal_stub.c` 对 `stm32/app_datalogger.c` 与 `hal_bus_port.c` 全链路端到端验证）**：
   - 升级 `tests/hal_stub/hal_stub.c`：保留原有错误注入测试（NACK/STOP、开漏重初始化、I²C/SPI 超时、CS 拉高），同时将 `HAL_I2C_Mem_Read/Write` 与 `HAL_SPI_Transmit/Receive` 桥接到 `mock_bme280` 与 `mock_w25q`，完整跑通 `logger_start()` → 多次 `logger_sample()`（含正常温、负温、超 `int16_t` 范围拒绝、写满返回 `LOG_ERR_FULL`）以及 `HAL_BUSY` 总线锁死自愈链路。

3. **修复 P1-1（`log_mount()` 强制 `seq` 严格单调递增 + 首槽/连续双脏槽撕裂回归）**：
   - 修改 `storage/datalog.c`：`log_mount()` 读到 `SLOT_VALID` 后，若 `r.seq <= log->last_valid_seq`，必须视为异常损坏槽位（累加 `corrupt_cnt`、更新 `last_corrupt_addr`、触发 `report` 回调）并保持 `last_valid_seq`/`next_seq` 不倒退。
   - 在 `tests/test_datalogger.c` 补齐 3 组断言：(a) 非单调序号拦截（槽 0 `seq=50` + 槽 1 `seq=10` → 保持 `next_seq=51, corrupt_cnt=1`）；(b) 空分区首槽（地址 0）7 B 半写入撕裂恢复（`corrupt_cnt=1, next_seq=1, write_addr=16`）；(c) 尾部连续 2 槽半写入撕裂恢复（`corrupt_cnt=2, next_seq=last_valid_seq+1`）。

4. **修复 P1-2（`bme280_compensate_temp_int32()` 20-bit 掩码防溢出 + `w25q` 空指针与 `W25Q_ERR_WEL` 覆盖）**：
   - 修改 `drivers/bme280.c`：在 `bme280_compensate_temp_int32()` 中对 `adc_T &= 0xFFFFFu;` 限制 20-bit 有效位宽并检查 `d != NULL`；对 `bme280_init`/`bme280_sample` 与 `drivers/w25qxx.c` 中 `w25q_read`/`w25q_write_bytes` 补齐空指针防呆（`!d || (n && !data)` 返回对应错误码）。
   - 在 `sim/mock_w25q.h/.c` 增加 `wel_blocked` 故障开关（模拟写保护使 `0x06` 无法置位 WEL），并在 `tests/test_datalogger.c` 补齐 `W25Q_ERR_WEL`、空指针拦截及 `adc_T = 0xFFFFFFFFu` 防溢出断言。

5. **修复 P1-3（统一 `hal_i2c_bus_t.delay_ms(void *, uint32_t)` + 动态测量忙轮询 + STM32 运行期 `HAL_BUSY` 自愈）**：
   - 修改 `drivers/hal_bus.h`、`drivers/bme280.c`、`sim/mock_bme280.c`、`stm32/hal_bus_port.c`：将 `hal_i2c_bus_t.delay_ms` 统一为 `void (*delay_ms)(void *, uint32_t)`；在 `mock_bme280.c` 中实现 `0xF3` bit0/bit3 忙倒计时，并在 `test_datalogger.c` 验证“先忙 3 ms、轮询推进后成功读出”路径。
   - 修改 `stm32/hal_bus_port.c` 与 `stm32/app_datalogger.c`：将 `HAL_BUSY` 显式映射为 `BUS_STUCK`，在 `logger_sample()` 遇 `BUS_STUCK`/`BUS_TIMEOUT` 时自动调用一次 `hal_i2c_clear()` 并重试采样一次，在 `hal_stub.c` 中实测该自愈路径。

6. **更新 `docs/ENGINEERING_TRACE.md`、重跑双优化级别全量验收**：
   - 同步更新 `docs/ENGINEERING_TRACE.md`（补充上述修复的行号推演、先红后绿对比表与新的 HAL 端到端测试边界）。
   - 重新运行 `python tests/run_acceptance_sim.py --stage 3`（`-g -O0` 与 `-O2` 零警告通过），保存原始日志到 `evidence/sim/` 并同步更新 `docs/ACCEPTANCE_REPORT.md`（继续保持所有硬件项 `UNVERIFIED_HW` 诚实标注）。
```

---

## 六、给本人的 3 道硬核答辩追问

1. **为什么 `drivers/bme280.c:53–68` 自己写了一个 `scaled(x, y, scale)` 函数，而不是像 Bosch 官方数据手册示例代码那样直接写 `(x * dig_T2) >> 11`？**
   - 追问点：在 C17 标准里，对有符号负数做右移 `>>` 属于什么行为（implementation-defined 还是 UB）？`scaled()` 里为什么末尾要减去 `(tail % scale < 0)`？当输入 `adc_T = 519888` 与负温 `adc_T = 400000` 时，截断向零（C 除法）与向下取整（数学 `floor` / 算术右移）会差几个 LSB？
2. **在 `drivers/w25qxx.c:60–98` 中，从 `0x00F8` 跨页写入 16 字节时，为什么第二段写 `0x0100` 之前必须重新发一次 `0x06 (WREN)`，而且每次发完 `0x06` 后还要再读一次 `0x05` 校验 `WEL (bit1)`？**
   - 追问点：如果在真实 W25Q128 上漏发第二次 `0x06`，第二页数据会发生什么现象？如果在 `0x05` 轮询期间 SPI 的 MISO 引脚物理断线（浮空上拉读回全 `0xFF`），你的代码是怎么避免死机的，超时下限为什么设成 `10 ms`（编程）和 `1000 ms`（擦除）？
3. **在 `storage/datalog.c:37–80` 中，16 字节日志记录为什么不能直接 `struct __attribute__((packed))` 强转指针刷到 Flash，且遇到第 7 字节断电的半写入脏槽时为什么不能“原地覆盖重用该槽位”？**
   - 追问点：NOR Flash 的物理编程特性（`1→0` 按位与、擦除最小粒度为 4 KB 扇区）决定了什么？如果强行覆盖脏槽或擦除当前扇区，会发生什么后果？重启扫描为什么必须保证 `next_seq = last_valid_seq + 1` 且不能倒退？
