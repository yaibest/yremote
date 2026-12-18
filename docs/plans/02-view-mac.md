# 第 2 批：能看（Mac → Mac）

[计划总览](README.md) · 设计：[画面](../design/video.md)、[传输](../design/transport.md)、[被控端](../design/host.md)、[程序](../design/app.md)

**状态**：未开始。前置：第 1 批。

## 目标

一台 Mac 能看另一台 Mac 的整个桌面，公网上达到设计的画面延迟（P2P p50 ≤ 35 ms，中转 p50 ≤ 95 ms、p95 ≤ 180 ms），文字清楚。这一批还不能操作、没有权限分项（只有“临时码 + 确认”）。

## 范围和顺序

| 步 | 内容 | 前置 | 做到什么算完 |
|---|---|---|---|
| 1 会话层 | `src/session/`：libnpf 实例（被控端注册编号、控制端是设备）、服务、流的开关、心跳、测量（`frame_ack`）、路径变化 | 第 1 批 | 单元测试；两个无界面的进程经直连和平台连上、开服务、收发控制消息 |
| 2 macOS 被控端（临时模式） | `src/host/` + `src/os/`：ScreenCaptureKit 截屏（按显示器，不带光标）、VideoToolbox 编码（按第 1 批定的参数）、帧头、档位、LTR 恢复、FEC 按丢包率；程序自己当被控端，不装 LaunchDaemon | 1 | 无界面的控制端收得到、解得开；netem 和真实中转下的数字不比第 1 批的实验差 |
| 3 控制端核心 | `src/viewer/`：能力探测和协商、解码队列、VideoToolbox 解码（输出 IOSurface）、LTR ack 和 loss、信箱 | 1 | 单元测试；和步 2 端到端 |
| 4 CUI | 在 ycode 仓库里：把 P0 的“纹理只等读过它的帧”和 `cui_app_last_present` 合进 ycode 的 master；低延迟 present；导入外部纹理（IOSurface → Metal）。照 CUI 的规矩：ctest、`README.ycode.md`、ycode 受影响的自测 | — | 1080p 解码 → 上屏不经 CPU；画面延迟比 P0 少 20 ms 以上（同一台机器、同样的条件） |
| 5 `yr_remote_view` 和最小的程序壳 | 部件（适应 / 1:1、本地光标先不做、状态条）；主窗口只有“本机的临时码”和“输入码连接”；被控端的确认弹窗和被控标志条 | 3、4 | 两台 Mac 经平台连上看桌面；小窗口和全屏的截图 |
| 6 验收 | 真实网络三种路径（P2P、中转、限速中转）；静止时的码率；路径切换时画面不断；断网恢复 | 5 | 设计的画面延迟目标；数字写进 `docs/` |

## 不做

输入、光标、剪贴板（第 3 批）；账号和设备列表（第 3 批）；LaunchDaemon（第 5 批）；多显示器同时看（第 6 批，这一批只能切换）。

## 风险

- 低延迟 present 在 CUI 里的改法会不会影响 ycode：只在“有视频在屏上”时启用，ycode 的自测和 CUI 的 ctest 必须不回归。
- 用户的 Mac 上有别的录屏软件（P0 时 UU 远程在截屏，WindowServer 占 73% CPU）：验收在干净的机器上再测一次。
