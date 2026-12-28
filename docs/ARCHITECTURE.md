# 实时音频、设备状态与工具通信

[返回首页](../README.md)

## 谁负责什么

设备端只需要录音、播放、显示、按键和网络能力。计算量较大的识别、模型连接、记忆与工具放到电脑。本项目主要提供 LX04 独立 Linux 用户空间的设备侧适配；其他设备若另行开发可复用通信接口。若模型网关与本地中继在同一台电脑，一台电脑加一台设备就能组成系统。

```mermaid
sequenceDiagram
    participant D as 设备
    participant R as 本地中继
    participant A as 实时模型
    participant T as 工具适配器
    participant DB as 数据库
    D->>R: 已配对的局域网音频
    R->>R: 本地唤醒词
    R->>A: 建立 Realtime 会话
    D->>R: 送麦克风 PCM
    R->>A: input_audio_buffer.append
    A->>R: VAD / response.created
    R->>D: 聆听或思考状态
    A->>R: function_call
    R->>T: 白名单工具及经过验证的参数
    T->>DB: 最小权限查询或受控写入
    DB-->>T: 结构化结果
    T-->>R: JSON
    R->>A: function_call_output / response.create
    A-->>R: response.output_audio.delta
    R-->>D: 播放 PCM 与回答状态
    D->>R: 结束口令 / 按键
    R->>R: 关闭会话，后台复盘
```

## 音频链路

- 设备录音可使用 PCM16 单声道 48 kHz，电脑用抗混叠低通与重采样转换为模型要求的 24 kHz。每包 20–40 ms。设备若能原生提供 24 kHz，可以省去转换。
- Realtime WebSocket 接收输入 PCM，Base64 封装到 input_audio_buffer.append。即时接收 output_audio.delta，解码到有界播放队列后发向设备。模型配置用 24 kHz PCM，具体以官方模型规范为准。
- 播放端按硬件采样率与声道数转换，避免把 WAV 文件头当作裸 PCM。缓冲过大增加延迟，过小会卡顿。先从小队列开始，实测网络抖动。
- 待机仅运行本地唤醒检测，不建立云端实时会话。待机录音用于关键词识别，不需要上传云端。物理隐私开关、停麦和用户告知需在实现中独立处理。
- 唤醒词和关闭词由部署者定义。专用打断词应由独立本地 KWS 检测，防止扬声器回采触发。取消当前响应，清空本地无效音频队列，并按实际已播放位置截断模型历史。若设备条件允许，增加 AEC、噪声抑制和增益控制。
- 多台设备各自配对、连接与维护会话。若使用一个服务进程，按已认证设备身份隔离每个播放队列和记忆库；也可为每台设备一个端口及进程。

## 设备侧参考协议

这是实现者可以选择的简洁二进制协议，并非所有硬件原厂协议。它与普通 TLS TCP 适配器兼容，配对时独立生成设备令牌。两个通道分别负责输入和播放，每个通道先协商身份。令牌只在加密连接中发送，服务端验证证书、设备和通道配对。

- MIC 通道和 SPK 通道可使用文本握手，例如 MIC <device-token> 加换行，再等待服务端 OK。
- 握手后每帧头部为 1 字节类型 + 4 字节无符号网络字节序长度，随后是 payload。单帧上限 16384 字节。
- MIC 向中继发送 A 录音帧、T 触摸事件、B 实体键事件。T/B 无 payload。
- 中继向 SPK 发送 P 原始 24 kHz PCM16 单声道播放帧、S 1 字节 UI 状态、H 无 payload 心跳。
- S 值 0=离线，1=待机，2=聆听，3=回答，4=关闭/睡眠，5=连接，6=思考。设备按能力映射成动画、灯效或屏幕文字。
- 协议版本、音频格式与设备身份必须在首次配对说明中明确。建议生产实现扩展可协商版本和能力字段，并处理断线、超时、重复配对与拒绝陌生设备。

可运行的帧编码/解码见 [examples/protocol.py](../examples/protocol.py)。原生硬件可以用 C、C++、Rust 或 Python 实现此接口。

## 动画与状态

聆听依据语音输入和 VAD，思考依据语音停止、模型响应创建、等待工具结果，回答依据实际播放队列，结束依据口令、实体键或超时。避免仅按定时器假装模型正在思考。

自定义头像可独立实现为 GUI 或 framebuffer 动画，分别对状态建立动作目标，使用时间插值让状态切换自然；关屏时停止渲染，降低功耗。屏幕旋转、颜色通道和 stride 在设备上先核实。

## 图像与外部设备

拍照功能可挂载在同一 session 里的图像输入或独立视觉请求上。只有用户主动拍照时采集一帧，先验证分辨率、方向和内容，按需压缩再提交给模型。具体消息格式见 [Realtime 图像输入](https://developers.openai.com/api/docs/guides/realtime-conversations)。

音频播放可以接自有本地曲库和独立扬声器适配器。查询曲目、播放、停止、状态是独立工具。使用用户合法拥有或已授权的本地媒体；普通回复和音乐结束条件需分开管理。

官方参考：[Realtime 概览](https://developers.openai.com/api/docs/guides/realtime) · [事件协议](https://developers.openai.com/api/reference/resources/realtime/client-events) · [函数调用与 MCP](https://developers.openai.com/api/docs/guides/realtime-mcp)

## 相关源码

- [`examples/protocol.py`](../examples/protocol.py)
