# UNVERIFIED_HW — 实板硬件证据待采集清单（P04）

当前 `04-freertos-monitor` 尚未在真实 STM32F407 + FreeRTOS 硬件平台上完成 2 小时稳态与硬件 IWDG 实测。

待硬件到位后，需在此目录归档以下实测证据后方可移除本声明：
1. STM32F407 真板 2 小时连续稳态运行串口原始日志（含全部 5 任务 `uxTaskGetStackHighWaterMark() * 4` 字节余量 $>25\%$）；
2. 真板注入 `SLOW_STORE 300` → 恢复 → `STOP_PROD` 排空后的账本零误差闭合日志与正常/积压态串口 P95 RTT 实测对比；
3. 真板注入单任务卡死触发硬件 IWDG 复位及重启后 `RCC_CSR.IWDGRSTF` 复位源日志。
