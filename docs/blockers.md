# 卡住的和要用户做的

`/loop` 实现各批时遇到的、自己解决不了的事，做完后统一告诉用户。每条写：哪一批哪一步、卡在哪里、需要谁做什么、在那之前绕过去的做法。

| 批 / 步 | 什么 | 需要 | 在那之前 |
|---|---|---|---|
| 1 / 7 | 跨两个真实网络的测试（P2P、只走中转、限速中转） | 用户：一个和 102windev 不在同一局域网的网络（例如 Mac 走手机热点）；以及平台的 `yremote` 型号（第 3 批步 1，部署要用户同意）。在那之前，实验台只能在本机用 netem 模拟，或者用 ycode 的型号凭证注册一台新主机（又要认领码） | netem 模拟了 RTT 30 / 125 ms、0.5–5% 丢包、4–50 Mbit/s 的路（`docs/lab.md`）；P0 在真实网络上测过 P2P（同一局域网）、香港 UDP 中转、WS 中转 |
| 1 / 5 | E8：控制端硬件解码能力（Windows、iOS、Android） | 对应的机器（第 4 批起） | 只报 Mac 上实测的能力 |
| 2 / 4 | CUI 的改动在 ycode 的分支 `ycode/yremote-cui`（worktree `ycode/.claude/worktrees/yremote-cui`，提交 `926ec9cc`）：`cui_image_wrap`、`cui_app_set_low_latency`、`cui_app_last_present`、按纹理等待 | 用户或负责 ycode 的会话把它合进 ycode 的 master（CUI 的 ctest 和改动前一样：3 项已知失败） | YRemote 的 CMake 在那个 worktree 存在时默认用它（`YREMOTE_YCODE_DIR`） |
| 2 / 2 | 屏幕录制权限：`YRemote.app` 当被控端要“屏幕录制”权限，只能由人在系统设置里给；这台 Mac 上 YCode 更新到 0.9.0 后，从 YCode 的终端里起的命令行程序也拿不到了（`SCShareableContent` 等用户的授权框） | 用户：系统设置 › 隐私与安全性 › 屏幕录制，允许 YRemote（和 YCode，测试用） | 实验台和界面用合成画面测；真实截屏的路径在 P0 和第 1 批前半测过（ScreenCaptureKit，变化时才出帧） |
| 2 / 5 | 界面没有用 ycode 的 kit、layout 和 Fluent：先直接用 CUI 写了侧栏 + 内容页，界面文字是 `src/ui/strings.c` 一张中英表，中文字体只接了 PingFang（`os/font_mac.m`） | 用户看要拿 ycode 的哪些（第 2 批步 5 的“先列清单”）：kit（列表、对话框、骨架、动画）、`ui/layout`（split、stack）、`ui/lang`（Fluent）、`ui/look/fonts.c`（完整的系统字体回退）；以及“和 CUI 一起独立出来”的时间 | 现在的界面能用；开合动画、骨架淡入、虚拟化的长列表这些 ycode 的规矩还没满足 |
| 2 / 7 | 第 2 批的验收要在真实网络上跑（同第 1 批步 7） | 同上 | 本机回环：查看端界面上 1080p60，截屏到解码完 14 ms（状态条） |
| 3 / 1 | 平台的型号 `yremote`、套餐按型号的中转速率、设备表的远控属性 | 在平台仓库（Go）里改并部署到测试平台：部署每次都要用户同意；套餐的具体数字用户定 | 直连（地址 + 密钥）和经平台的设备（编号 + 临时码，用平台配置里现有的型号）都能连；无人值守的“同账号设备列表”等它 |
| 3 / 2 | 注入要“辅助功能”权限（被控端），快捷键直通的事件监听要“输入监控”或“辅助功能”（控制端） | 用户在系统设置里给 YRemote 授权 | 输入从控制端到被控端的整条路在实验台上验证过（`--log-input`：6 s 收到 55 个按键）；真正注入到系统要权限 |
| 3 / 3 | 光标：同步的是“种类”（箭头、手形、I 形、调整、移动、禁止），应用自己画的光标显示成箭头 | — | 形状图以后要时再加（`YR_CUR_SHAPE` 已定义） |
| 3 / 5 | 剪贴板只同步 ≤ 60 KB 的文字（一条消息），更大的和图片、文件走文件通道（第 6 批） | — | 超过的不同步 |
| 3 / 6 | 同账号的无人值守（设备列表里点一下就连） | 平台的型号 `yremote`（同 3 / 1） | 无人值守用访问密码（已做）：设了密码，被控端不再弹确认 |
| 4 / 6 | Mac ↔ 102windev 跨机器测试：两台机器之间 UDP 不通（Mac ping 不到 192.168.1.33，ssh 走的是代理），直连的实验台两个方向都连不上 | 用户：让两台在同一个能直通的网络里，或者给平台的 `yremote` 型号（3 / 1）走中转 | Windows 上回环测了被控端和控制端全程（`docs/lab.md` 的“Windows”） |
| 4 / 3 | NVENC、AMF 自己的接口（超低延迟、LTR / RFI、HEVC 4:4:4）：102windev 只有 Intel 核显 | 一台 NVIDIA、一台 AMD 显卡的 Windows | Media Foundation 的硬件编码器（三家都在它后面）；恢复用关键帧 |
| 4 / 5 | Windows 控制端：CUI 的 D3D12 不能直接用 D3D11 的纹理（`cui_image_wrap` 返回 0）；系统 HEVC 解码器慢一帧 | 在 ycode 的 CUI 里加 D3D11 → D3D12 的共享纹理（`cui_image_wrap` 的 Windows 实现）；DXVA 硬件解码 | 解码出 NV12，CPU 转 RGBA，`cui_image_update` 上传（1080p 每帧约 8 MB）；HEVC 标成不适合实时，选 H.264 |
| 4 / 4 | Windows 上的按键注入没在真机上验（会往前台窗口里打字）：要一个人在 102windev 前面，或者 4 / 6 通了以后从 Mac 控它 | 同 4 / 6 | `yremote-lab oscheck` 在控制台会话里验过：鼠标移动落点准确（1/4、3/4 处误差 0）、剪贴板中文来回一致、光标种类能读；键码表有单元测试，`SendInput` 用扫描码 |
| 4 / 2 | WGC（Windows.Graphics.Capture）没做：它是 WinRT 接口，C 里要手写 COM 的 vtable；Desktop Duplication 够用（不带光标、只在变化时出帧） | — | Desktop Duplication；按 `max_h` 缩小没做（编码器按原尺寸编） |
| 5 / 3 | 安全桌面（登录界面、UAC、锁屏）上截屏和注入没验：要锁一次 102windev 的屏、再用密码解开，或者弹一次 UAC；远程只能锁、解不开（解锁要那台机器的登录密码，不该由我输） | 用户：在 102windev 前面（或给一台可以随便锁的 Windows 虚拟机） | 截屏和注入的线程都跟着输入桌面走（`OpenInputDesktop` + `SetThreadDesktop`），代码已在；`SendSAS`（Ctrl+Alt+Del）没做 |
| 5 / 2 | 装了服务时，窗口经服务去控别人（界面 ↔ 服务的本机管道，按用户隔离）没做：现在窗口自己开 libnpf 实例去连（一台电脑两个实例） | 工作量：一套界面用的管道协议（viewer 那一侧的 node.h 调用：connect、ask、媒体帧收）+ 按用户的令牌认证；技术上和会话进程的管道同一个路子 | 窗口照旧能控别人；被控交给服务 |
| 5 / 4 | 切换用户、注销、RDP、重启后的自动恢复：代码按控制台会话的变化重起会话进程，但每一种都没实测（要在 102windev 上切换用户、重启） | 用户同意重启 102windev，或一台虚拟机 | 服务开机自启（延迟启动）、崩溃后由服务管理器重起 |
| 5 / 5 | macOS 的 LaunchDaemon / LaunchAgent：plist 写了、没装过（要 root）；登录窗口（LoginWindow）的会话进程没做 | 用户：`sudo YRemote --install-service` 一次，并给屏幕录制、辅助功能权限 | `yremote-lab service` 在本机跑通了同一套服务和管道 |
| 5 / 6 | 安装包（Windows 的安装程序装服务、macOS 的 pkg 装 plist） | 第 6 批的打包一起做（照 ycode 的打包） | 命令行 `--install-service` / `--uninstall-service` |
| 5 / 7 | 安全审查做了（`docs/security-review.md`），修了 3 个问题；留下的：会话进程是 SYSTEM 又解析网络输入、macOS 会话进程读不到服务目录的设置、管道没有一次性令牌、临时码的防社工文案、`SendSAS` | 前两项是下一步的工作量；文案等平台型号 | 解析都有上限和 fuzz；服务模式没有访问密码就拒绝 |
| 6 / 声音 | macOS 截取这台 Mac 的声音（ScreenCaptureKit 的音频）没做；macOS 的播放（AudioQueue）没在这台 Mac 上放出声来测 | 屏幕录制权限（同 2 / 2）；放声音的测试等用户在场时做 | Windows 的截取和播放实测通了（`docs/audio.md`）；Mac 当控制端时能播 Windows 来的声音（代码在，没听过） |
| 6 / 文件 | 1 GB 经真实中转的验收（被控端发给控制端、按 RTT 让着画面都已做） | 真实网络（同 1 / 7） | 50 MB 经 netem 测过，期间画面 60 fps |
| 6 / 多显示器 | 多块屏同时看：没有两块屏的机器 | 用户：一台接两块显示器的 Mac 或 Windows | 只看主屏（协议里已有显示器列表和 `view` 选屏） |
| 6 / 剪贴板 | 图片和文件做了（`docs/files.md`），Windows 上验过；macOS 的那半没在这台 Mac 上测（会冲掉剪贴板），两台机器之间没测 | 用户在场时在 Mac 上复制一张图试一次；跨机器同 4 / 6 | 文字照旧 |
| 6 / 记录 | 会话记录报给平台（同账号）没做 | 平台的 `yremote` 型号（3 / 1） | 本地记录已有（`sessions.log`） |
| 6 / 安装包 | 签名、公证（macOS Developer ID）、Windows 安装程序、应用内更新（minisign 签的清单）、更新服务器 | 用户：签名身份和公证（会把包发给 Apple）、更新放在哪（照 ycode 的 code.yai.best？）、发版时间 | `tools/package.sh`：未签名的 `YRemote-0.1.0-macos.zip`（ad hoc 签名）和 `-windows.zip`（要 VC 运行库）可以拿去试 |
| 6 / 发版 | 第一个公开版本 | 用户定时间和渠道 | — |
