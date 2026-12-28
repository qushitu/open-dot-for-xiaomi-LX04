# 从空白电脑运行自己的 Bot

[返回首页](../README.md)

## 第一步　准备电脑

Ubuntu、macOS 或 Windows WSL 均可做示例实验。选择一台电脑即可，实际硬件接入建议使用长期可稳定在线的 Linux 主机。安装 Git、Python 3.10 或以上和 Python 虚拟环境工具。在 仓库网页复制此项目的克隆地址，克隆到一个新目录后进入。若使用 AI 终端，让它先阅读 [部署任务书](AI-DEPLOY.md)。

```bash
python3 --version
python3 examples/tools.py init
python3 -m unittest discover -s tests -v
```

应看到 Demo databases ready，离线测试全部 OK。默认生成两个 SQLite 文件，教材和记忆分开。

## 第二步　试试数据库工具

```bash
python3 examples/tools.py call study_lookup '{"topic":"数学"}'
python3 examples/tools.py call remember_preference '{"key":"language","value":"普通话"}' --allow-memory-write
python3 examples/tools.py call recall_preference '{"key":"language"}'
python3 examples/tools.py call forget_preference '{"key":"language"}' --allow-memory-write
```

可检查不同用户之间是否隔离。使用 --subject demo-other 查询应没有刚才的偏好。正式服务中 subject 必须从已验证的设备或登录身份得出，不能从模型传参中取得。

## 第三步　接入自己已授权的 Realtime API

到 [OpenAI Realtime 指南](https://developers.openai.com/api/docs/guides/realtime) 核对模型及语音权限，或向自己的兼容网关管理员取得相应 WebSocket 地址和授权。模型能返回普通聊天文字，并不保证支持语音流、实时事件或者工具调用。

创建虚拟环境。

```bash
python3 -m venv .venv
. .venv/bin/activate
python -m pip install -r requirements.txt
```

参照根目录 .env.example。通过终端安全输入自己的 API Key，避免写在命令历史或 Git。下面使用 Bash 的隐藏输入，在终端执行。

```bash
read -rsp 'OpenAI API Key: ' OPENAI_API_KEY
echo
export OPENAI_API_KEY
export REALTIME_URL=wss://api.openai.com/v1/realtime
export REALTIME_MODEL=gpt-realtime-2.1
export REALTIME_VOICE=marin
```

默认官方 URL，若使用自己的网关，由所有者改成对应 WSS；示例也允许本机回环 WS，跨主机应提供加密传输。不要把网关 Key 安装到音箱里。环境变量会在当前进程树内可见，实际服务应使用仅服务用户可读的环境文件或秘密管理系统，保持访问权限最小化。

运行测试可能产生 API 使用费用。

```bash
python examples/realtime_demo.py --prompt '请查询数学教材并读出一道题'
```

应产生 data/reply.wav，输出应引用示例数据库里的题目。使用系统播放器听音，确认文本、语音同时正确。此示例为一轮文字输入、实时音频流输出保存到 WAV，便于隔离检查工具调用和模型权限。接入麦克风和实时外放需继续实现 [音频桥接](ARCHITECTURE.md)。

完成测试后，在当前终端执行 unset OPENAI_API_KEY。若网关不支持示例的模型名、事件或音频格式，请按该网关文档适配，避免仅凭 HTTP /models 推断语音可用。

## 第四步　迁移到自己的数据库和硬件

先按 [数据库接口](DATABASE.md) 把示例工具换成真实的自有数据；再用 [设备流程](DEVICES.md) 逐项验证麦克风、扬声器、屏幕、网络、自动启动。最后采用 [AI 自动化部署任务书](AI-DEPLOY.md) 由 AI 在你的环境中实施和验收。

## 第五步　连接 LX04 实机

先按[设备手册](DEVICES.md)构建并准备设备自己的证书、Wi-Fi 配置与令牌。中继示例提供单设备 TLS 音频转发、触摸/按键启动、Realtime VAD、工具调用、有界队列和超时结束。部署者须按真实设备的网络地址调整以下命令。

```bash
. .venv/bin/activate
# 在本机安全输入 OPENAI_API_KEY 后再运行，参照第三步。
python examples/lx04_relay.py --bind "$LX04_RELAY_HOST" --port "$LX04_RELAY_PORT"   --private-dir "$HOME/device-work/private/device01" --subject my-device
```

正确启动应打印 LX04 reference relay listening。音箱启动客户端并通过 MIC/SPK 两路握手后，应显示 LX04 pair connected。先轻触屏幕启动对话，再对麦克风说话，听到回答才算通过。实体键在待机时开启会话，交流时结束会话并恢复仪表盘。该参考中继未集成语音唤醒或专用语音打断，不应直接宣称与成熟实机方案所有功能一致。

部署语音唤醒时，由 AI 添加本地 KWS，仅在已配对的会话身份及指定输入通道上启动响应；待机 PCM 只在本机检测。打断模型时需要同时取消模型响应和清空播放队列，参照架构说明。暂停、断开网络之后复连，以及实际播放音质均需要真机验证。

正式长期运行时，以专用用户和虚拟环境创建 systemd 用户服务。配置环境文件由用户安全管理，设置 Restart=on-failure，确认开机可自动启动；具体服务路径由 AI 根据本机实际目录生成。

## 相关源码

- [`.env.example`](../.env.example)
- [`examples/lx04_relay.py`](../examples/lx04_relay.py)
- [`examples/realtime_demo.py`](../examples/realtime_demo.py)
- [`examples/tools.py`](../examples/tools.py)
- [`requirements.txt`](../requirements.txt)
