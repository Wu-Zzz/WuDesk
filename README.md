# WuDesk

WuDesk 把 CrossDesk 远程桌面和 Tailscale 组网装在同一个客户端里。Android 启动后直接显示远程桌面首页，可输入设备 ID、IP 或域名，也可从最近连接中选择电脑。普通连接无需登录 Tailscale。

从 1.7.8-7 起，WuDesk 和原版 CrossDesk 的默认 IP 直连端口统一为 `52888`。不填端口与填写 `:52888` 效果相同。较早的 WuDesk 如仍监听 `52889`，请填写对端实际显示的 IP 和端口。两款软件可并装，同时运行时请为其中一款设置其他监听端口。

**[下载最新正式版](https://github.com/Wu-Zzz/WuDesk/releases/latest)** · [查看所有版本和测试包](https://github.com/Wu-Zzz/WuDesk/releases) · [构建与维护说明](mesh/README.md)

| 设备 | 安装包 | 用途 |
| --- | --- | --- |
| Apple Silicon Mac | `WuDesk-macOS-arm64.pkg` | 控制端或被控端 |
| Windows x64 | `WuDesk-Windows-x64.exe` | 控制端或被控端 |
| Android ARM64 | `WuDesk-Android-arm64.apk` | 控制端 |

## 安卓快速开始

在首页输入对方的设备 ID 或可达的 IP 地址，点 **连接**。使用局域网 IP 时，请先在对方电脑开启 IP 直连。若需要跨网络组网，点首页 **Tailscale**，登录并按系统提示授权 VPN，再点设备旁的 **连接**。设备有已验证的连接记录时沿用该端口。首次选择会按 `IP:52888` 打开密码框。若被控端使用自定义端口，关闭密码框，在首页改成实际端口后连接。

## 连接方式

- **ID 连接**：输入对方的 9 位 ID。由 CrossDesk 原生连接流程根据网络条件和中继设置选择局域网直连、打洞直连或 TURN 中继。
- **IP 连接**：直接连接输入的 IP 或域名。选择 Tailscale 设备时，使用它的组网 IP，内置服务优先尝试 UDP 直连，断开后重新打洞，仅允许构建时指定的 Peer Relay 转发数据。DERP 只用于发现和协商。组网失败时，已关联的设备可自动尝试原生 ID 连接。

**使用新版 WuDesk 的设备**在成功建立 IP 会话后，可以通过已授权的连接告知控制端自己的 9 位公共服务 ID。控制端把 ID 和验证过的地址、端口、设备指纹一起保存。再次连接 Tailscale 地址时，如果另一条已保存的局域网记录在当前网段、指纹一致且有可用密码，会先尝试局域网，再尝试 Tailscale。只有网络故障才会触发后续尝试。

有对应 ID 且已保存 ID 密码时，无需再次操作。仅保存 IP 密码时，首次改用 ID 仍需输入该设备的 ID 连接密码。两种密码分开验证。旧设备未提供 ID 时，首页会提示手动输入，不按设备名称猜测。自动使用 ID 仅支持默认公共信令服务，不能用于绕过仅 IP 模式、密码错误或证书变化。

## 通过 Tailscale 第一次连接

1. 在被控电脑上启动 WuDesk 或 CrossDesk，开启 **IP 直连**，记下直连端口和密码。默认端口为 `52888`。
2. 在两端登录同一 Tailscale 网络。桌面端打开 **Tailscale 设备**；安卓端从首页打开 **Tailscale**，点设备旁的 **连接**。首次连接时核对设备指纹，输入被控端的直连密码。
3. Mac 默认用内置 Tailscale。使用内置策略前请断开系统 Tailscale VPN，等待约 15 秒让内置服务启动。独立 App 可以保留，内置服务使用自己的登录身份和地址。Windows 如已装独立 Tailscale 服务，WuDesk 会保留其配置。卸载独立客户端后，在「Tailscale 设备」点击「安装内置组网服务」，按 Windows 提示完成管理员授权。若要求重新登录，请核对新的设备地址。桌面端无法限制独立服务的中继时，已知设备可按上述规则尝试 ID。

## 无人值守与网络

- Windows 安装版在登录用户启动 WuDesk 时维持内置 Tailscale 的用户会话。需要登录前控制时，还要开启 WuDesk 的开机自启，并确保组网在登录前独立可用。不会自动开启 Tailscale 全机无人值守模式。
- 若 macOS 更新后无法被控，点底部的权限提醒。系统开关已打开但仍报错时，从「屏幕与系统音频录制」和「辅助功能」中移除旧的 WuDesk 条目，再添加应用程序目录中的当前版本并重启 WuDesk。
- 内置组网服务会识别部分 Clash/Mihomo 隧道，尽量避免将自己的外层连接再次送进代理隧道。不会改写代理配置或系统路由。复用独立 Tailscale 的设备仍由官方服务选路，其他 VPN、代理与网络限制可能影响连通性。

## 版本与更新

从 **1.7.8-6** 起，Windows x64 安装版和装在「应用程序」目录的 Apple 芯片 Mac 版支持应用内更新。旧版请先从 [WuDesk 正式版](https://github.com/Wu-Zzz/WuDesk/releases/latest) 手动安装一次。后续在「关于」中检查更新，选择「安装更新」，确认后由 WuDesk 下载并验证安装包，再按系统提示授权安装。更新会关闭 WuDesk 并中断当前远程连接和文件传输，请提前保存工作。

客户端只接受使用 WuDesk 专用密钥签名且与本机平台匹配的新版。缺少有效签名时仍可前往发布页手动下载。Android 从 **1.7.9-4** 起，在同意联网后进入应用会自动检查更新。打开 **设置 → 关于 → 下载更新**，校验完成后点 **安装更新**。首次安装可能需要允许 WuDesk 安装应用，最后由 Android 确认。旧版需要先手动覆盖安装一次。

WuDesk 跟随上游的主版本，使用独立递增的补丁号。桌面端「Tailscale 设备」显示在线和离线设备的名称与 IP，在线设备排在前面。近期有加密握手、但服务端尚未报告在线的设备会显示「刚刚连通」。即使显示离线，也可以尝试 IP 直连。

从 **1.7.8-2** 开始，桌面和安卓客户端向本仓库的最新正式 Release 查询版本。上游发版、开发分支提交及预发行版均不会触发新版提醒。**首次从 1.7.8-1 升级请从本仓库手动下载**，旧版内置的更新入口仍指向 CrossDesk 官方。

1.7.8-2 的桌面源码已修复登录链接读取，并增加「复制登录链接」。各平台是否已出包、Mac 登录跳转是否通过实测，请看对应版本的发布说明。Android 从这一版开始使用固定发布签名。已安装旧测试签名 APK 的设备首次切换需要卸载旧包，卸载会清除本地应用数据。

## 项目来源

`mesh` 是本项目的开发分支，`dev` 跟随 CrossDesk 上游。远控协议、设备 ID 连接以及大部分桌面功能来自 CrossDesk，设备组网来自 Tailscale。系统锁屏仍使用被控设备自己的登录凭据。

[上游 CrossDesk](https://github.com/kunkundi/crossdesk) · [CrossDesk 中文使用指南](docs/USER_GUIDE.md) · [Tailscale](https://github.com/tailscale/tailscale) · [许可证](LICENSE)

## 安装包中的上游组件

CrossDesk 提供远控协议和媒体组件，Tailscale 提供组网。安装包保留上游版权、许可证以及原生库标识。Android 沿用 `io.github.wuzzz.crossdeskmesh` 和本项目的发布证书，以支持从整合版覆盖升级。当前测试包仍沿用上游图标资源。

Windows 安装包包含 Amyuni Technologies 提供的 USB Mobile Monitor 虚拟显示驱动和 VB-Audio 的 VB-CABLE 虚拟声卡。使用对应功能时按需安装。详见[驱动许可与使用条件](apps/desktop/resources/windows/usbmmidd_v2/License.txt)。
