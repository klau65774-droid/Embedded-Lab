target_mode: SIMULATED  
Mode: SIMULATED  
backend: NegativeControls  
UNVERIFIED_HW，未实测（待硬件上板验收）

# P05 / P01

pytest · passed 1 / failed 1 / skipped 0 · exit 1

人工拔插 manual_hw · not run

运行故障 · —

| pytest | outcome | phase / fault |
|---|---|---|
| test_01_connect | failed | setup / FLAKY |
| test_02_status | passed |  |

## STATUS × 1000

total 1000 = ok 996 + proto_fail 2 + timeout 1 + transport_err 1

失败率 0.40%（含超时），超时率 0.10%。

nearest-rank (1-based ceil(p*n), no interpolation)

| ms | Min | P50 | P95 | P99 | Max | R99/50 |
|---|---:|---:|---:|---:|---:|---:|
| latency_ok_ms | 0.002200 | 0.002500 | 0.003500 | 0.010200 | 0.051900 | 4.080000 |
| latency_all_ms | 0.002200 | 0.002500 | 0.003600 | 0.010200 | 25.212800 | 4.080000 |
