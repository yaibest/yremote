# YRemote 设计

2026-12-19 · 计划见 [`../plans/README.md`](../plans/README.md)

这一组文档只回答“做成什么样、为什么”；“先做哪个、做到什么算完”在 plans 里。条目做完后，实现说明写进 `docs/` 下对应的文件，这里的设计跟着改成现状。

## 一句话

一个程序，装上就既能被控也能控别人。画面：硬件 HEVC 低延迟编码（双方都能解就 4:4:4），丢包时从对方确认过的长期参考帧恢复、不发关键帧，FEC 按丢包率调，单帧有上限，静止不发、停下补清晰；输入走可靠通道、光标在控制端本地画。全部跑在 libnpf 的一次会话里（P2P 优先，打不通走中转），账号、设备、配对用 ycode 的平台。

## 来源

| 来源 | 日期 | 这里用到的 |
|---|---|---|
| ycode 的 P0 验证（分支 `ycode/desk-p0`，`spike/desk/README.md`） | 12-18 | libnpf media 流在各种网络下的实测、CUI 显示视频的实测、真实网络（P2P、UDP 中转、WS 中转）的单程延迟 |
| `ycode/research/ycode-远程桌面编解码调研.html` | 12-18 | 各远控产品的做法（只看文档）、编码手段的排序、各平台硬件编解码的能力、可用的软件编解码和许可证、实验 E1–E11 |
| `ycode/research/ycode-远程桌面方案.html`（第二版） | 12-18 | 本设计的前身：定位、功能范围、延迟预算、分阶段 |
| ycode 第 16 批（打洞）的实测（`ycode/docs/plans/16-punch.md`） | 12-18 | 24 小时 134 条真实呼叫：打洞的 74% 直连、占全部接通的 54%；S1 单轮 P50 24 ms，S3 约 1.4 s |

报告是当时的记录，不再更新；两边不一致时以这里为准。

## 已定的决定

| 决定 | 日期 | 影响 |
|---|---|---|
| 做完整的远程控制产品（对标 UU 远程、TeamViewer），不是“预览窗口” | 12-18 | 全部 |
| 公网优先；局域网极致档不做 | 12-18 | [`video.md`](video.md) |
| 名字 YRemote / yremote；单独的仓库 | 12-19 | [`../../CLAUDE.md`](../../CLAUDE.md) |
| 先做独立的 YRemote，做好再考虑接进 ycode | 12-19 | [`architecture.md`](architecture.md) |
| CUI、libnpf 先复用 ycode 仓库里的，以后由用户独立出来 | 12-19 | [`architecture.md`](architecture.md) |
| 在平台上用新的型号 `yremote`；账号、设备表、配对、打洞、中转和 ycode 共用 | 12-19 | [`platform.md`](platform.md) |
| 中转的带宽由平台按套餐限速，客户端只跟着拥塞控制走；远控的套餐给比 ycode 高的中转速率 | 12-19 | [`platform.md`](platform.md)、[`video.md`](video.md) |
| 编码用硬件 HEVC 低延迟；丢包用长期参考帧恢复；软件编码只兜底 | 12-18 | [`video.md`](video.md) |
| 被控端先 Windows 和 macOS；Windows 有 SYSTEM 服务（无人值守、登录界面、UAC） | 12-18 | [`host.md`](host.md) |
| 一台电脑一个 libnpf 实例：放在常驻的进程里（装了服务就在服务里，没装就在界面进程里），控制端也用它，不另开 | 12-19 | [`architecture.md`](architecture.md)、[`security.md`](security.md) |
| macOS 的 bundle id 用 `best.yai.yremote` | 12-19 | [`host.md`](host.md) |
| 控制画面是主窗口里的全屏内容页（和 ycode 的会话页一样：左边侧栏、右边内容），不单开窗口；内容区顶上是标签页，12-21 由“不用标签”改成用标签；12-24 定：前台设备的每块屏、文件、端口映射直接就是标签，断开放在标签条最右边 | 12-19、12-21、12-24 | [`app.md`](app.md) |
| 中转速率的参考数字：中转档 12 Mbit/s（1080p60 清楚），保底 3 Mbit/s；套餐的具体数字在平台上配 | 12-19 | [`platform.md`](platform.md) |
| 接进 ycode：第一版发出以后再做；YRemote 拆成独立的库 `yaibest/libyremote`；被控端是 ycode 里的 `--desk-agent`（Windows 可选装 SYSTEM 服务），控制端在 ycode 的标签页里；两边各开 `yremote` 型号的节点，经 ycode 的连接交一次性凭据；SSH 和 Linux 的环境不做 | 12-22 | [`embed.md`](embed.md) |
| 常规功能补齐（第 13 批）：文件、剪贴板文件、终端、端口映射都在登录用户身份的单独进程里做；每项一个新权限、默认关；只给凭访问密码或账号进来的 | 12-23 | [`tools.md`](tools.md)、[`security.md`](security.md) |
| 设了访问密码，同账号的设备也要输（可在被控端本机关掉）；密码验证改成 CPace，不留旧协议 | 12-23 | [`security.md`](security.md) |
| 安全审查的“高”没修完，不发公开版本、不加新功能 | 12-23 | [`../security-review-2.md`](../security-review-2.md) |
| 手机端：先 iOS、先做独立的应用；只做控制端；Swift、Kotlin 只在 `apps/` 里写界面和系统接口；画面组件是 `apps/` 里独立的模块，不进 libyremote | 12-25 | [`mobile.md`](mobile.md) |
| 手机竖着拿时上面是画面、下面是触摸板，按宽窄排不按机型；“所有窗口”“显示桌面”发系统默认的快捷键，不加协议 | 12-28 | [`mobile.md`](mobile.md) |
| 手机的画面和文件页拆成公开的仓库 `yaibest/yremote-kit`，YRemote 和 ycode 的手机应用都用；一次性凭据能明确带上文件和端口映射，终端不行 | 12-31 | [`mobile.md`](mobile.md)、[`security.md`](security.md) |

## 文件

| 文件 | 内容 |
|---|---|
| [`architecture.md`](architecture.md) | 模块和分层、进程、线程、依赖、上限、延迟预算 |
| [`video.md`](video.md) | 截屏、编码器的选择和协商、码率和档位、抗丢包、静止画面、多显示器 |
| [`transport.md`](transport.md) | libnpf 之上的服务和流、控制消息、帧头、确认和测量、背压、路径切换 |
| [`input.md`](input.md) | 光标、鼠标、键盘（扫描码和文字）、快捷键直通、剪贴板 |
| [`host.md`](host.md) | 被控端：Windows 的服务和会话进程、macOS 的守护进程和代理、权限、开机自启 |
| [`security.md`](security.md) | 有人值守和无人值守、确认、权限分项、被控标志、记录、威胁模型 |
| [`tools.md`](tools.md) | 文件（双栏）、终端、端口映射、防窥、虚拟屏、电源和录像；用户进程 |
| [`virtual-display.md`](virtual-display.md) | Windows 虚拟屏的调研：驱动、签名、费用；建议现在不做 |
| [`platform.md`](platform.md) | 平台要加的：型号 `yremote`、套餐和中转速率、设备的远控属性 |
| [`app.md`](app.md) | 程序壳：设备列表、连接、控制窗口、托盘、设置；CUI 要加的东西 |
| [`device-home.md`](device-home.md) | 设计提案：设备卡片、本地保存、在线状态和一键重连 |
| [`embed.md`](embed.md) | 接进 ycode：拆成库、进程、身份和平台、交接的凭据、控制端在 ycode 里 |
| [`mobile.md`](mobile.md) | 手机端：分层、竖屏和横屏的画面页、触控、外接鼠标和键盘、首页和设备页、扫码、文件和终端、离开和回来、Android 不一样的地方 |

## 不做

- 局域网的极致档（JPEG XS、无损变化区域）。
- AV1 硬件编码（M4 没有；以后在 Windows 新显卡上再看）。
- VideoToolbox 没有公开的属性（分片、帧内刷新）：Apple 公开前不进代码。
- Linux 被控端：在计划的最后一批，先不设计细节。手机当被控端。
- 端口映射的反向、SOCKS、UDP；macOS 虚拟屏；远程打印、USB、手柄（[`tools.md`](tools.md)）。
- 接进 ycode 时：SSH 和 Linux 的环境、和 ycode 共用 libnpf 节点、YRemote 独立版去控 ycode 的环境（[`embed.md`](embed.md)）。
