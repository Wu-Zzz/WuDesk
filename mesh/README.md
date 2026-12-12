# WuDesk

`mesh` 分支提供内置 Tailscale 的 CrossDesk。桌面端支持 Apple Silicon Mac 和 Windows x64，安卓控制端支持 ARM64。

## 安装和连接

在 [桌面构建](https://github.com/Wu-Zzz/WuDesk/actions/workflows/mesh-desktop.yml) 或 [安卓构建](https://github.com/Wu-Zzz/WuDesk/actions/workflows/mesh-android.yml) 里选择 `mesh` 分支上成功的运行，下载对应平台的 artifact 并解压。安卓 CI 产出待签名的 Release APK。安装请使用本仓库正式 Release 中以固定密钥签名的 APK。

桌面端启用 WuDesk 的 IP 直连，打开「Tailscale 设备」并登录。两端登录同一 tailnet 后，选择在线的被控电脑，确认设备指纹并输入这台电脑的直连密码。Android 默认打开远程桌面，可直接输入 ID、IP 或域名。需要组网时从首页点「Tailscale」，再点设备旁的「连接」。被控端可运行 WuDesk 或 CrossDesk，需开启 IP 直连，默认端口为 52888。

Windows 安装器可复用已有的 Tailscale 服务。Mac 默认使用内置服务，系统 Tailscale VPN 活跃时让出隧道。独立客户端管理的连接无法执行内置策略，桌面端对这类组网地址会尝试已知的设备 ID。设备窗口每两秒刷新一次。在线设备排在前面，离线设备也可以点击尝试连接。最近 3 分钟有加密握手时，客户端会在在线状态缺失或为离线时显示最近连通迹象。

## 内置 Tailscale 的传输策略

内置节点允许 UDP 直连和一台经过身份校验的 Peer Relay。DERP 只传递发现和打洞消息。直连失效时，活动节点自动重新探测公网端点并通知对方。建立 IP 会话后，被控端可通过已授权的控制通道发送公共服务的 9 位 ID。控制端只在地址、端口和指纹与成功记录一致时使用此 ID。普通前台连接遇到网络故障时会自动尝试一次 ID，保留仅观看选项。若已有匹配指纹和已保存密码的同网段局域网记录，会先尝试该地址。不同目标各自读取保存的密码。没有 ID 时在首页提示输入，取消连接或身份验证失败时不会自动切换。

该限制作用于**内置节点承载的所有流量**。系统独立客户端、已发行的旧版本及连接对端各自执行自己的网络策略。严格限制双向流量需要两端均使用带此策略的内置节点。连接指定中继主机本身时只能直连，或改用 ID。

构建时用 `WUDESK_RELAY_SHA256` 指定中继节点稳定 ID（Tailscale 状态中的 `ID` 字段，原始 UTF-8 字符串，无换行）的 SHA-256 小写十六进制摘要。也可以把摘要保存在本地 `~/.config/WuDesk/peer-relay.sha256`。GitHub Actions 使用同名仓库变量。留空时只允许直连。中继还需要 Tailscale 网络授权。删除节点并重新注册后，需重新核对稳定 ID。

在有 Go 工具链的机器上运行 `python3 mesh/transport/policy.py --test <对应版本的Tailscale源码目录>`，可验证重打洞、直连优先、节点授权和 DERP 数据拦截。

## 发布规则

每次发布新版时，将 Release 设为正式版并标记 Latest。版本格式为上游主版本加 WuDesk 补丁号，例如 `1.7.8-5`。各平台安装包及校验值核验后再公开；若某个平台尚未出包，在发布说明中明确写出。只有用户明确要求测试预览时才使用预发行。

安卓单独发版时，更新 `mesh/version.json` 中的 `downloads.android-arm64.version` 和 `androidVersionCode`。保留顶层桌面版本与已发布的桌面签名记录，在新 Latest 中同时提供原版桌面安装包，避免影响桌面 OTA。安卓包的版本名由安卓下载项决定。

## 通过 PR 合并官方更新

本仓库 fork 自 [kunkundi/crossdesk](https://github.com/kunkundi/crossdesk)。`dev` 分支跟随官方，`mesh` 保存整合代码。首个整合版本基于官方发布标签 `v1.7.8-1-20261201`。

1. 在 fork 的 `dev` 分支使用 **Sync fork** 更新，或运行 `gh repo sync Wu-Zzz/WuDesk -b dev`。
2. 跟进正式版时，在本地从最新 `mesh` 创建升级分支，获取官方标签并用 `git merge <官方标签>` 合并。若准备跟进整个开发分支，也可以选择 `origin/dev`。如有冲突，在升级分支中解决。
3. Android 原生库和 Java 客户端由同一提交构建。发布时更新 [Mesh 版本清单](version.json)，三个安装包构建通过后，按下方步骤生成带签名的发布清单。客户端通过这个发布清单检查更新。
4. 把升级分支推到 **Wu-Zzz/WuDesk**，在这个 fork 内创建目标分支为 `mesh` 的 PR。检查桌面打包、安装和 Android 构建结果。合并时选择 **Create a merge commit**，保留官方版本的提交历史，供下次升级使用。

桌面的 Tailscale 版本和提交号在 [构建脚本](build.py) 中，Tailscale Android 的提交号在 [安卓工作流](../.github/workflows/mesh-android.yml) 中，均可单独开升级 PR。

## 本地桌面构建

在仓库根目录运行 `python3 mesh/build.py`。需要 Git、Go、Xmake 和相应平台的原生编译工具，Windows 还需 NSIS。脚本编译当前分支的 CrossDesk，安装包写入 `dist/`。

## 桌面更新签名

1. 更新 `mesh/version.json` 中的版本、Android 版本号和更新说明。正式标签使用 `wudesk-v<版本>`，例如 `wudesk-v1.7.8-6`。将已通过构建来源和摘要核对的安装包放在独立发行目录中。
2. 在持有 Ed25519 私钥的发布 Mac 上运行 `python3 mesh/sign_updates.py <发行目录>`，需要 Python 的 cryptography 库。脚本会核对构建公钥，签署平台、版本、文件名、下载地址、长度和 SHA-256，并生成 `mesh-version.json`。同目录下应放置固定签名的安卓 APK，由脚本记录其大小、下载路径与 SHA-256。安卓客户端还会检查包名、版本号和已安装应用的签名证书。私钥仅保存在本地，勿上传到 Git 仓库、Actions 或 Release。请将原密钥加密备份，直接换公钥会导致旧版无法验证后续更新。
3. 在签名后生成 `SHA256SUMS`，和三个平台的安装包、带签名的 `mesh-version.json` 一起上传。不要用源文件覆盖签名清单。若重新打包，须重新验包、签名并生成校验值。
4. 使用 [升级验证工作流](https://github.com/Wu-Zzz/WuDesk/actions/workflows/mesh-ota.yml) 指定带同一公钥的低版本构建、候选构建及公开签名清单。发布前验证安装、启动回执和 IP 连接偏好。发布后使用 live 模式验证下载。macOS 的交互测试止于请求系统授权，安装测试在独立机器上使用已有的管理员权限。

三端组网的诊断及测试范围见[连接排查](TAILSCALE_CHECKS.md)。
