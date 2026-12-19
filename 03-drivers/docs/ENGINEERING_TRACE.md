# P03 工程依据与可复算结果

行号指当前 P03 目录内实现。数字为规格算式或 PC 断言，硬件状态统一为 **UNVERIFIED_HW，未实测（待硬件上板验收）**。

## 1. 小端校准与定点温度

- sim/mock_bme280.c:74 mock_bme_init 提供 70 6B、43 67、18 FC。drivers/bme280.c:3 le16 与 :8 signed_le 先将高字节转 uint16_t 再左移 8 位拼低字节。整数提升后高项最大 255×256=65280，在目标 32 位 int 范围内。0x6B70=27504，0x6743=26435，0xFC18=64536，64536−65536=−1000。负数不参与左移。
- drivers/bme280.c:25 bme280_init 校验 ID 和校准复制状态。:71 bme280_sample 对 7E ED 00 取高 20 位，126×4096+237×16+0=519888。
- :53 scaled 令 x=q·s+r，结果为 q·y+floor(r·y/s)。C 除法向零截断，负余数再减 1。最大余项乘积 16383×32768=536838144，平方最大 65535²=4294836225，后者采用 uint32_t。这样保留 Bosch 算法每次移位的取整位置。
- :59 bme280_compensate_temp_int32 对冻结向量得到下表。tests/test_datalogger.c:14 sensor_test 同时断言负温输入 400000 得到 t_fine=−64736、T=−1264。

| 中间量 | 运算 | 结果 |
|---|---|---:|
| var1 | floor((64986−55008)×26435/2048) | 128793 |
| 平方项 | floor((32493−27504)²/4096)=floor(24890121/4096) | 6076 |
| var2 | floor(6076×(−1000)/16384) | −371 |
| t_fine | 128793−371 | 128422 |
| T | floor((128422×5+128)/256)=floor(642238/256) | 2508 |

## 2. 跨页、WEL 与超时

drivers/w25qxx.c:77 w25q_write_bytes 在第一条 PP 前检查全部目标字节。段长 min(remaining,256−addr%256)。248 起写 16 B 时，首段 min(16,8)=8，次段 min(8,256)=8。:61 modify 每段执行就绪检查、06、05 验 WEL、02 和 05 等待。擦除 :102 w25q_erase_sector 同样独立发 06。

sim/mock_w25q.c:21 transaction 以 (addr & ~255) | ((addr+i) & 255) 定位。单指令第 9 字节写入 (248+8)%256=0。模拟器在接受写擦后清 WEL，忙时拒绝下一写，忙结束仍为 0。不重发 06 时下一页保持 FF。tests/test_datalogger.c:61 flash_test 直接调用裸事务证明回绕、丢写和 0xAA & 0x55=0，再验证驱动两段 PP、两次 WREN、虚拟 BUSY 共 2×3=6 ms。

drivers/w25qxx.c:12 w25q_wait_ready 检查 0xFF & 1=1，采用无符号时差和次数双限。初读加每 1 ms 再读一次，10+1=11 次或 1000+1=1001 次后报 W25Q_ERR_TIMEOUT。10>3、1000>400，单位 ms。实板还受阻塞传输耗时和 tick 粒度影响，虚拟时间不能当作最坏实测延迟。

## 3. 16 B 编码与恢复

storage/datalog.h:8 static_assert 约束字节数组。storage/datalog.c:27 log_encode 按 2+4+4+2+2+2=16 编码，:4 log_crc16 覆盖前 14 B。每页 256/16=16 条，每扇区 4096/16=256 条。tests/test_datalogger.c:139 expected 使用独立逐位 CRC 和除法拆字节，:164 roundtrip 比对 300×16=4800 B。

storage/datalog.c:37 log_read 与 :56 log_mount 的循环入口保持 next_seq=last_valid_seq+1。初始值分别为 1 和 0。

| 读取分类 | 地址操作 | 序号操作 |
|---|---|---|
| SLOT_VALID 且 seq 大于 last | 前进 16 | last 取本条 seq，next 取 last+1 |
| SLOT_CORRUPT_TORN 或序号倒退、重复 | 记录地址、计数加一、前进 16 | 两值不变 |
| SLOT_EMPTY | 停在此槽 | 两值不变 |
| SLOT_IO | 挂载失败，禁止追加 | 不将通信失败当作空槽 |
| 分区末尾 | STORAGE_FULL，停止 | 不回绕 |

:82 log_append 在写入和回读一致后推进。tests/test_datalogger.c:199 torn 先写 50×16=800 B，再写 7 B 后断电，剩余 9 B 保持 FF。该样本 CRC 不符，扫描跳到 800+16=816，仍用 50+1=51。再次挂载恢复 52。:226 corruption 翻转 (37−1)×16+10=586 处一位，坏槽起点 576。:246 full 写满 2×256=512 槽再比较首 4096 B。恢复依赖无空洞追加约定，CRC 碰撞或整槽变为 FF 超出此保证。

## 4. 模型覆盖和物理边界

- sim/mock_w25q.c:21 transaction 与 :4 mock_power_on 仅保留已按位与的前 N 字节，掉电丢失易失状态。N=7 是可重复的故障模型。3/400 ms 由 :14 delay 推进。真实页缓存提交顺序、欠压下的位分布、邻页扰动、擦除中断、保护位、磨损及数据保持均待硬件确认。
- drivers/hal_bus.c:3 hal_i2c_clear 在 SDA 释放后生成 STOP。最多 9×2 个脉冲半周期，另有初始释放和 STOP 序列。sim/mock_bme280.c:42 drive 统计脉冲，:4 transfer 模拟地址错误的 STOP。该模型只模拟所需寄存器，不模拟模拟前端、真实转换时间或时钟伸展。
- stm32/hal_bus_port.c:4 transfer、:23 gpio_mode、:43 drive、:65 transaction 与 stm32/app_datalogger.c:16 logger_sample 由 PC 桩参与构建。7 位 0x77×2=0xEE。实物的上拉、复用恢复、第 9 位 NACK 与 STOP、时钟、片选、温度精度、跨页及断电数据均需按 LOGIC_ANALYZER_GUIDE.md 上板检查。

## 5. 第一轮定向返工的四项复现

| 复现项 | 修前实测 FAIL | 根因与修后代码位置 | 修后实测 PASS |
|---|---|---|---|
| A 启动链路 | start=2，SPI 调用 0，未挂载，sample=31 | 原 tests/hal_stub/hal_stub.c:24–34 固定读错误、写超时，无法通过 ID 校验。现 :70 mem_access 转交寄存器模型，:121 exchange、:128 HAL_SPI_Transmit、:142 HAL_SPI_Receive 转交 NOR 模型 | start=0，SPI 调用 17，已挂载，sample=0，next=2 |
| B 序号回退 | 合法 CRC 的 50→10 导致 last=10、next=11、坏槽 0 | storage/datalog.c:56 log_mount 原先只处理编码损坏，:69 增加 r.seq ≤ last_valid_seq 检查，:70–73 报告并跳过 | last=50、next=51、坏槽 1 |
| C ADC 越界 | FFFFFFFF 得到 511948，低 20 位得到 73 | drivers/bme280.c:59 bme280_compensate_temp_int32 原先直接移位，输入高位破坏 20 位运算范围。:61 先与 0xFFFFF，契约见 drivers/bme280.h:16–17 | 同一校准条件下两者均为 73 |
| D 运行期忙 | rc=1，尝试 1 次，SDA 未释放 | stm32/hal_bus_port.c:4 transfer 原先将 HAL_BUSY 归入 BUS_IO，:14 单独映射。stm32/app_datalogger.c:16 logger_sample 原先直接返回错误，:22–26 仅遇 BUS_BUSY 时清总线并重试一次 | rc=5 即 BUS_BUSY，尝试 2 次，SDA 已释放 |

[修前原始日志](../evidence/sim/p03_fail_repro.log) 与 [修后同组日志](../evidence/sim/p03_fixed_repro.log) 使用同一 tests/p03_repro.c 和编译选项。四个判据分别见第 37、52、61、71 行。修前先运行再改业务代码，两个程序退出码依次为 4、0。

### 应用、HAL 和模拟器的调用关系

stm32/app_datalogger.c:4 logger_start 通过板级适配调用 bme280_init、w25q_init 和 log_mount。tests/hal_stub/hal_stub.c:109 HAL_GPIO_WritePin 维护 CS 区间，命令与数据在一次片选内组合。06、20 无数据阶段，发送命令后即可执行。:45 HAL_Delay 同步推进两个模型，:37 take 支持定次或持续故障。复现 A 用 0x77 匹配旧桩的固定地址，完整回归在 :182 hal_stub_test 明确选 0x76 并用 0x77 测 NACK。

:182 hal_stub_test 先写 18×16=288 B，保留 NOR 内容，重置 Flash 易失状态并创建新的 logger_t。再次初始化后第 19 条写到 288。:148 check_record 经 log_read 核对序号、时间戳、温度和 flags。前 18 条温度为 2508，第 19 条切换 ADC 后为 −1264。:155 busy_test 将 SDA 置低，单次 BUSY 后恢复并仅写第 20 条。持续 BUSY 只尝试 1+1 次，程序计数不增长。总线已空闲时 drivers/hal_bus.c:3 hal_i2c_clear 可直接返回。复现 D 在 tests/p03_repro.c:11 拦截写操作注入持续 HAL_BUSY，使用已挂载的独立分区避免 A 的失败遮蔽 D。

### 新增边界与可复算结果

- tests/test_datalogger.c:265 nonmonotonic 将 10 和重复的 50 放在第 50 条之后，单槽 CRC 均有效，扫描跳过两槽并在 (50+2)×16=832 追加 51。单槽 log_read 不掌握前序信息，语义检查由 log_mount 负责。
- :287 tear_and_reboot、:301 torn_boundaries 验证 0 地址撕裂后保留脏槽，从 16 写序号 1。两个有效槽后连续两次断电形成地址 32 和 48 的坏槽，(2+2)×16=64 续写 3，前 64 B 不变。
- drivers/hal_bus.h:14 delay_ms 传递设备上下文。sim/mock_bme280.c:52 delay 按倒计时清除 0xF3 的 bit0 和 bit3。tests/test_datalogger.c:330 adc_and_status 使用 3 ms 复制和 14 ms 测量，忙读次数为 3 和 14−10=4，虚拟时间 3+10+10+4=27 ms。
- 复现 C 选 T1=27504、T2=100、T3=0，避免修前溢出影响对比。:330 adc_and_status 另用冻结校准参数验证 0 和 1048575 的 t_fine 分别为 −721301 和 960246，T 分别为 −14088 和 18755。4294967295 & 1048575 = 1048575。
- drivers/w25qxx.c:46、:79 在总线访问前拒绝非零长度空缓冲。sim/mock_w25q.c:45 控制 WREN 是否置位，drivers/w25qxx.c:61 modify 检查 WEL。tests/test_datalogger.c:351 flash_guards 断言 2 次使能失败后 PP=0、SE=0，撤除故障后可写。

完整证据见 [验收报告](ACCEPTANCE_REPORT.md)。真实硬件均为 UNVERIFIED_HW，未实测（待硬件上板验收）。
