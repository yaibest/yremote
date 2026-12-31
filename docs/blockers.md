# 卡住的和要用户做的

`/loop` 实现各批时遇到的、自己解决不了的事，做完后统一告诉用户。每条写：哪一批哪一步、卡在哪里、需要谁做什么、在那之前绕过去的做法。

| 批 / 步 | 什么 | 需要 | 在那之前 |
|---|---|---|---|
| 1 / 7 | 跨两个真实网络的测试（P2P、只走中转、限速中转） | 用户：一个和 102windev 不在同一局域网的网络（例如 Mac 走手机热点） | 平台好了（12-19，3 / 1）：经测试平台 Mac ↔ 102windev 的服务 P2P 11 ms；强制中转（香港）RTT 140 ms、30 fps、1.1 Mbit/s 无丢包（`docs/lab.md` 的“经平台”）；两边都在同一局域网，真正跨网络的打洞还没测 |
| 1 / 5 | E8：控制端硬件解码能力（Windows、iOS、Android） | 对应的机器（第 4 批起） | 只报 Mac 上实测的能力 |
| 2 / 4 | ~~CUI 的改动在 ycode 的分支 `ycode/yremote-cui`~~ 已解决（2026-12-19，B3）：三个提交进了 `yaibest/CUI` 的 `ycode` 分支，ycode 和 YRemote 都用它作 submodule | — | — |
| 2 / 2 | 屏幕录制权限：`YRemote.app` 当被控端要“屏幕录制”权限，只能由人在系统设置里给；这台 Mac 上 YCode 更新到 0.9.0 后，从 YCode 的终端里起的命令行程序也拿不到了（`SCShareableContent` 等用户的授权框） | 用户：系统设置 › 隐私与安全性 › 屏幕录制，允许 YRemote（和 YCode，测试用） | 实验台和界面用合成画面测；真实截屏的路径在 P0 和第 1 批前半测过（ScreenCaptureKit，变化时才出帧） |
| 2 / 5 | ~~界面没有用 ycode 的 kit、layout 和 Fluent~~ 已解决（2026-12-19，B4）：窗口用 YKit 重做（`src/app/window.c`）；文字还是 `src/ui/strings.c` 的中英表（Fluent 等要时再抽） | — | — |
| 2 / 7 | 第 2 批的验收要在真实网络上跑（同第 1 批步 7） | 同上 | 本机回环：查看端界面上 1080p60，截屏到解码完 14 ms（状态条） |
| 3 / 1 | ~~平台的型号 `yremote`、按型号的中转速率~~ 已做并部署（12-19，`ycode-platform` `2b4c7b0`）：型号、按型号的速率和额度（Free 3 Mbit/s、10 GB）、`device_list` | — | — |
| 3 / 2 | 注入要“辅助功能”权限（被控端），快捷键直通的事件监听要“输入监控”或“辅助功能”（控制端） | 用户在系统设置里给 YRemote 授权 | 输入从控制端到被控端的整条路在实验台上验证过（`--log-input`：6 s 收到 55 个按键）；真正注入到系统要权限 |
| 3 / 3 | 光标：同步的是“种类”（箭头、手形、I 形、调整、移动、禁止），应用自己画的光标显示成箭头 | — | 形状图以后要时再加（`YR_CUR_SHAPE` 已定义） |
| 3 / 5 | 剪贴板只同步 ≤ 60 KB 的文字（一条消息），更大的和图片、文件走文件通道（第 6 批） | — | 超过的不同步 |
| 3 / 6 | 同账号的无人值守：登录、“我的设备”做了（12-19）；第一次连一台还是要编号 + 临时码（或访问密码），之后只要编号（libnpf 记住了两边的密钥）；被控端认“主人账号”的直接放行，但控制端每台目标一个身份、没登录，所以现在用不上 | 要“第一次也不用码”：控制端按账号连（libnpf 的 `grant_get`，平台签发凭证），平台和 libnpf 都要做 | 信任的设备（勾“以后不用再问”）、访问密码（可在控制端记住）|
| 4 / 6 | ~~Mac ↔ 102windev 跨机器测试~~ 已解决：局域网直连（防火墙规则，12-19）和经平台（编号 + 临时码 + 访问密码，P2P 11 ms）都通了 | — | — |
| 4 / 3 | NVENC、AMF 自己的接口（超低延迟、LTR / RFI、HEVC 4:4:4）：102windev 只有 Intel 核显 | 一台 NVIDIA、一台 AMD 显卡的 Windows | Media Foundation 的硬件编码器（三家都在它后面）；恢复用关键帧。NVIDIA、AMD 的在它后面收不收新码率也没验：Intel 的固定码率下不收，2026-12-25 才发现（`lab.md`） |
| 4 / 5 | Windows 控制端不拷贝上屏：做了（DXVA + 共享纹理 + CUI 的 D3D12 `cui_image_wrap`，`docs/lab.md`）；CUI 的改动已在 `yaibest/CUI` 的 `ycode` 分支（同 2 / 4） | — | — |
| 4 / 4 | 键盘：真的键盘和真的输入法没验（2026-12-24 重写了抓键和“用本机输入法打字”）；Windows 上两个锁的 8 种组合只验了 3 种（102windev 锁着屏） | 用户：装上新版后，Windows 控制端按 Win、Alt+Tab、Ctrl+Alt+Del 后再打字，两个系统上各用中文输入法打几句；102windev 解锁时跑一次 `yremote-lab keycheck` | 注入和抓键用注入的键在两个系统上验过（`docs/lab.md` 的“键盘”）；`yremote-lab oscheck` 在控制台会话里验过：鼠标移动落点准确（1/4、3/4 处误差 0）、剪贴板中文来回一致、光标种类能读；键码表有单元测试，`SendInput` 用扫描码 |
| 4 / 2 | WGC（Windows.Graphics.Capture）没做：它是 WinRT 接口，C 里要手写 COM 的 vtable；Desktop Duplication 够用（不带光标、只在变化时出帧） | — | Desktop Duplication；按控制端窗口缩小做了（2026-12-20，D3D11 视频处理器，`capture_dxgi.c`） |
| 5 / 3 | 安全桌面（登录界面、UAC、锁屏）上截屏和注入没验：要锁一次 102windev 的屏、再用密码解开，或者弹一次 UAC；远程只能锁、解不开（解锁要那台机器的登录密码，不该由我输） | 用户：在 102windev 前面（或给一台可以随便锁的 Windows 虚拟机） | 截屏和注入的线程都跟着输入桌面走（`OpenInputDesktop` + `SetThreadDesktop`），代码已在；`SendSAS`（Ctrl+Alt+Del）没做 |
| 5 / 2 | 装了服务时窗口经服务去控别人：做了（`docs/service.md`），Mac 和 Windows 上用实验台的服务测过；真装上的服务 + 真窗口没测（Mac 要 root，Windows 测完要卸） | 用户在场装一次服务时一起看 | — |
| 5 / 4 | 切换用户、注销、RDP、重启后的自动恢复：代码按控制台会话的变化重起会话进程，但每一种都没实测（要在 102windev 上切换用户、重启） | 用户同意重启 102windev，或一台虚拟机 | 服务开机自启（延迟启动）、崩溃后由服务管理器重起 |
| 5 / 5 | macOS 的 LaunchDaemon / LaunchAgent：plist 写了、没装过（要 root）；登录窗口（LoginWindow）的会话进程没做 | 用户：`sudo YRemote --install-service` 一次，并给屏幕录制、辅助功能权限 | `yremote-lab service` 在本机跑通了同一套服务和管道 |
| 5 / 6 | 安装包（Windows 的安装程序装服务、macOS 的 pkg 装 plist） | 第 6 批的打包一起做（照 ycode 的打包） | 命令行 `--install-service` / `--uninstall-service` |
| 5 / 7 | 安全审查做了（`docs/security-review.md`），修了 3 个问题；留下的：会话进程是 SYSTEM 又解析网络输入、macOS 会话进程读不到服务目录的设置、管道没有一次性令牌、临时码的防社工文案、`SendSAS` | 前两项是下一步的工作量；文案等平台型号 | 解析都有上限和 fuzz；服务模式没有访问密码就拒绝 |
| 6 / 声音 | macOS 截取这台 Mac 的声音（ScreenCaptureKit 的音频）没做；macOS 的播放（AudioQueue）没在这台 Mac 上放出声来测 | 屏幕录制权限（同 2 / 2）；放声音的测试等用户在场时做 | Windows 的截取和播放实测通了（`docs/audio.md`）；Mac 当控制端时能播 Windows 来的声音（代码在，没听过） |
| 6 / 文件 | 1 GB 经真实中转的验收（被控端发给控制端、按 RTT 让着画面都已做） | 真实网络（同 1 / 7） | 50 MB 经 netem 测过，期间画面 60 fps |
| 6 / 多显示器 | 选屏、插拔、换分辨率做了（2026-12-19，`docs/design/video.md` 的“多显示器”），实验台的多屏合成画面上测过（`tools/lab/displays-check.sh`）；同时看全部没做；真的两块屏没测 | 用户：一台接两块显示器的 Mac 或 Windows | — |
| 6 / 剪贴板 | 图片和文件做了（`docs/files.md`），Windows 上验过；macOS 的那半没在这台 Mac 上测（会冲掉剪贴板），两台机器之间没测 | 用户在场时在 Mac 上复制一张图试一次；跨机器同 4 / 6 | 文字照旧 |
| 6 / 记录 | 会话记录报给平台（同账号）没做 | 平台的 `yremote` 型号（3 / 1） | 本地记录已有（`records.jsonl`） |
| 6 / 安装包 | 签名、公证（macOS Developer ID）、Windows 安装程序、应用内更新（minisign 签的清单）、更新服务器 | 用户：签名身份和公证（会把包发给 Apple）、更新放在哪（照 ycode 的 code.yai.best？）、发版时间 | `tools/package.sh`：未签名的 `YRemote-0.1.0-macos.zip`（ad hoc 签名）和 `-windows.zip`（要 VC 运行库）可以拿去试 |
| 6 / 发版 | 第一个公开版本 | 用户定时间和渠道 | — |
| 9 / S5 | 降速时路由器积压约 1 s，公网中转基线已测 | Mac 换手机热点，另一端留在家用网络，配合测试一次带宽骤降 | 保留原拥塞控制，见 `lab.md` |
| 10 / X2 | 分片编码、边编边发：102windev 的 Intel 编码器不按片输出（`SliceGenerationMode` 不支持），NVENC 没有机器 | 一台 NVIDIA 显卡的 Windows（同 4 / 3） | 整帧编、整帧发 |
| 11 / T5 | 断开后锁屏：102windev 锁上以后要密码才能解开（同 5 / 3），没实测；macOS 没有公开的锁屏 | 用户在 102windev 前面（或一台可以随便锁的虚拟机） | 代码在（`LockWorkStation`），对方不能锁时那一项是灰的 |
| 11 / T3 | Ctrl+Alt+Del（`SendSAS`）：只有服务的会话进程（SYSTEM）可以发，还要系统策略允许软件发（`SoftwareSASGeneration`），没实测 | 同 5 / 3 | 被控端不是 SYSTEM 时那一项是灰的 |
| 13 / S1、S2、S5 | 102windev 的屏幕锁着：UAC 弹窗（登录、注销、装服务、“远程工具”开关、清空记录）、收到的文件的所有者、“下载”换成指向 `C:\Windows` 的链接、切换用户都没实测 | 用户：在 102windev 前解锁一次，一起过一遍 | 单元测试和锁屏状态下的服务测过 |
| 13 / S6、T1–T5 | 装好的 Windows 服务上的标志条、文件标签、终端、端口映射、防窥；远程桌面经映射真的登录一次 | 同上，先装新版 | 用 102windev 上的实验台被控端测过 |
| 13 / T5 | 防窥用手机拍屏（含开始菜单、通知）；本机按住 Esc 5 s；macOS 锁本机输入；NVIDIA / AMD、Windows 10、多屏 | 用户在两台机器前各试一次；macOS 要“辅助功能”权限 | 程序读截屏核对过；控制端画面正常 |
| 13 / T6 | 真的重启、注销 102windev 和这台 Mac，看自动连回；macOS 要在弹出的“自动化”提示里点允许 | 用户同意重启 | 实验台里被控端停 90 s 再起，自动连回 |
| 13 / T6 | 远程开机：拿一台关着的、插网线的电脑试（102windev 只有无线，叫不醒） | 用户：一台插网线、主板里开了“网络唤醒”的电脑 | 唤醒包在 UDP 9 上收到，内容正确 |
| 13 / P2 | 虚拟屏：建议不做（J5） | 用户定 | 没显示器的机器插 HDMI 假负载 |
| 13 / 打包 | Windows 安装程序的改动没实际打过包；macOS 签名包新加的 entitlement 没签过；macOS x64、Windows arm64 没有终端（没有对应的 `libghostty-vt`） | 发版前打一次包 | — |
| 13 / 推送 | ~~五个仓库只在本机，没推送~~ 2026-12-23 推了（先并入 cui、ykit 远端的新提交，YKit 0.22.0）；还剩 ycode 要钉到同样的提交并跟着改接口 | ycode 那边 | — |
| 平台 | ~~`ycc.yai.best` 连不上~~ 能正常访问（2026-12-23 复查：这台 Mac 和 102windev 都是 200，连接 66–83 ms），当时是网络问题。平台已更新到 `c9db34f`，经平台的登录、直连、中转都量过了（`lab.md`“先接通，再升直连”）。没量的：两边在不同网络时真的打洞 | 一台不在这个网络里的电脑（手机热点也行） | 同一公网 IP 后面的直连、香港中转 |
| 引擎 / 编码器停住 | 系统的编码器一直不返回时（2026-12-28 在 GitHub 的 macOS 虚拟机上多次遇到，真机上没见过），编码线程拿着 `enc_lock` 等，`host.c` 的 `tick_run` 接着等这把锁，所有控制端都没人管了，`yr_host_close` 也回不来 | 用户定要不要做：编码超过几秒没返回就放弃这个编码器、换一个，`tick_run` 不等 `enc_lock` | 没有保护；只能结束进程 |
| 14 / 7 共用的手机组件 | `third_party/yremote-kit` 和 libyremote 0.2.0 的提交只在本机，GitHub 上还没有 `yaibest/yremote-kit` 这个仓库 | 建公开仓库，先推 libyremote 的 `main`，再推 yremote-kit 的 `main`，然后才能推 YRemote | CI 和别人的克隆取不到这两个提交 |
