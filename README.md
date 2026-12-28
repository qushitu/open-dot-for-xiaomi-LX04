# open dot for xiaomi LX04

专门面向拥有小米小爱触屏音箱 LX04、希望借助 AI 编程工具将其改造成个人 AI 助手的用户。可以选择 OpenAI Realtime 或自己已经授权的兼容网关，再接上自己的数据库、学习资料、搜索和其他工具。

这个独立仓库提供可运行的最小示例和设备改造、长期记忆、实时音频、工具调用与部署指南。示例使用自编数据，所有连接、模型和设备身份均需由部署者自行设置。

## 动态仪表盘

![待机、连接、聆听、思考、回答、眨眼与离线演示](open-dot-states.gif)

左侧在时钟与立体黑白表情之间切换，右侧持续展示时间、日期及可选天气。演示使用合成数据。连接时缓慢旋转，连接成功后平滑回正。

## 工作原理

```mermaid
flowchart LR
    D["麦克风 / 屏幕 / 扬声器"] <-->|局域网加密传输| R["本地中继｜唤醒、状态、音频流"]
    R <-->|Realtime API| A["语音模型"]
    R <-->|受控工具调用| T["工具服务"]
    T --> K[("教材 / 自有业务数据库")]
    T --> M[("独立长期记忆")]
    T --> W["搜索、任务执行或其他授权服务"]
    R --> E["可选外部音箱"]
```

## 下载与安装

[下载完整源码及安装包](open-dot-for-xiaomi-LX04.zip) 并解压，进入解压目录。

```bash
bash install.sh
.venv/bin/python examples/setup_console.py configure
.venv/bin/python examples/setup_console.py pair
.venv/bin/python examples/setup_console.py run
```

配置界面设置你自己的中继地址、Realtime 接口、模型、API Key、时区及可选天气坐标。密钥保存在中继电脑专用目录。首次配对生成每台设备专属认证材料。实际设备必须先按刷机手册备份、适配驱动并构建镜像。

[完整安装与配置](docs/SETUP.md) · [仪表盘详解](docs/DASHBOARD.md)

## 第一次使用

[查看完整在线教程目录](docs/README.md)

| 步骤 | 阅读 |
|---|---|
| 确认自己的 LX04 与准备刷机 | [设备选择与改造流程](docs/DEVICES.md) |
| 在一台普通电脑体验数据库与 AI 工具 | [快速开始](docs/QUICKSTART.md) |
| 搞懂语音实时性和设备通信 | [架构与通信协议](docs/ARCHITECTURE.md) |
| 添加本地唤醒、关闭和打断口令 | [关键词适配流程](docs/WAKE.md) |
| 把自己的数据库变成 Bot 的知识 | [数据库与工具接口](docs/DATABASE.md) |
| 让 Bot 能记住偏好和复盘成长 | [长期记忆](docs/MEMORY.md) |
| 让 AI 帮自己完成部署 | [AI 自动化部署任务书](docs/AI-DEPLOY.md) |
| 上线后如何检测、维修和升级 | [运维与验收](docs/OPERATIONS.md) |

## 五分钟离线演示

在装有 Python 3.10+ 的电脑执行以下命令，无需模型账号或硬件。

```bash
python3 examples/tools.py init
python3 examples/tools.py call study_lookup '{"topic":"数学"}'
python3 examples/tools.py call remember_preference '{"key":"city","value":"示例城市"}' --allow-memory-write
python3 examples/tools.py call recall_preference '{"key":"city"}'
python3 examples/tools.py call forget_preference '{"key":"city"}' --allow-memory-write
python3 examples/protocol.py
python3 -m unittest discover -s tests -v
```

运行后，教材与记忆位于本地 data 目录。需要实际模型测试时再填写自己授权的环境变量，见快速开始。实际音箱还需要适配正常的音频、显示、按键以及网络驱动。

### 仓库交付边界

- [`examples/tools.py`](examples/tools.py) 是可运行的 SQLite 教材查询和独立用户偏好示例。
- [`examples/realtime_demo.py`](examples/realtime_demo.py) 是可选择接入真实 Realtime 模型的文字输入、音频输出与工具调用测试。
- [`examples/protocol.py`](examples/protocol.py) 是设备二进制帧的可执行参考。
- [`examples/lx04_relay.py`](examples/lx04_relay.py) 是针对 LX04 双 TLS 音频通道的单设备参考实现，使用触摸/实体键启动对话。语音唤醒、专用口令打断与完整自动复盘属于后续接入。
- [`lx04/`](lx04/) 提供脱敏的 LX04 原生客户端、硬件启动和镜像构建参考。与真实设备匹配的原厂内核、模块、固件、唤醒模型及账户资料需部署者自行准备。新设备须完成实机验收；不提供通用一键刷机包。

当前整理验证：离线单元测试，以及参考原生客户端的构建与动画验证。新设备完整刷写、真实模型凭据及数据库仍需部署者验收。

## 源码在线阅读

| 组件 | 源码与配置 |
|---|---|
| 本地配置与安装 | [`install.sh`](install.sh) · [`requirements.txt`](requirements.txt) · [`.env.example`](.env.example) · [`.gitignore`](.gitignore) · [`examples/setup_console.py`](examples/setup_console.py) · [`lx04/provision-relay.py`](lx04/provision-relay.py) |
| 实时语音与通信 | [`examples/lx04_relay.py`](examples/lx04_relay.py) · [`examples/realtime_demo.py`](examples/realtime_demo.py) · [`examples/protocol.py`](examples/protocol.py) |
| 工具、学习与天气 | [`examples/tools.py`](examples/tools.py) · [`examples/weather.py`](examples/weather.py) |
| 设备镜像构建 | [`lx04/build-final.sh`](lx04/build-final.sh) · [`lx04/build-probe.sh`](lx04/build-probe.sh) · [`lx04/build-voice.sh`](lx04/build-voice.sh) · [`lx04/make-ui.py`](lx04/make-ui.py) · [`lx04/patch-kernel.py`](lx04/patch-kernel.py) |
| 设备原生代码与驱动初始化 | [`lx04/src/audio-init`](lx04/src/audio-init) · [`lx04/src/fbprobe.c`](lx04/src/fbprobe.c) · [`lx04/src/init`](lx04/src/init) · [`lx04/src/init-boot`](lx04/src/init-boot) · [`lx04/src/init-final`](lx04/src/init-final) · [`lx04/src/standby-dashboard.h`](lx04/src/standby-dashboard.h) · [`lx04/src/udhcpc-script`](lx04/src/udhcpc-script) · [`lx04/src/voice-terminal.c`](lx04/src/voice-terminal.c) · [`lx04/src/wifi-init`](lx04/src/wifi-init) |
| 测试 | [`tests/test_examples.py`](tests/test_examples.py) |
