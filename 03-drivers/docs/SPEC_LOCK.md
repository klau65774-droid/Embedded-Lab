# P03 规格冻结文档（SPEC_LOCK）— `03-i2c-spi-datalogger`

> 本文件冻结 `03-i2c-spi-datalogger`（STM32F407 + BME280 I²C + W25Q64/128 SPI 数据记录仪）的硬性工程规格。后续实现与审核严禁擅自更改寄存器地址、指令码、页/扇区几何参数、记录字段偏移或写满策略。

## 1. 目标平台与抽象边界
- **目标硬件**：STM32F407 + BME280 (I²C) + W25Q64/W25Q128 (SPI) + 逻辑分析仪。
- **总线抽象**：`hal_i2c_bus_t` 与 `hal_spi_bus_t`，底层驱动与日志引擎与 MCU HAL 解耦。
- **验证策略**：PC 端构建高保真 `sim/mock_bme280.c` + 物理级 `sim/mock_w25q.c`（强制模拟 `1→0` 按位与、256 B 页回绕、4 KB 扇区擦除、第 $N$ 字节断电半写入）先完成 100% 确定性验证，再提供 STM32 HAL 绑定。

## 2. BME280 裸寄存器驱动规格（禁用第三方库）
- **Chip ID 校验**：读取寄存器 `0xD0`，必须等于 `0x60`（排除误接 BMP280 `0x58` 或接线故障）。
- **温度校准参数（小端序，先转 `uint16_t` 移位规避有符号左移 UB）**：
  - `dig_T1`：`uint16_t`，寄存器 `0x88–0x89`
  - `dig_T2`：`int16_t`（有符号），寄存器 `0x8A–0x8B`
  - `dig_T3`：`int16_t`（有符号），寄存器 `0x8C–0x8D`
- **原始温度与补偿**：配置 forced/normal 模式读取 20-bit `adc_T`（`0xFA–0xFC`）；严格按 Bosch BME280 Rev. 1.23 实现 32 位定点 `bme280_compensate_temp_int32()`（返回 `0.01 °C` 单位）。
- **官方黄金测试向量**：`dig_T1=27504`, `dig_T2=26435`, `dig_T3=-1000`, `adc_T=519888` → `t_fine=128422`, `T=2508`（`25.08 °C`），误差必须为 0。
- **I²C 故障恢复**：每次事务带有限超时，检测第 9 SCL 周期 NACK 后立即发 `STOP` 返回错误码；总线 `SDA` 锁低时按 NXP UM10204 Rev. 7.0 第 3.1.16 节发送最多 9 个开漏 `SCL` 脉冲 + 手动 `STOP`。

## 3. W25Q64 / W25Q128 底层驱动规格
- **标准 SPI 指令**：
  - `0x9F`：读 JEDEC ID，校验 Winbond `0xEF` 及容量码 `0x17`（64Mb）/ `0x18`（128Mb）。
  - `0x06`：Write Enable（WEL 位在每次 Page Program / Sector Erase 后硬件自动清零）。
  - `0x05`：Read Status Reg-1 轮询 `BUSY`（S0）位，**必须带有限超时计数**（防 MISO 悬空全 `0xFF` 死循环；$T_{\text{prog\_to}} \ge 10\text{ ms} > 3\text{ ms}$，$T_{\text{erase\_to}} \ge 1000\text{ ms} > 400\text{ ms}$）。
  - `0x03`：Read Data；`0x02`：Page Program（256 B 页边界）；`0x20`：4 KB Sector Erase。
- **跨页写入保护**：`w25q_write_bytes(addr, buf, len)` 自动按 256 B 页边界拆分多次 `0x02`，**每段写入前均重新发送 `0x06 (WREN)` 并轮询 `BUSY` 清零**；写前强制检查目标区全 `0xFF`。

## 4. 定长日志格式与断电恢复规格
- **记录布局（固定 16 字节，显式序列化 + `static_assert(sizeof(...) == 16)`，天然整除 256 B 页与 4096 B 扇区）**：
  | 偏移 | 字段 | 类型 | 说明 |
  | :--- | :--- | :--- | :--- |
  | 0–1 | `magic` | `uint16_t` | 魔数 `0xA55A` |
  | 2–5 | `seq` | `uint32_t` | 单调递增序号，从 1 开始 |
  | 6–9 | `timestamp_s` | `uint32_t` | 采样时间标记 |
  | 10–11 | `temp_c_x100` | `int16_t` | 补偿后温度 ×100 |
  | 12–13 | `flags` | `uint16_t` | 预留/状态位 |
  | 14–15 | `crc16` | `uint16_t` | CRC16-CCITT 覆盖前 14 字节 |
- **启动扫描恢复**：全 `0xFF` 视为空闲写起点；非全 `0xFF` 但 `magic`/`crc16` 非法判定为半写入/损坏槽位，记录地址、累加损坏计数并**跳过该槽位**继续找下一个全 `0xFF` 槽位，`next_seq = last_valid_seq + 1`（绝不归零、绝不覆写历史区）。
- **写满策略**：写满预设日志扇区后置 `STORAGE_FULL` 并返回 `LOG_ERR_FULL`，停止写入，严禁擦除第 0 扇区回绕覆盖。

## 5. 核心验收清单（6 项必测）
1. BME280 官方测试向量逐比特精确一致；
2. 连续写入并逐条读回比对 ≥ 120 条记录（跨越多个 256 B 页与 4 KB 扇区）；
3. 模拟正常断电重启准确恢复 `last_valid_seq` 与写指针并续写；
4. 模拟第 7 字节断电制造半写入槽位，重启跳过脏槽、报告异常计数且 `next_seq = last_valid_seq + 1`；
5. 人为翻转已存记录 1 bit 破坏 CRC，读回精准定位损坏记录序号；
6. 写满边界返回 `LOG_ERR_FULL` 且第 0 扇区历史数据 0 字节被改写。
