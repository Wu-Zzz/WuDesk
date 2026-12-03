# WuDesk

WuDesk 把 CrossDesk 远程桌面和 Tailscale 组网装在同一个客户端里。桌面端可以从 Tailscale 设备列表选择电脑发起远控，Android 可以从设备详情进入远程桌面。

WuDesk 1.7.8-3 测试版使用独立的桌面安装标识，默认直连端口为 `52889`。与原版 CrossDesk（默认 `52888`）互连时，可在「通过 IP 添加」指定对方端口。已发布的 1.7.8-2 仍使用旧桌面安装身份。

**[下载 WuDesk 并排测试版](https://github.com/Wu-Zzz/WuDesk/releases/tag/wudesk-v1.7.8-3)** · [最新正式版](https://github.com/Wu-Zzz/WuDesk/releases/latest) · [查看所有版本和测试包](https://github.com/Wu-Zzz/WuDesk/releases) · [构建与维护说明](mesh/README.md)

| 设备 | 安装包 | 用途 |
| --- | --- | --- |
| Apple Silicon Mac | `WuDesk-macOS-arm64.pkg` | 控制端或被控端 |
| Windows x64 | `WuDesk-Windows-x64.exe` | 控制端或被控端 |
| Android ARM64 | `WuDesk-Android-arm64.apk` | 控制端 |

## 第一次连接

1. 在被控电脑上启动 CrossDesk，开启 **IP 直连**，记下直连端口和密码。默认端口为 `52889`。
2. 在两端登录同一 Tailscale 网络。桌面端打开 **Tailscale 设备**；安卓端在设备详情里点 **远程桌面**。首次连接时核对设备指纹，输入被控端的 CrossDesk 直连密码。
3. 如果两台电脑上独立安装的 Tailscale 已经互通，直接选 **通过 IP 添加**，输入对方的 Tailscale IP 和直连端口即可。Mac 上整合版的账号状态与官方 Tailscale 客户端分开保存；Windows 安装器会复用已有的 Tailscale 服务。

## 版本与更新

从 **1.7.8-2** 开始，桌面和安卓客户端向本仓库的最新正式 Release 查询版本。上游发版、开发分支提交及预发行版均不会触发新版提醒。**首次从 1.7.8-1 升级请从本仓库手动下载**，旧版内置的更新入口仍指向 CrossDesk 官方。

1.7.8-2 的桌面源码已修复登录链接读取，并增加「复制登录链接」。各平台是否已出包、Mac 登录跳转是否通过实测，请看对应版本的发布说明。Android 从这一版开始使用固定发布签名。已安装旧测试签名 APK 的设备首次切换需要卸载旧包，卸载会清除本地应用数据。

## 项目来源

`mesh` 是本项目的开发分支，`mcp` 跟随 CrossDesk 上游。远控协议、设备 ID 连接以及大部分桌面功能来自 CrossDesk，设备组网来自 Tailscale。系统锁屏仍使用被控设备自己的登录凭据。

[上游 CrossDesk](https://github.com/kunkundi/crossdesk) · [CrossDesk 中文使用指南](docs/USER_GUIDE.md) · [Tailscale](https://github.com/tailscale/tailscale) · [许可证](LICENSE)

## 安装包中的上游组件

CrossDesk 提供远控协议和媒体组件，Tailscale 提供组网。安装包保留上游版权、许可证以及原生库标识。Android 沿用 `io.github.wuzzz.crossdeskmesh` 和本项目的发布证书，以支持从整合版覆盖升级。当前测试包仍沿用上游图标资源。
