# 动态仪表盘

![合成数据状态演示](../open-dot-states.gif)

| 状态 | 左侧变化 |
|---|---|
| 待机 | 点阵时钟，外环缺口每分钟顺时针转一周作为秒针 |
| 连接 | 球面缓慢水平旋转，加速与减速连续 |
| 聆听 | 正向姿态、轻微点头 |
| 思考 | 歪头、自然眼部运动 |
| 回答 | 呼吸与轻微头部运动 |
| 眨眼 | 连续眼部压缩 |
| 离线 | 仪表盘恢复 |

界面由原生 framebuffer 绘制。眼睛随球面投影发生形变，旋转成功后使用连续插值回正。双缓冲用于减少闪烁。右侧时间、日期和天气在交互时保持位置。
中继通过 D 帧传输时间与天气，设备通过状态帧驱动表情；信息卡显示由 C 帧接口支持，部署者可为自己的查询工具增加发送逻辑。

## 相关源码

- [`lx04/src/standby-dashboard.h`](../lx04/src/standby-dashboard.h)
- [`lx04/src/voice-terminal.c`](../lx04/src/voice-terminal.c)
- [`examples/lx04_relay.py`](../examples/lx04_relay.py)
- [`examples/weather.py`](../examples/weather.py)
