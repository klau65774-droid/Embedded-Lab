# P03 学术背书与架构决策映射（ADR_ACADEMIC）

> 诚实核实声明：下表学术论文均标注 `[仅摘要核实]`，官方芯片手册与总线标准标注 `[官方标准/开放全文核实]`；完整 BibTeX 见 [refs.bib](refs.bib)。

| 核心设计决策 | 权威标准条款 / 论文 DOI 背书 | 核实状态 | 对应 P03 验收红线 |
| :--- | :--- | :--- | :--- |
| **16 B 定长顺序追加（跳过通用 FS）** | Dai et al. (2004, SenSys, `10.1145/1031495.1031516`); Tsiftes et al. (2009, IPSN, IEEE `5211918`); Kachman et al. (2025, JLPEA, `10.3390/jlpea15020022`) | `[仅摘要核实]` | 16 B 显式序列化无 Padding，整除 256 B 页/4 KB 扇区；写前 `0xFF` 预检；写满返回 `LOG_ERR_FULL` 不覆写第 0 扇区。 |
| **256 B 跨页拆分 + 每页重发 WREN + BUSY 超时** | Winbond W25Q128JV Rev. F (`p03_winbond2018w25q128jv`: `0x02` 回绕、`0x06` WEL 自动清零、`tPP<=3ms`、`tSE<=400ms`) | `[官方标准/开放全文核实]` | `0x00F8` 写 16 B 跨页时不污染 `0x0000`；每页前重发 `0x06`；MISO 恒 `0xFF` 时超时返回 `W25Q_ERR_TIMEOUT`。 |
| **PC 物理级 NOR 仿真器 + 半写入跳过** | Loeck et al. (2026, SenSys `vflashsim`, `10.1145/3774906.3802793`) | `[仅摘要核实]` | `mock_w25q.c` 严格仿真 `mem[i] &= data[i]`、256 B 回绕与第 7 B 断电；重启跳过脏槽且 `next_seq = last_valid_seq + 1`。 |
| **BME280 裸寄存器 + 32 位定点补偿** | Bosch BME280 Datasheet Rev. 1.23 (`p03_bosch2022bme280`: `0xD0=0x60`, `dig_T1` `u16`, `dig_T2/T3` `i16`) | `[官方标准/开放全文核实]` | 小端先转无符号移位防 UB；官方测试向量精确输出 `t_fine=128422`、`temp_c_x100=2508`（0 误差）。 |
| **I²C 超时 + NACK 判据 + 9-SCL Bus Clear** | NXP UM10204 Rev. 7.0 §3.1.16 (`p03_nxp2021um10204`); Albalooshi et al. (2023, IEEE Access, `10.1109/ACCESS.2023.3262410`) | `[官方标准/开放全文核实]` / `[仅摘要核实]` | 事务带有限超时；错误地址第 9 SCL 检出 NACK 后立即 `STOP`；`SDA` 锁低时切开漏 GPIO 发 ≤9 个 `SCL` + `STOP`。 |

## 理论边界备忘
- 首版写满停写无 GC/磨损均衡；容量扩至 MB 级需改用“全 `0xFF` 谓词二分查找 $O(\log N)$ + 尾部回溯”。
- 9-SCL Bus Clear 仅解从机拉低 `SDA` 软锁死，无法解 `SCL` 锁死或硬件 SEL；CRC16 仅检错不防恶意篡改。
