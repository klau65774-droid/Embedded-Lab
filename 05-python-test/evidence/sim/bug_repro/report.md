target_mode: SIMULATED  
Mode: SIMULATED  
backend: VirtualDeviceTransport  
UNVERIFIED_HW，未实测（待硬件上板验收）

# P05 / P01

pytest · passed 30 / failed 1 / skipped 1 · exit 1

人工拔插 manual_hw · skipped

运行故障 · —

| pytest | outcome | phase / fault |
|---|---|---|
| test_01_connect | passed |  |
| test_02_status | passed |  |
| test_03_on_loop | passed |  |
| test_04_off_loop | passed |  |
| test_05_toggle | passed |  |
| test_06_interval[below] | passed |  |
| test_06_interval[lower] | passed |  |
| test_06_interval[upper] | failed | call / SUT_LOGIC |
| test_06_interval[above] | passed |  |
| test_06_interval[zeros] | passed |  |
| test_06_interval[overflow] | passed |  |
| test_06_interval[minus] | passed |  |
| test_06_interval[plus] | passed |  |
| test_06_interval[decimal] | passed |  |
| test_06_interval[suffix] | passed |  |
| test_06_interval[hex] | passed |  |
| test_07_case | passed |  |
| test_08_arity | passed |  |
| test_09_silence | passed |  |
| test_10_spaces_crlf | passed |  |
| test_11_length[63] | passed |  |
| test_11_length[64] | passed |  |
| test_12_control[nul] | passed |  |
| test_12_control[tab] | passed |  |
| test_12_control[cr] | passed |  |
| test_13_split | passed |  |
| test_14_timeout | passed |  |
| test_15_reset | passed |  |
| test_16_dirty | passed |  |
| test_17_isolation | passed |  |
| test_18_error_priority | passed |  |
| test_manual_plug | skipped |  |

## STATUS × 1000

total 1000 = ok 1000 + proto_fail 0 + timeout 0 + transport_err 0

失败率 0.00%（含超时），超时率 0.00%。

nearest-rank (1-based ceil(p*n), no interpolation)

| ms | Min | P50 | P95 | P99 | Max | R99/50 |
|---|---:|---:|---:|---:|---:|---:|
| latency_ok_ms | 0.001900 | 0.002200 | 0.003800 | 0.004600 | 0.017800 | 2.090909 |
| latency_all_ms | 0.001900 | 0.002200 | 0.003800 | 0.004600 | 0.017800 | 2.090909 |
