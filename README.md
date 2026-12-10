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

在首页输入对方的设备 ID 或可达的 IP 地址，点 **连接**。使用局域网 IP 时，请先在对方电脑开启 IP 直连。若需要跨网络组网，点首页 **Tailscale**，登录并按系统提示授权 VPN，再从设备详情点 **远程桌面**。应用会带入目标 IPv4 和默认端口 `52888`。使用自定义端口时，请在首页输入 `IP:端口`。

## 自动选路（1.7.9-7 起）

在 Windows、macOS 或 Android 首页直接点 **连接** 即可。WuDesk 会在后台从这台电脑已知的地址中选择，不需要单独开启。只有一个地址时，直接使用该地址。

要补充其他地址，可在首页输入目标的 Tailscale IPv4，打开 **备用地址**（1.7.9-7 中叫「自动选路」），关联同一台电脑的局域网 IPv4 或备用 9 位设备 ID。IP 可以附带端口，只需保存一次。用 **仅连当前地址** 跳过本次选路。已有连接不会在使用中自动断开切换。

- 同网时先尝试局域网地址。新版本成功连过的两个 IP 如果具有相同且唯一匹配的证书公钥，也能自动配对。设备 ID 需要手动关联。
- 异地优先使用 Tailscale。首次探测较慢或失败会再试一次。如果可用样本的最低 TCP 建连耗时仍达到 200 毫秒，且 Tailscale 确认正在中继、备用 ID 在线，再尝试 ID。ID 找不到或未响应时，尝试回到此前验证过的 Tailscale 路径。
- 如果两个 IP 都不可达，且允许 ID 连接、信令已连接、备用 ID 未明确离线，直接尝试 ID。没有关联其他地址的设备仍走原有连接流程。
- 地址和 ID 的密码分别保存。旧版未记录证书的地址首次自动选路时可能需要重新输入密码。密码错误不会触发自动轮试。打开会话的网络统计可看当前路径和 RTT，无法确认隧道状态时只显示 Tailscale。

## 通过 Tailscale 第一次连接

1. 在被控电脑上启动 WuDesk 或 CrossDesk，开启 **IP 直连**，记下直连端口和密码。默认端口为 `52888`。
2. 在两端登录同一 Tailscale 网络。桌面端打开 **Tailscale 设备**；安卓端从首页打开 **Tailscale**，在设备详情里点 **远程桌面**。首次连接时核对设备指纹，输入被控端的直连密码。
3. 如果两台电脑上独立安装的 Tailscale 已经互通，直接选 **通过 IP 添加**，输入对方的 Tailscale IP 和直连端口即可。安装 WuDesk 时，Mac 如检测到 /Applications/Tailscale.app，将复用官方客户端并停用内置服务，保留原有身份数据。没有官方客户端时使用内置服务。移除官方客户端后，重新安装 WuDesk 即可恢复内置服务。Windows 复用已有的 Tailscale 服务。

## 无人值守与网络

- Windows 和 macOS 运行 WuDesk 桌面程序时，默认在接通电源后防止系统因空闲自动睡眠。仍可锁屏和熄屏，可在设置里关闭「接通电源时防止自动睡眠」。此功能不能从关机、手动睡眠或合盖休眠中唤醒电脑。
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
