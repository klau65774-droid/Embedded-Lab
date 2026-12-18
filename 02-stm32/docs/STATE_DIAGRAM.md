# 状态、时序与统计

硬件项均为 UNVERIFIED_HW，未实测（待硬件上板验收）。

```mermaid
stateDiagram-v2
    [*] --> ALARM_IDLE
    ALARM_IDLE --> ALARM_ACTIVE : 有效且 T ≥ H
    ALARM_ACTIVE --> ALARM_IDLE : 有效且 T ≤ H−20
    ALARM_IDLE --> SENSOR_FAULT : 连续失败第 3 次
    ALARM_ACTIVE --> SENSOR_FAULT : 连续失败第 3 次
    SENSOR_FAULT --> SENSOR_FAULT : 无效帧或阈值变化
    SENSOR_FAULT --> ALARM_ACTIVE : 新有效帧且 T ≥ H
    SENSOR_FAULT --> ALARM_IDLE : 新有效帧且 T ＜ H
```

|事件|报警判定|显示与遥测|
|---|---|---|
|等待首次数据|空闲|WAIT，数值占位|
|失败 1/2 次|保留报警锁存，禁止对无效数据重新判定|清空温湿度，屏上 WAIT，遥测 MISS|
|失败 ≥3 次|故障优先，强制停止温度报警并双闪|所有页首行 ERR / --.- C，STATE=FAULT，alarm=0|
|收到新校验通过帧|失败串清零，按新值判定；从故障恢复时重新建立锁存|立即提交新页面和遥测|

```mermaid
stateDiagram-v2
    [*] --> DHT_OFF
    DHT_OFF --> START_LOW : 距上次启动达到周期
    START_LOW --> RESPONSE : 19 ticks 后释放
    RESPONSE --> ACK_LOW : 首个下降沿
    ACK_LOW --> ACK_HIGH : 上升沿
    ACK_HIGH --> BIT_LOW : 下降沿
    BIT_LOW --> BIT_HIGH : 上升沿
    BIT_HIGH --> BIT_LOW : 下降沿且不足 40 位
    BIT_HIGH --> COMPLETE : 满 40 位且校验与范围有效
    BIT_HIGH --> BAD : 校验失败
    BAD --> DHT_OFF : 计失败
    COMPLETE --> DHT_OFF : 更新有效值
    note right of RESPONSE
        RESPONSE 至 BIT_HIGH 任一等待达 150 us
        或检测到非法脉宽均转入 BAD
    end note
```

|任务|周期或触发|计时规则|
|---|---|---|
|TIM3|1 ms|ISR 只累计 uint32_t tick|
|按键|10 ms|主循环观察原始边沿，稳定至少 30 ms 且连续至少三次扫描，按下切页一次，稳定释放后重新使能|
|ADC / 阈值|10 ms|8 点滑动平均，阈值变化对有效值立即重判|
|OLED|500 ms|采样结果与切页另行立即提交，DMA 异步完成|
|DHT11|默认 2000 ms，最短 2000 ms|按实际启动间隔计，不追赶补发；首次延后一个周期|
|PWM / 串口 / 边沿队列|每次主循环|按时刻计算占空比，串口异步，每步最多解析一个输入字节|

用无符号差值判时。要求调度器持续运行，跨完整计数周期不调用会丢失时间信息。极大周期接近 UINT32_MAX 时必须避免跳过到期 tick。间隔偏差为本次与上次启动的差减当前设定周期，首样无间隔。按键延迟从消抖成功的连续按下段起点算至逻辑切页，屏幕光学延迟另测。

按任务书的协作式调度估计式 $J_i^{max} \\le \\max_{j\\ne i} C_j + \\sum_{k\\in \\mathrm{same\\_tick}(i)} C_k$，需计入前一未结束步骤及同 tick 先运行任务，另核算中断和计时分辨率。主循环目标小于 2 ms，最短周期 10 ms。PC 的 QueryPerformanceCounter 覆盖单步虚拟总线、调度、渲染、组帧和 PWM，不含日志落盘与验收断言。TIM2 记录板端整次 board_step。观测最大值不能作为 WCET 证明。
