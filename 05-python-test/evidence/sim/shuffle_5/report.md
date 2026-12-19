target_mode: SIMULATED  
Mode: SIMULATED  
backend: VirtualDeviceTransport  
UNVERIFIED_HW，未实测（待硬件上板验收）

# P05 / P01

pytest · passed 31 / failed 0 / skipped 1 · exit 0

人工拔插 manual_hw · skipped

运行故障 · —

| pytest | outcome | phase / fault |
|---|---|---|
| test_05_toggle | passed |  |
| test_06_interval[plus] | passed |  |
| test_12_control[cr] | passed |  |
| test_03_on_loop | passed |  |
| test_16_dirty | passed |  |
| test_06_interval[overflow] | passed |  |
| test_09_silence | passed |  |
| test_15_reset | passed |  |
| test_11_length[64] | passed |  |
| test_06_interval[zeros] | passed |  |
| test_10_spaces_crlf | passed |  |
| test_06_interval[above] | passed |  |
| test_06_interval[lower] | passed |  |
| test_08_arity | passed |  |
| test_06_interval[decimal] | passed |  |
| test_06_interval[hex] | passed |  |
| test_17_isolation | passed |  |
| test_04_off_loop | passed |  |
| test_06_interval[below] | passed |  |
| test_02_status | passed |  |
| test_06_interval[upper] | passed |  |
| test_06_interval[suffix] | passed |  |
| test_01_connect | passed |  |
| test_manual_plug | skipped |  |
| test_11_length[63] | passed |  |
| test_18_error_priority | passed |  |
| test_14_timeout | passed |  |
| test_12_control[nul] | passed |  |
| test_13_split | passed |  |
| test_06_interval[minus] | passed |  |
| test_12_control[tab] | passed |  |
| test_07_case | passed |  |

## STATUS × 1000

total 1000 = ok 1000 + proto_fail 0 + timeout 0 + transport_err 0

失败率 0.00%（含超时），超时率 0.00%。

nearest-rank (1-based ceil(p*n), no interpolation)

| ms | Min | P50 | P95 | P99 | Max | R99/50 |
|---|---:|---:|---:|---:|---:|---:|
| latency_ok_ms | 0.006000 | 0.006300 | 0.008600 | 0.019800 | 0.152600 | 3.142857 |
| latency_all_ms | 0.006000 | 0.006300 | 0.008600 | 0.019800 | 0.152600 | 3.142857 |
