# P02 学术背书与架构决策记录（ADR_ACADEMIC）

> 本表提炼自 `deepsearch_output/sections/P02.md`，完整 BibTeX 见 [refs.bib](refs.bib)。标注 `[仅摘要核实]` 的文献仅核实了官方摘要与元数据。

| 核心设计决策 | 权威标准条款 / 论文 DOI 背书 | 对应 P02 验收红线 |
| :--- | :--- | :--- |
| **1 ms Tick + TTC/TTH 协作式多速率调度与无符号回绕判时** | Phatrapornnant & Pont (2006, *IEEE TC*, `10.1109/TC.2006.29`) `[仅摘要核实]` 阐明 TTC 低释放抖动边界；Gendy & Pont (2008, *IEEE TII*, `10.1109/TII.2008.916053`) `[仅摘要核实]` 论证单处理器优先最大化协作任务比例。 | `(uint32_t)(now_ms - last_ms) >= period_ms` 防 32 位回绕；按键 `10 ms` / OLED `500 ms` / DHT11 `>= 2000 ms`；禁用 `HAL_Delay()`，18 ms 启动拉低非阻塞拆分；采样期 20 次切页漏响应 = 0。 |
| **DHT11 40-bit 短临界区超时保护与中断延迟隔离** | Aosong DHT11 Datasheet（`>= 18 ms` 启动、40-bit 约 4–5 ms、采样 `>= 1–2 s`）；ST PM0214（Cortex-M4 NVIC 12 周期入栈、`BASEPRI` 屏蔽）；Alonso et al. (2024, *Electronics*, `10.3390/electronics13091626`) `[仅摘要核实]` 硬件周期级无侵入中断延迟测量。 | 所有等待电平翻转的 `while` 强制微秒级超时退出（拔线 0 卡死）；串口 `SET INTERVAL < 2000` 强拒返 `ERR RANGE`；硬件层推荐 `BASEPRI` 放行 UART（86.8 µs/B 防 `ORE`）或 TIM IC+DMA；实板用 DWT/逻辑分析仪实测。 |
| **8 点滤波 + `0.1 ℃` 定点 `2.0 ℃` 施密特回差消抖** | IEC 62682:2022 / ANSI/ISA-18.2 `[仅摘要核实]` 强制死区消除抖动报警；Wang et al. (2016, *IEEE TASE*, `10.1109/TASE.2015.2471375`) `[仅摘要核实]` 指出抖动为报警过载首因；Wang et al. (2023, *IEEE TCST*, `10.1109/TCST.2023.3240020`) `[仅摘要核实]` 死区宽度与延迟权衡。 | ADC 8 点滤波映射 `150..450`（`int16_t`）；`temp_x10 >= th_x10` 触发、`temp_x10 <= th_x10 - 20` 解除；`Th=30.0 ℃` 下 `299→300` 触发、`299/281` 保持、`280` 解除，临界带 0 抖动。 |
| **连续 3 次失败进 `SENSOR_FAULT` 且全链路屏蔽旧值** | Attarha & Förster (2024, *IEEE Sensors J.*, `10.1109/JSEN.2024.3451349`) `[仅摘要核实]` 警示边缘节点冻结/旧值伪装致命风险；DHT11 手册（过快轮询返回缓存旧值）。 | 失败 1/2 次不报故障（成功即清零），第 3 次进 `SENSOR_FAULT`；OLED（`ERR / --.- C`）、串口（`STATE=FAULT`）与报警三端旧值泄漏 = 0；新校验通过读数方恢复。 |
