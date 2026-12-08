# WuDesk

WuDesk 把 CrossDesk 远程桌面和 Tailscale 组网装在同一个客户端里。桌面端可以从 Tailscale 设备列表选择电脑发起远控，Android 可以从设备详情进入远程桌面。

WuDesk 1.7.8-3 及后续版本使用独立的桌面安装标识，默认直连端口为 `52889`。与原版 CrossDesk（默认 `52888`）互连时，可在「通过 IP 添加」指定对方端口。已发布的 1.7.8-2 仍使用旧桌面安装身份。

**[下载最新正式版](https://github.com/Wu-Zzz/WuDesk/releases/latest)** · [查看所有版本和测试包](https://github.com/Wu-Zzz/WuDesk/releases) · [构建与维护说明](mesh/README.md)

| 设备 | 安装包 | 用途 |
| --- | --- | --- |
| Apple Silicon Mac | `WuDesk-macOS-arm64.pkg` | 控制端或被控端 |
| Windows x64 | `WuDesk-Windows-x64.exe` | 控制端或被控端 |
| Android ARM64 | `WuDesk-Android-arm64.apk` | 控制端 |

## 第一次连接

1. 在被控电脑上启动 WuDesk，开启 **IP 直连**，记下直连端口和密码。默认端口为 `52889`。
2. 在两端登录同一 Tailscale 网络。桌面端打开 **Tailscale 设备**；安卓端在设备详情里点 **远程桌面**。首次连接时核对设备指纹，输入被控端的直连密码。
3. 如果两台电脑上独立安装的 Tailscale 已经互通，直接选 **通过 IP 添加**，输入对方的 Tailscale IP 和直连端口即可。Mac 上整合版的账号状态与官方 Tailscale 客户端分开保存；Windows 安装器会复用已有的 Tailscale 服务。

## 版本与更新

从 **1.7.8-6** 起，Windows x64 安装版和装在「应用程序」目录的 Apple 芯片 Mac 版支持应用内更新。旧版请先从 [WuDesk 正式版](https://github.com/Wu-Zzz/WuDesk/releases/latest) 手动安装一次。后续在「关于」中检查更新，选择「安装更新」，确认后由 WuDesk 下载并验证安装包，再按系统提示授权安装。更新会关闭 WuDesk 并中断当前远程连接和文件传输，请提前保存工作。

客户端只接受使用 WuDesk 专用密钥签名且与本机平台匹配的新版。缺少有效签名时仍可前往发布页手动下载。Android 继续使用签名 APK。

WuDesk 跟随上游的主版本，使用独立递增的补丁号。桌面端「Tailscale 设备」显示当前连接状态和可选在线设备数，点击设备即可进入 IP 直连。

从 **1.7.8-2** 开始，桌面和安卓客户端向本仓库的最新正式 Release 查询版本。上游发版、开发分支提交及预发行版均不会触发新版提醒。**首次从 1.7.8-1 升级请从本仓库手动下载**，旧版内置的更新入口仍指向 CrossDesk 官方。

1.7.8-2 的桌面源码已修复登录链接读取，并增加「复制登录链接」。各平台是否已出包、Mac 登录跳转是否通过实测，请看对应版本的发布说明。Android 从这一版开始使用固定发布签名。已安装旧测试签名 APK 的设备首次切换需要卸载旧包，卸载会清除本地应用数据。

## 项目来源

`mesh` 是本项目的开发分支，`dev` 跟随 CrossDesk 上游。远控协议、设备 ID 连接以及大部分桌面功能来自 CrossDesk，设备组网来自 Tailscale。系统锁屏仍使用被控设备自己的登录凭据。

[上游 CrossDesk](https://github.com/kunkundi/crossdesk) · [CrossDesk 中文使用指南](docs/USER_GUIDE.md) · [Tailscale](https://github.com/tailscale/tailscale) · [许可证](LICENSE)

## 安装包中的上游组件

CrossDesk 提供远控协议和媒体组件，Tailscale 提供组网。安装包保留上游版权、许可证以及原生库标识。Android 沿用 `io.github.wuzzz.crossdeskmesh` 和本项目的发布证书，以支持从整合版覆盖升级。当前测试包仍沿用上游图标资源。

Windows 安装包包含 Amyuni Technologies 提供的 USB Mobile Monitor 虚拟显示驱动。详见[驱动许可与使用条件](apps/desktop/resources/windows/usbmmidd_v2/License.txt)。
