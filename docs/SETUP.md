# 安装与配置窗口

在长期在线的电脑上解压完整源码，运行 `bash install.sh`，然后执行：

```bash
.venv/bin/python examples/setup_console.py configure
```

程序打开本机回环地址的配置网页。填入下列内容，保存后按 Ctrl+C 退出配置服务。

| 字段 | 怎样填写 |
|---|---|
| 中继 IPv4 | 电脑在音箱可访问的网络上的地址 |
| 端口 | 默认 18746 |
| Realtime URL | 授权的 WSS 语音接口 |
| 模型、语音 | 按所用服务支持列表配置 |
| API Key | 输入自己的密钥，保存后不会回显 |
| 时区 | IANA 时区，如 Asia/Shanghai |
| 设备标识 | 为自己的设备定义唯一名称 |
| 天气坐标 | 可选，纬度与经度成对填写 |

配置保存到用户的 `~/.config/open-dot-lx04/settings.json`，权限为 0600。配对私钥仅存中继电脑。
运行 `.venv/bin/python examples/setup_console.py pair` 生成证书和终端令牌，再依照 [LX04 设备手册](DEVICES.md) 构建与安装设备客户端。
启动服务执行 `.venv/bin/python examples/setup_console.py run`。若配置了天气，运行 `.venv/bin/python examples/setup_console.py weather` 更新缓存；可在自己的系统定时器中每 30 分钟执行一次此绝对路径命令。

安装脚本负责电脑端依赖与自检。设备镜像使用本机经过验证的原厂内核及驱动构建，并遵照设备手册进行恢复验证和分区读回校验。

## 相关源码

- [`examples/setup_console.py`](../examples/setup_console.py)
- [`install.sh`](../install.sh)
- [`examples/weather.py`](../examples/weather.py)
- [`lx04/provision-relay.py`](../lx04/provision-relay.py)
- [`requirements.txt`](../requirements.txt)
