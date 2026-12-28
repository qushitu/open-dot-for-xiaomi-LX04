# 小米 LX04 触屏音箱专用刷机与驱动移植手册

[返回首页](../README.md)

**先检查铭牌是否为 LX04（小爱触屏音箱）。** 参考硬件是 MediaTek MT8167、ARMv7、Linux 4.4.95 系列内核，A/B 结构，480×800 32 位 framebuffer（实际横屏 800×480），有 Wi-Fi、麦克风、扬声器、触摸屏和实体键。不同硬件修订、内核、容量、安全启动状态可有差异，不能仅凭外壳判断。

| 阶段 | 输入 | 完成标志 |
|---|---|---|
| 1. 只读识别 | LX04、可信数据线、Linux 电脑 | 确认型号、主控、GPT、内核和版本 |
| 2. 本机备份 | 设备授权维护模式 | 原厂镜像及分区表可回读、哈希一致 |
| 3. RAM 探针 | 匹配原机内核及驱动 | 独立 Linux 启动，USB、屏、音频和 Wi-Fi 均实测 |
| 4. 正式构建 | 已验收过的探针和客户端 | 完整根文件系统及引导镜像构建通过 |
| 5. 安装配置 | 安全维护环境、设备专属认证 | 校验落盘、无 USB 冷启动、自动联网 |
| 6. AI 验收 | 自有 Realtime 网关及资料系统 | 双工问答、唤醒、打断、工具调用 |

## 1　先读取版本并备份

在 Linux 主机上观察 USB 设备，先不写入任何内容。

```bash
lsusb
journalctl -k -f
```

正常启动、MediaTek Preloader、Recovery/USB ACM 的设备枚举可能不同。参考设备的维护入口曾以音量＋与重新插线进入 MediaTek 下载环境；必须通过当前设备 USB 与工具输出确认实际模式。可研究 [mtkclient](https://github.com/bkerler/mtkclient) 的只读 GPT 和分区读取能力。需要设备专属授权且型号、版本和工具匹配。若某个安全启动状态需要厂商许可或官方维护材料，先取得相应授权及支持，仓库不提供通用解锁方法。

请 AI 读取 GPT、记录分区名、大小、CRC 和启动槽，独立备份原 boot A/B、system A、GPT、启动与恢复必要材料。

如果使用的 mtkclient 版本和设备已经确认可进入授权维护模式，可先在独立私有工作目录使用以下只读命令（具体语法先与所安装版本帮助核对）。

```bash
python3 mtk.py printgpt
python3 mtk.py r boot_a,boot_b,system_a boot_a.img,boot_b.img,system_a.img
sha256sum boot_a.img boot_b.img system_a.img
```

保留只读原始备份，不要把分区大小、偏移、账号或安全状态直接从其他设备迁入。设备配置、序列号、安全状态、校准与密钥只留私有目录。对重要镜像至少校验两份读取结果。检查是否存在已验证的恢复入口，确认可以恢复原机后再考虑写入。

准备可靠的 5V/2A 电源和数据线。参考设备曾在 USB 供电下反复重启，可靠供电需要先解决。设备 USB 是维护口，上电后并不一定能正常枚举数据接口。

## 2　建立独立工作目录

克隆本项目，准备下列目录树。每台音箱独立保存一套。

```text
device-work/
  firmware-safe/boot_a.img           # 从自己的设备备份
  firmware-safe/boot_b.img
  firmware-safe/system_a.img
  build/magiskboot                    # 用户自行准备匹配版本和校验
  linux-dev/
    busybox-1.37.0/busybox
    openmttools/bin/mtinit
    openmttools/bin/mtdaemon
    tinyalsa-1.1.1/src/libtinyalsa.a
    tinyalsa-1.1.1/include/
    tinyalsa-1.1.1/utils/tinycap
    tinyalsa-1.1.1/utils/tinyplay
    tinyalsa/build-static/tinymix
    wifi-build/wpa-2.11/wpa_supplicant/wpa_supplicant
    wifi-build/wpa-2.11/wpa_supplicant/wpa_cli
    wifi-build/sysroot/usr/
    hardware/modules/
    hardware/firmware/
  private/                            # 设备专属 TLS 和 Wi-Fi，不进 Git
```

准备 ARMhf 静态编译工具链，BusyBox、TinyALSA、Open MT Tools、wpa_supplicant、OpenSSL，参考版本在目录名中。TinyALSA 与设备的 mixer 控制、PCM 卡号和采样率要重新核对。ARMhf sysroot 需包含对应静态库和头文件，如 SSL、crypto、zlib、zstd、jitterentropy。主机安装 cpio、e2fsprogs、交叉编译器、Python/Pillow、Noto Sans CJK。参考代码见 [原生客户端](../lx04/src/voice-terminal.c) 及 [构建脚本](../lx04/build-voice.sh)。

匹配这个主板的内核模块示例为 wmt_drv.ko、wmt_chrdev_wifi.ko、wlan_drv_gen2.ko；固件示例为 ROMv2_lm_patch_1_0_hdr.bin、ROMv2_lm_patch_1_1_hdr.bin、WIFI_RAM_CODE_8167、WMT_SOC.cfg。只使用自己设备或经过许可的匹配版本材料，独立检查内核符号及版本。仓库不包含原厂镜像、驱动二进制或者设备备份。

## 3　构建并验收 RAM 探针

在仓库根目录设置自己的路径和中继 IPv4 地址。

```bash
export LX04_BUILD_ROOT="$HOME/device-work/linux-dev"
export LX04_RELAY_HOST=192.0.2.10
export LX04_RELAY_PORT=18746
```

192.0.2.10 是文档示例地址，实际必须替换为你所在局域网的中继地址。建议先构建并检查，不接目标音箱的写入接口。

```bash
bash lx04/build-probe.sh
bash lx04/build-voice.sh
bash lx04/build-final.sh
```

这三个脚本只生成本地镜像和客户端，不写设备。先确认工作目录和所有依赖、镜像长度以及输出 SHA-256。探针参考原机内核和 DTB，通过匹配的启动镜像封装方式引导 RAM 用户空间；对于存在且仅存在一个特定标记的内核，参考脚本才会调整同长度标记。若标记、boot 容器、分区大小不同，停下重新适配。

通过已授权并验证的启动入口加载探针（临时启动能否实现取决于具体 bootloader；如果只能落盘，只有已独立备份并确认恢复手段后才由工程人员操作）。检查：

- USB ACM 是否稳定，PID 1 是否为探针，日志是否正常。
- framebuffer、旋转方向、背光、触摸和物理键。
- TinyALSA 的设备、mixer 路由、数字麦和扬声器。测试录音和播放实际出声；参考 mixer 脚本针对一种硬件，不能盲目应用到其他板。
- Wi-Fi 模块、wlan0、WPA 关联和 DHCP。密码由所有者安全输入。
- 确认在 RAM 探针阶段没有挂载或写入原 eMMC 系统文件系统。

## 4　正式系统安装

参考正式根文件系统为 128 MiB ext4，引导镜像使用本机原厂容器并保留匹配内核。具体分区大小由本机 GPT 决定。源码中的根设备按 GPT 的 system_a 名称查找且要求唯一；该动态查找是通用版新增适配，尚需实机验证。

工程人员在目标实机上逐项确认分区名、大小、未挂载状态、供电、镜像哈希和独立恢复方案后，先安装系统镜像并读回校验实际写入范围，再安装引导镜像并读回校验。保留原厂 B 槽及其他设备专有分区；不能仅凭本手册提供的参考大小写入任意分区。这里不提供固定物理偏移和一键写入命令。

参考稳定传输方式为先通过可信 USB 或局域网传送压缩镜像至设备 RAM，校验压缩包 SHA-256，解压后再校验完整镜像，由设备本地安装。避免长时间边传输边写 eMMC。任何一次写入校验失败立即停止。

## 5　安全配对与冷启动

```bash
python3 -m venv .venv
. .venv/bin/activate
python -m pip install -r requirements.txt
python lx04/provision-relay.py "$HOME/device-work/private/device01" --host "$LX04_RELAY_HOST"
```

该命令只在新目录生成终端专用令牌、服务端 TLS 私钥和证书。私钥留在中继主机。通过可信设备维护入口写入本机：

| 文件 | 用途 |
|---|---|
| /etc/lx04/relay.crt | 中继证书，校验 IP SAN |
| /etc/lx04/relay.token | 唯一终端令牌，0600 |
| /etc/lx04/wifi.conf | 用户独立配置的 wpa_supplicant 文件，0600 |

Wi-Fi 的示例结构如下，真实网络名称和派生 PSK 使用安全配置程序生成。此处是概念模板，不能直接复制使用。

```text
ctrl_interface=/run/wpa_supplicant
network={
    ssid="<YOUR_SSID>"
    key_mgmt=WPA-PSK
    psk=<YOUR_DERIVED_PSK>
}
```

原生客户端要求证书匹配编译时配置的中继 IPv4。根文件系统启动后自动执行网络初始化与客户端。USB ACM 是可信物理维护入口，具有 root 权限，不应暴露给陌生人或通过网络转发。

启动中继（见 [快速开始](QUICKSTART.md) 的设备接入步骤），冷启动后应有两路加密连接。实际验证问答音质，确认设备能在独立电源下自动联网。恢复原厂需使用本机原始备份并核对各分区和启动安全状态；参考项目尚未进行完整回原厂的实机验收。

## 6　以后怎样升级

只改模型提示、数据库或工具时升级电脑端服务。只改动画、按键或设备通信时重新构建 lx04-voice，并通过可信物理维护口传入，核对哈希，备份原文件后再替换，确认服务自动重连。更新内核、分区、系统启动脚本需要重新进行相应整机验收。

## 相关源码

- [`lx04/build-final.sh`](../lx04/build-final.sh)
- [`lx04/build-probe.sh`](../lx04/build-probe.sh)
- [`lx04/build-voice.sh`](../lx04/build-voice.sh)
- [`lx04/provision-relay.py`](../lx04/provision-relay.py)
- [`lx04/src/voice-terminal.c`](../lx04/src/voice-terminal.c)
- [`requirements.txt`](../requirements.txt)
- [`lx04/src/init`](../lx04/src/init)
- [`lx04/src/init-boot`](../lx04/src/init-boot)
- [`lx04/src/init-final`](../lx04/src/init-final)
- [`lx04/src/wifi-init`](../lx04/src/wifi-init)
- [`lx04/src/audio-init`](../lx04/src/audio-init)
- [`lx04/src/udhcpc-script`](../lx04/src/udhcpc-script)
- [`lx04/src/fbprobe.c`](../lx04/src/fbprobe.c)
- [`lx04/patch-kernel.py`](../lx04/patch-kernel.py)
- [`lx04/make-ui.py`](../lx04/make-ui.py)
