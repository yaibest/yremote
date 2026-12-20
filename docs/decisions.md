# 等你决定的事（2026-12-19）

每条写：要定什么、可选的做法、我的建议、定了以后我做什么。直接在每条后面写上你的决定（或者告诉我），我照着改设计和代码。“要你动手”的事（给权限、在场测试）在最后一节；卡住的完整清单在 [`blockers.md`](blockers.md)。

## A. 产品行为

### A1. 会话进程默认要不要降权（`agent-as-user`）

- 现状：默认是 SYSTEM（能操作锁屏、登录界面、UAC 弹窗、管理员权限的窗口）；服务目录里放 `agent-as-user` 才在正常桌面上用用户的权限跑（`service.md`）。
- 降权的好处：解析网络输入的进程大部分时间只有用户权限，被攻破时损失小。代价：**点不动以管理员权限运行的窗口**（Windows 的 UIPI），比如提升过的命令行、安装程序。
- 选项：(a) 默认 SYSTEM，降权是选项（现在这样）；(b) 默认降权，设置里能关；(c) 只做一种。
- 建议：(a)。远控的用户大多期望“什么都能点”，降权留给在意安全的人。
- 决定（2026-12-19，照建议）：(a)，默认 SYSTEM，降权是选项（服务目录里放 `agent-as-user`）。

### A2. 无人值守、没设访问密码时怎么办

- 现状：装成服务时，没设访问密码就**一律拒绝**（会话进程里没有界面可以点“允许”）。
- 选项：(a) 照旧拒绝，界面上提示“先设访问密码”；(b) 会话进程在用户桌面上弹一个确认框（有人在电脑前时可以点允许，没人时 30 s 后拒绝）；(c) 两者：有人登录时弹框，锁屏或没人登录时拒绝。
- 建议：(c)，和 UU、TeamViewer 的“有人值守 / 无人值守”一致。
- 决定（2026-12-19，照建议）：(c)。会话进程在没设访问密码时：有人登录、在桌面上（没锁屏、不是登录界面或 UAC）就弹系统的确认框（Windows `WTSSendMessageW`，macOS `CFUserNotification`，30 s 不答算拒绝，`os/ask_*.c`），给看 + 操作 + 声音；锁屏、没人登录时拒绝。

### A3. 各个按钮默认给哪些权限

- 现状：“允许看”= 看 + 声音；“允许控制”= 看 + 操作 + 剪贴板 + 文件 + 声音；访问密码进来的 = 对方要什么给什么（不含登录界面）。
- 要定：“允许看”带不带声音；“允许控制”带不带文件（安全设计里写的是临时码默认只能看、操作要另勾）；要不要在确认框里逐项勾选。
- 建议：确认框里加三个勾选（操作、剪贴板、文件），默认只勾“操作”；声音跟着“看”。
- 决定（2026-12-19，照建议）：确认框（窗口的、服务弹的）默认勾“操作”，声音跟着“看”；剪贴板、文件要另勾。每次都从这个默认开始，不记上次的。

### A4. 剪贴板自动同步到什么程度

- 现状：文字（≤ 60 KB）、图片（≤ 64 MB）自动同步；在文件管理器里复制的文件合计 ≤ 100 MB 时自动传过去并放上对方剪贴板，超过不传。
- 风险：复制一个大文件夹里的文件就自动开始传；密码管理器标了“别同步”的不会传（已处理）。
- 选项：(a) 现在这样；(b) 文件只通知不自动传，粘贴时再取（设计里的 `clip_offer`，要多做一步）；(c) 文件不走剪贴板，只能拖。
- 建议：(b)，但工作量大一些；先 (a) 也行，把 100 MB 改小（比如 20 MB）。
- 决定（2026-12-19，照建议）：先 (a)，复制的文件自动传的上限从 100 MB 改成 20 MB（`CLIP_FILES_AUTO`）；(b) 以后再做。

### A5. 安装服务时自动加防火墙规则

- 现状：102windev 上不通的根因是 Windows 在“公用”网络下自动加了**阻止**规则；我手动删掉、加了允许规则。
- 要定：`--install-service`（和以后的安装程序）是否自动：删掉针对 YRemote 的阻止规则、加一条入站允许规则（按程序路径，所有网络类型）。
- 建议：是。不做的话用户装完大概率连不上。卸载时一并删掉。
- 决定（2026-12-19，照建议）：是。`--install-service` 先删掉针对这个程序的所有规则（包括 Windows 自动加的阻止规则），再加一条入站允许规则“YRemote”（所有网络类型）；`--uninstall-service` 删掉它（`yr_firewall_allow` / `_remove`，Windows 用 `netsh`）。

## B. 平台和发布

### B1. 平台的 `yremote` 型号和套餐速率

- 要定：在平台仓库（Go）里加型号 `yremote`、设备表的远控属性，套餐里远控的中转速率（之前定过参考：中转档 12 Mbit/s、最低 3 Mbit/s）；**部署到测试平台要你同意**。
- 等它的功能：临时码、同账号设备列表（无人值守免密码）、会话记录报到平台、经中转的真实网络测试。
- 决定（2026-12-19）：做，直接部署到测试平台（每次先备份、旧容器留着）；YRemote 的 Free 档 3 Mbit/s、每月 10 GB（其他档在控制台的套餐里配）。已部署 `ycode-platform:0.1.5-yremote-2b4c7b0`。

### B2. 签名、安装包、更新、第一版

- macOS：用哪个 Developer ID 签名、要不要公证（公证会把安装包发给 Apple）。
- Windows：安装程序用什么（照 ycode 的打包）；签不签名（ycode 定过 Windows 不签）。
- 应用内更新：清单放哪（照 ycode 放 code.yai.best？）、自动下载默认关（照 ycode）。
- 第一个公开版本的时间和渠道；GitHub 上建不建仓库（之前说过建之前要问你）。
- 建议：照 ycode 的做法全套搬过来（minisign 签清单、code.yai.best、Windows 不签），先发测试版给自己用。
- 决定：

### B3. 合并 CUI 的改动、拆出 CUI / libnpf / kit

- ycode 的分支 `ycode/yremote-cui` 上有 3 个 CUI 提交（`926ec9cc`、`fb5fa8dd`、`c18c7605`：`cui_image_wrap`（Metal、D3D12）、低延迟呈现、按键钩子）。YRemote 现在从那个 worktree 构建。
- 要定：什么时候合进 ycode 的 master（会经 ycode 自己的测试）；CUI、libnpf、以及 ycode 的 kit / layout 拆成独立仓库的时间（你说过要拆，kit 跟着 CUI 走）。
- 建议：先合进 ycode master（改动都是新增接口，不影响 ycode），拆仓库等 YRemote 第一版之后。
- 决定（2026-12-19）：现在就拆。做了：`yaibest/CUI`、`yaibest/libnpf` 的 `ycode` 分支（保留历史，含这 3 个提交），`yaibest/cui-kit`（kit + layout 的 split / stack + look；Fluent 留在 ycode，经 `kit_host` 回调）；ycode 和 YRemote 都改成 submodule，libuv、yyjson、Monocypher 用上游仓库钉在 ycode 的版本。`ycode/yremote-cui` 分支和 worktree 已删（2026-12-19，你同意的；内容都在 fork 里）。

### B4. YRemote 的界面用不用 ycode 的 kit、Fluent

- 现状：界面直接用 CUI 写，文字是一张中英对照表，没有 ycode 的骨架、开合动画、虚拟化列表、Fluent 多语言。
- 选项：(a) 现在就把 kit / layout / lang 复制改名过来；(b) 等拆出共享组件层再接；(c) 保持简单。
- 建议：(b)，和 B3 一起做，省得复制两遍。
- 决定（2026-12-19）：(b)。界面照设计稿（`research/yremote-界面设计.html`）用 cui-kit 重做了（`src/app/window.c`，`docs/design/app.md` 的“实现”）。文字先保留中英表，Fluent 以后要时再抽成子仓库；“最近连过”存本地 `recent.json`（不存密钥）；请求连接的权限默认勾上次的选择。

### B5. libnpf 在有 VPN 时选网卡

- 现象：Mac 上 VPN 占着默认路由时，libnpf 按“有线优先”把 UDP 绑到 en0，可这台 Mac 去局域网主机的路由走 en1（两个网卡同一网段）。直连模式我已经改成不绕 VPN；经平台（要打洞）时还是会绑错。
- 选项：(a) 在 ycode 的 libnpf 里改成按“到对方的路由”选网卡，或者打洞时两个网卡都试；(b) 不改，碰到再说。
- 建议：(a)，改 libnpf 要按 ycode 的规矩走（它是 ycode 的代码）。
- 决定：

## C. 以后做不做

### C1. 手机控制端（第 7 批）

- iOS / Android 控制电脑：触控转鼠标、虚拟键盘。语言照 ycode 手机端的例外（Swift、Kotlin 只写界面）。计划里写了要你先同意。
- 决定：

### C2. 第 7 批的其他方向

- Linux 被控端（X11 先）、隐私屏（被控端黑屏）、接进 ycode（标签页里打开远程桌面）、局域网高画质档。
- 要定：先后顺序，或者哪些不做。
- 决定：

## D. 要你动手的（不用决定，但要你在场或给东西）

| 事 | 你要做的 | 解开什么 |
|---|---|---|
| Mac 的屏幕录制、辅助功能权限 | 系统设置里给 YRemote 打开 | Mac 当被控端（真实截屏、注入）、Mac 的声音截取 |
| Mac 装服务 | 运行一次 `sudo YRemote --install-service` | 没人登录时可连的 Mac、Mac 上的服务路径 |
| 锁屏 / UAC 测试 | 在 102windev 前锁一次屏再解开，或给一台能随便锁的虚拟机 | 安全桌面上的截屏和操作、降权模式的切换 |
| 跨两个真实网络 | 让一台机器换个网络（比如手机热点），或者 B1 的平台型号 | P2P、中转、限速中转的验收，1 GB 文件经中转 |
| 其他硬件 | NVIDIA / AMD 显卡的 Windows、接两块显示器的机器 | NVENC / AMF、多显示器 |
| Mac 剪贴板图片 / 文件 | 在场时复制一张图试一次（我测会冲掉你的剪贴板） | Mac 这半的剪贴板 |

## E. 102windev 现在的状态

- 装着 YRemote 服务（自动启动），目录 `C:\ProgramData\yremote`，访问密码 `d5zuh9cpgj`，密钥 `D9MMPV78AN6F`，端口 7300。
- 防火墙：删了自动生成的阻止规则，加了一条“YRemote”入站允许规则（按程序路径）。
- 要定：留着继续用，还是测完卸载、删目录、删规则（说一声我就清）。
- 决定（2026-12-19）：留着。
- 决定（2026-12-20，ycode 的第 18 批）：libuv、yyjson、Monocypher 改成和 ycode 同一份的 vendored 目录（不再是上游 submodule）；fork 的分支 `ycode` 改名 `yaibest`（GitHub 上旧名被规则禁止推送）；CUI、libnpf 的指针和 ycode 对齐。以后 ycode 的 ybase 换掉这里重复的 base / os。
- 决定（2026-12-20，ycode 第 18 批第 2 步）：base 和 os 里和 ycode 重复的换成 ybase（`third_party/ybase`）：`base/util` 的字符串、UTF-8、`snprintf`、分配和 `sha256` 删掉，用 `yb_*`；`os/files.c` 的建目录、改名、删除、是否存在走 ybase 的 `os/fs.h`；唤醒 UI 线程用 `yb_wake_ui`。留下的是 YRemote 自己的：带上限的字节缓冲（ybase 的 `yb_buf` 不限长）、按会话和桌面启动进程（`os/spawn.h`）、阻塞的单个 HTTPS 请求（`os/fetch.h`，ybase 的是异步的）、跨进程一致的微秒时钟（`os/time.h`）、App Nap、要求注意（Critical，ybase 的是 Informational 加角标）和语言（`os/desk.h`）、CJK 字体（`os/font.h`），以及剪贴板、管道、服务等只有 YRemote 用的；等 ycode 也要时再挪进 ybase。和 ybase 同名的头文件都改了名，免得同一个 include 路径找到两个文件。
