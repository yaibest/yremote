# 实验记录（第 1 批）

数字回填到 `design/video.md` 和 `design/architecture.md`；这里留原始结果和条件。

## E1：长期参考帧恢复 vs 关键帧（编码器层面）

2026-12-19，M4 Mac mini，macOS 26.6，`tests/unit/test_video.c`（`yremote_unit video_codec`）：1280×720 的合成编辑器画面（每帧滚 3 像素），60 fps，8 Mbit/s，VideoToolbox 低延迟码率控制（`EnableLowLatencyRateControl`）+ `EnableLTR`。第 40–44 帧“丢了”（解码器跳过），第 45 帧请求 `ForceLTRRefresh`；之前收到的 LTR 帧都确认过。

| 编码 | 关键帧 | 丢包后的恢复帧 | 普通 P 帧（平均） | 结果 |
|---|---|---|---|---|
| H.264 High | 48 073 B | **3 791 B**（从 LTR，不是 IDR） | 7 200 B | 85 帧全部解开，跳过 5 帧后恢复帧直接可解 |
| HEVC Main | 50 144 B | **3 189 B**（从 LTR） | 7 210 B | 同上 |

- 低延迟码率控制和 LTR 可以同时开，H.264、HEVC 都可以。
- VideoToolbox 的 LTR 由编码器挑（几乎每帧都带 token），我们只负责把对方确认过的 token 交回去、在丢包后请求刷新。`proto/policy.c` 的“每秒标一帧”在 VT 上不用：由编码器决定，状态机只管“要刷新 / 要关键帧 / 确认”。
- 恢复帧是关键帧的 1/13–1/15：经中转时 420 ms 的关键帧（P0 实测）换成几 KB 的帧。端到端的延迟在实验台上量（步 4–5）。

## 实验台：引擎端到端（2026-12-19）

`tools/lab/`（`yremote-lab`，Release 构建）跑真正的主机引擎和查看引擎（`src/host`、`src/viewer`），两端在同一台机器上，经 netem。1920×1080 合成编辑器（每帧滚 3 像素），60 fps，HEVC 低延迟，FEC 开。“captured → decoded”是同一个时钟上的截屏到解码完成（`--same-clock`）。

| 路径（netem） | captured → decoded p50 / p95 / p99 | 码率 | P0（同条件） |
|---|---|---|---|
| 回环 | 10.9 / 15.7 / 17.0 ms | 31 Mbit/s | 10.1 / 13.7 / 15.6 |
| 15±3 ms、0.5% 丢包、50 Mbit/s | 42.8 / 64.4 / 75.2 | 18.9 | 40 / 72 / 92 |
| 20±5 ms、5% 丢包、30 Mbit/s | **62.2** / 109.1 / 135.5 | 5.1 | 78 / 111 / 128 |
| 20 ms、8 Mbit/s | **44.7** / 71.3 / 88.3 | 4.1 | 48 / 76 / 86 |
| 40±10 ms、2% 丢包、20 Mbit/s | 75.2 / 159.8 / 208.7 | 4.0 | 69 / 137 / 152 |

做实验台时查出、改掉的：

- **libnpf 的调用会等它自己的线程**（`npf_channel_send` 这类不是只排队）：持着钩子也要的锁去调，两边互等，画面 4–6 s 后停住。规矩写进 `session/node.h`：不在钩子会拿的锁里调 libnpf。
- **VideoToolbox 的编码输出可能在编码调用里同步回来**：定时线程持引擎锁去改编码器的码率、采集线程持编码器锁在编码而回调要引擎锁，死锁。码率在锁外设。
- **源的启停不能在引擎锁里**（源的画面要拿这把锁），改成单独一把锁、锁外启停。
- **异步解码时的“等独立帧”**：关键帧交给解码器、还没解完，后面的帧就被当成“还在等”跳过，接着的帧缺参考解不开。改成独立帧一交出去就不再等（`policy.c`，单元测试补了这一条）。
- **按目标码率定档会越降越低**：libnpf 的目标码率是“发出去多少”，不是“路能走多少”；一开始目标低就降到 5 fps，发得少，目标就涨不上去（30 Mbit/s 的路上只跑到 2.8）。改成档位只看路径和 RTT，帧率只在 libnpf 报 `capacity_short` 或目标码率确实很低时才降。
- **VideoToolbox 的 LTR token 是编码器给的**，策略里要按它的 token 记（`yr_ltr_seen`），否则“有没有已确认的 LTR”永远是否，每次恢复都成了关键帧。
- 合成源每帧新建 IOSurface 要 ~10 ms，改成四张轮换。
- 主机按“距上一帧 ≥ 90% 帧间隔”限帧率会把源的抖动当成多余的帧丢掉（39 fps）；只在档位帧率低于源时按节拍限。

**还没弄清的**：40±10 ms、2% 丢包那一轮有一次出现 19 次解码失败、74 帧跳过、6 次丢失通知（用上了 LTR 恢复），之后同样的条件跑 5 次都没再出现。下一步专门让帧真的丢（过期、队列满）时一起查：怀疑恢复帧引用的 LTR 在解码器里已经不在。

**E1 的端到端还没测出来**：上面这些条件下 libnpf 把丢的包都补回来了，几乎没有帧真的丢，所以 LTR 恢复很少被用到。要测“丢帧时恢复的代价”，得让帧真的丢掉（更短的 `max_age`、更窄的瓶颈、中转的限速）。

### 中转那样的路（单程 60±10 ms、1% 丢包、12 Mbit/s，RTT 约 125 ms），修过之后

6 次都跑满 12 s（约 720 帧，60 fps），没有一次解码失败：captured → decoded p50 78–82 ms，p95 96–143 ms，p99 143–176 ms。设计里中转档的目标（p50 ≤ 95、p95 ≤ 180）达到了。修之前同样的条件：有时 4–8 s 断开，有时一连串解码失败，有时一整轮停在 5 fps。查出来的三处：

- **无符号时间相减倒了**：定时线程取了 `now` 再去问 libnpf（要等它的线程），这当中来的消息把 `last_rx_us` 记得比 `now` 晚，`now - last_rx_us` 变成很大的数，活着的查看端被当成 5 s 没动静断开。
- **解码队列满了丢最旧的那帧**：后面排着的帧都依赖它，于是一个接一个解失败。丢包重传会让后面的帧扎堆到达（流是按序的），125 ms 的路上一次就超过 16 帧。改成队列 64 帧；满了全部清掉、等下一个独立帧；解码线程在“等独立帧”时不再把非独立帧送去解。
- **开头目标码率低就降帧率**：125 ms 的路上 libnpf 的目标码率要几秒才爬上去，帧率也跟着停在 5 fps。改成只有 libnpf 报 `capacity_short` 时才降。

## E12：输入往返（实验台，2026-12-19）

查看端每 100 ms 发一个按键；主机注入后把“最近注入的输入号”放进之后每一帧的帧头；查看端解出第一帧带着这个号的画面时记“发出 → 解码完”。合成画面不随按键变化，所以这里量的是“输入到达 + 等下一次截屏 + 编码 + 传回 + 解码”，不含被控端应用重绘的那一帧。

| 路径 | input → decoded p50 / max |
|---|---|
| 回环 | 22 ms / 147 ms |
| 15±3 ms、0.5% 丢包、50 Mbit/s（RTT ≈ 30） | 64 ms / 189 ms |
| 60±10 ms、1% 丢包、12 Mbit/s（RTT ≈ 125） | 169–210 ms / 430–480 ms |

回环的 22 ms ≈ 平均等半帧（8 ms）+ 截屏到解码完（11 ms）+ 输入的单程；设计的操作延迟目标（P2P p50 ≤ 70 ms）在 RTT 30 ms 的路上是 64 ms，达到。

## E2 / E4 / E6：编码器本身（`yremote-lab bench`，2026-12-19）

1920×1080 合成编辑器（每帧滚 3 像素），本机编了再解，和源比较亮度的 PSNR（每 10 帧比一次），240 帧。

| 设置 | 实际码率 | PSNR(Y) 平均 / 最低 | 最大的 P 帧 |
|---|---|---|---|
| H.264 High，4 Mbit/s，60 fps | 3.1 | 21.4 / 20.5 dB | 27 KB |
| HEVC，4 Mbit/s，60 fps | 3.0 | 21.4 / 20.4 dB | 30 KB |
| H.264，8 Mbit/s | 6.2 | 42.2 / 38.0 dB | 26 KB |
| **HEVC，8 Mbit/s** | 6.5 | **44.8 / 40.2 dB** | 39 KB |
| H.264，16 Mbit/s | 12.4 | 45.3 / 42.8 dB | 31 KB |
| **HEVC，16 Mbit/s** | 12.6 | **47.1 / 45.2 dB** | 63 KB |
| HEVC，4 Mbit/s，60 fps，`MaxAllowedFrameQP` 30 / 36 / 42 | 3.2–3.7 | 21.3–21.7 dB | 16–32 KB（217–238 帧，丢了几帧） |
| HEVC，8 Mbit/s，`DataRateLimits` 每帧 20 KB / 40 KB | 6.6–6.7 | 44.8 dB | 39 KB（上限没生效） |
| **HEVC，4 Mbit/s，30 fps** | 1.7 | **43.8 / 38.9 dB** | 37 KB |

- **E2**：同码率 HEVC 比 H.264 高 1.8–2.6 dB（约省 25–35% 码率），编码时间一样（~7 ms）。HEVC 当主路。
- **E4、E6**：VideoToolbox 的低延迟模式下 `MaxAllowedFrameQP` 和 `DataRateLimits` 都不起作用（QP 封顶只多丢几帧，字照样糊；单帧上限被无视）。
- **帧率是唯一管用的杠杆**：1080p60 在 4–8 Mbit/s 之间有一个悬崖（21 dB → 45 dB）；同样 4 Mbit/s 降到 30 fps 就是 44 dB。`policy.h` 的每像素比特数门限改成 0.05（画质优先）/ 0.03（流畅），主机按它降到 30 为止，再往下只在 libnpf 报 `capacity_short` 时。

## Windows（102windev，Intel UHD，2026-12-19）

Media Foundation 的硬件编码器（Intel 的 QSV 在它后面）、系统的解码器、DXGI Desktop Duplication。都在本机回环上测（Mac 和 102windev 之间不通 UDP，见 `docs/blockers.md`）。

| 项 | 结果 |
|---|---|
| 单元测试（17 项，含 `video_codec`） | 全过。H.264：90 帧编出 90，解出 85（丢 5 帧之后的补帧是 IDR）；HEVC 同样能解，但慢一帧（见下） |
| 合成画面 1080p，回环 10 s | 431 / 432 解码，截屏到解码完 p50 25 ms、p95 31 ms；收到到解码完 p50 16 ms（软件解码 + NV12 转 RGBA） |
| 真实截屏（DXGI，控制台会话里起），静止的桌面 | 20 帧全解，截屏到解码完 p50 25 ms；第一帧在不动的屏幕上也到（打开后第一次取到的那帧算变化） |
| 界面（`YRemote.exe`，回环连实验台） | 画面、中文（微软雅黑）、状态条 16 ms；`cui_image_wrap` 在 D3D12 上返回 0，走 RGBA 上传 |

- **Intel 的编码器每帧都带一遍 PPS**：原样当“参数集”发出去，解码器每帧都以为参数变了、重建一次，只能解出关键帧。编码端只在关键帧或参数真的变了时才发。
- **系统的 HEVC 解码器（HEVCVideoExtension）没有低延迟开关**（没有 `ICodecAPI`），每张图都晚一帧出来；H.264 的解码器设了 `CODECAPI_AVLowLatencyMode` 就一帧一出。所以 Windows 控制端的能力里 HEVC 标成“不适合实时看”，挑编码时选 H.264。硬件解码（DXVA）留到第 4 批步 5 的后半。
- 解码器输出的高度按 16 行对齐（1080 → 1088），按 `MF_MT_MINIMUM_DISPLAY_APERTURE` 裁掉，不然底下有一条绿边。
- **硬件解码，不拷贝上屏**（12-19 后加）：解码器接了我们的 D3D11 设备就走 DXVA，出来的 NV12 由视频处理器在 GPU 上转成 BGRA（同时裁掉补齐的行），放进 6 个可共享（NT 句柄）的纹理之一，GPU 做完才交出去；界面用 CUI 的 D3D12（`CUI_D3D12`）按句柄直接贴（`cui_image_wrap`），不经 CPU。回环：收到到解码完 p50 16.2 → 1.15 ms，截屏到解码完 25.5 → 10.0 ms；窗口状态条 16.6 → 8.9 ms。DXVA 下系统的 HEVC 解码器不再晚一帧（单元测试 85 / 85），所以 Windows 控制端又可以收 HEVC。`YREMOTE_NO_DXVA=1` 回到软件解码（比较用）；读不出纹理（界面不是 D3D12）时 `yr_vpic_rgba` 经暂存纹理读回。
- 合成画面只到 42 fps：编码一帧 8.6 ms，加上合成画面自己的绘制；真实截屏只在变化时出帧，不受影响。没再往下查。
- Media Foundation 这层没做 LTR：恢复一律用关键帧（48–100 KB），E1 的小补帧要 NVENC / AMF 自己的接口或 `CODECAPI_AVEncVideoLTRBufferControl`，要 NVIDIA 或 AMD 的机器（`docs/blockers.md`）。

## 重连（2026-12-19，`tools/lab/reconnect-check.sh`）

| 情形 | 控制端怎么回来的 | 回来要多久 |
|---|---|---|
| 被控端进程重起 | libnpf 的会话断了又连上，控制端重新请求服务 | 约 1 s |
| 服务的会话进程被杀 | 服务关掉它开的流和主通道，控制端看到主通道关了、没有 bye：再请求；“unavailable”时退避（1、2、4、5 s） | 约 2 s 回到 60 fps |
| 断网 3 s | 流没断，数据接着来；码率掉了要慢慢爬回来 | 画面马上回来，6 s 回到 30 fps |
| 断网 20 s | 被控端 5 s 没字节就丢掉这个控制端；控制端停了 8 s 就当服务没了、马上再请求（请求在网络回来时就出去） | 网络回来后 0.7 s |

- 被控端关闭时给每个控制端发 bye：`update`（服务停下：更新、重启、关机）让它们回来，其他原因就停在“已断开”。
- 界面上重连时留着最后一帧、调暗，状态条写原因。

## Mac ↔ 102windev 局域网直连（2026-12-19）

之前“跨机器不通”的原因找到了，不是网络：

- **Windows 防火墙的阻止规则**：网络是“公用”，程序第一次监听时弹出的防火墙提示没人点，Windows 就给 `yremote.exe`、`yremote-lab.exe` 各加了入站**阻止**规则，阻止优先于任何允许规则。删掉它们、只留给 YRemote.exe 的允许规则就通了。安装程序要自己加允许规则（`netsh advfirewall firewall add rule ... program=...YRemote.exe`），以后放进 `--install-service`。
- Mac 上有 VPN 占着默认路由时，libnpf 会把 UDP 绑到它挑的物理网卡（这台是 en0），可到局域网主机的路由走 en1。直连（不经平台）不需要打洞，现在不绕 VPN、照系统路由走（`node.c` 的 `keep_route`）。
- 结果：Mac 直连 102windev 上装好的服务（会话进程 SYSTEM、真实桌面），P2P，凭访问密码进入，收到到解码完 p50 4.5 ms。

## 经平台（ycc.yai.best，2026-12-19，`yremote` 型号）

| 情形 | 结果 |
|---|---|
| 实验台的被控端注册 | 拿到编号 730283994（型号 yremote） |
| 控制端按编号 + 临时码 | P2P，60 fps，RTT 2–5 ms（同一台 Mac）；第二次不给码也连上（libnpf 记住的密钥） |
| 强制中转（`--relays-only`，香港的 UDP 中转） | RTT 约 140 ms，30 fps，约 1.1 Mbit/s，900 帧全解、无丢包；按 yremote 的速率（Free 原来的 128 kbit/s 下出不了） |
| Mac 的窗口 → 102windev 的服务（编号 161762477 + 临时码 + 访问密码） | P2P，RTT 11 ms，真实桌面 |
| 浏览器登录 | 被控端的窗口、控制端的窗口各批准一次（平台的 admin），被控端成了账号的设备，控制端的“我的设备”里出现它（在线） |

- 同一台机器换一个新身份注册会被拒（`rate_limited: the old identity was online moments ago`）：平台按硬件认出是同一台，旧身份离线 5 分钟后才给原编号；正常使用一台机器只有一个身份，测试时复用实验台的身份目录。
- 这台 Mac 上新编的 YRemote.app 没有屏幕录制权限（`CGPreflightScreenCaptureAccess` 说有，ScreenCaptureKit 说没有）：被控端现在马上回 `{"why":"screen"}`，控制端显示“对方的电脑还没给 YRemote 屏幕录制权限”。

## 还没做的实验

- **E3（4:4:4）**：ScreenCaptureKit 不出 4:4:4，这个 SDK 里也没有 HEVC 4:4:4 的 profile 常量；要先把 BGRA 转成 4:4:4 的 YUV（`VTPixelTransferSession`）再喂编码器，并从 SPS 读出 chroma_format_idc 确认。放到第 2 批做画质时再试；在那之前只报 4:2:0。
- **E5（停下补清晰）**：截屏只在变化时出帧已经有了；“停下 100 ms 后补一帧低 QP 的”要 QP 可控，而 E4 说明低延迟模式下 QP 控制不起作用：改用“停下后用更高码率补一帧”的办法，第 2 批做。
- **E9（FEC 比例）**：P0 已经比过“自动”和“强制开”（强制开明显好）；比例 10 / 20% 按档位定；按实测丢包率动态调要 libnpf 在流开着时改比例（现在只在开流时定），留到需要时再看。
- **E8**：Windows（Intel 核显）的部分见上：H.264 硬件编、系统解码，HEVC 能编能解但解码慢一帧；iOS、Android 要那两种机器。

## macOS：截屏的“没有屏幕列表”（2026-12-19）

授了屏幕录制权限，被控仍拒绝（“Screen Recording is not allowed”）：系统日志里 replayd 对 YRemote 是 `TCC Allow`，但 `SCShareableContent` 的回答要 5.36 s（它要列出系统所有窗口，开着很多程序的桌面上慢），而当时的期限是 5 s，每次都超时；多屏幕的检查每隔几秒也在要同一个列表，replayd 一个一个回答，越排越久。改成：显示器列表用 CoreGraphics（`CGGetActiveDisplayList`，立刻、不经 replayd）；开始截屏时只要屏幕上的窗口（`excludingDesktopWindows:YES onScreenWindowsOnly:YES`）、期限 20 s，超过 1 s 记一行日志。看系统日志用 `/usr/bin/log`（zsh 自带一个同名的 `log`）：`/usr/bin/log show --last 10m --predicate 'process == "replayd"'`。

## P2P 走了中转（2026-12-19）

用户的 PC（YUXPC）连这台 Mac 一直走中转（后来还落到 WebSocket 中转），被控端日志每次都是 `punching failed after 8001 ms (140 probes sent, 0 received)`；同一对机器上 ycode 能直连。实验台复现不出：102windev（和 Mac 同一局域网）的 `yremote-lab view` 连 Mac 上的 `yremote-lab host`、经 102windev 服务的管道（`--via service`）、连 Mac 上的 YRemote 窗口当被控端，三种都是 `S1 easy` 一轮打通，P2P 15–70 ms。
找到的一处缺陷：`session/node.c` 打开一个**没有平台**的节点（只直连：没有平台凭证时的被控、按“地址:端口”连）时，把进程级的 UDP 钩子设成“走系统路由、不绕 VPN”，之后同一进程里的平台节点（窗口的连接、被控）也都不再绕过 VPN / 代理的 TUN，探测包进了隧道，一个也到不了对方，只能中转；ycode 不设这个钩子（libnpf 默认绕过）。改成一个一直装着的钩子，每次问当前开着几个平台节点：有就用 libnpf 的 `npf_vpn_bypass`，没有才走系统路由。没在 PC 上验证：要那台 PC 的 `%USERPROFILE%\.yremote\yremote.log`（看 `udp: a VPN (...) has the default route` 和 punching 的行）。
中转上糊：Free 档中转限 3 Mbit/s，1080p 30 帧只有约 0.04 bit/像素；试过“爬坡 8 s 后按 libnpf 的目标降帧”，静止画面时目标长不上去，帧率掉到 5 帧，撤回了。真正的办法是先让它走 P2P。

## 码率按路径的能力（P0，2026-12-20）

`research/yremote-画质优化分析.html` 的 P0。静止 10 s 后滚动（`YREMOTE_LAB_STILL_S=10`，合成画面每帧滚 3 行，1080p，Mac → 102windev 局域网直连，Release）：

| | 滚动开始的 2 s | 之后 |
|---|---|---|
| 以前（码率 = libnpf 目标 × 85 %） | 0.47 Mbit/s、30 fps | 18 s 才到 20 Mbit/s |
| 现在（目标和 BBR 瓶颈带宽 × 5/6 取大，拥塞时只跟目标 4 s） | 61.8 fps、24 Mbit/s、0 丢失 | 32–40 Mbit/s、60 fps |
| 现在，经 netem 限速 5 Mbit/s、延迟 15 ms | 31 fps、编码 4.2 Mbit/s、0 丢失、0 丢帧 | 不超过瓶颈 |

libnpf 的 `npf_media_stats` 多交出 `bw_estimate`、`bw_estimate_age_ms`、`bw_app_limited`（fork 的 0010）；libnpf 偶尔给“没有估计”（age 0xffffffff），被控端记住上一个、按自己的钟老化（60 s 内全信、10 min 内 3/4、之后一半）。`YREMOTE_LAB_RATE_LOG=1` 每个 tick 打出码率的输入。

## 画质的 P1（2026-12-20）

- **QP 封顶**：按控制端工具条的“画质”（`YR_MSG_VIEW` 的 `mode`）：流畅 42、清晰 36（默认，旧控制端也按它）、原画 30（另外不拥塞时用档位的全部码率）。VideoToolbox 的 `MaxAllowedFrameQP`、Media Foundation 的 `CODECAPI_AVEncVideoMaxQP`（不是每个编码器都认）。换档时编码器重建（`encoder_fit`）。流畅的帧率按 `YR_BPP_SMOOTH` 取，清晰和原画按 `YR_BPP_QUALITY`。`YREMOTE_MAX_QP` 覆盖（0 不封顶）。
- **停下补清晰**：画面不再变化 300 ms 后把最后一帧再交一次编码器（以前 0.5 s），之后照旧 0.5 s 一次；macOS（`capture_sck.m` 的 `REFINE_NS`）和 Windows（`capture_dxgi.c` 的 `REFINE_US`）都做了。码率按能力（P0）以后，这一帧有预算编清楚。
- 拥塞的余量：BBR 的瓶颈 × 3/4（5/6 在 3 Mbit/s 的瓶颈上留给 FEC 的不够，帧过期，反复判成拥塞）。
- 没测出来的：合成画面的滚动太好编（6 Mbit/s 的瓶颈下编码器只用 1–2 Mbit/s），封顶与否截图看不出差别；要真屏幕上的复杂内容（网页、代码）滚动来比，等用户实际用时看。3 Mbit/s 下 1080p 滚动 15–26 fps、有丢失：这个带宽本来就不够，中转的带宽由用户调。

## 4:4:4（P2，2026-12-20）

这台 Mac（M4）的硬件 HEVC 编码器列出 `HEVC_Main444_AutoLevel`（SDK 26.5 没有这个常量的名字，`video_vt.m` 直接用它的字符串）。第一次用时编、解一帧 640 × 480 的小图（都要硬件；码流的 hvcC 里 chroma_format_idc 必须是 3，防止“接受了档次、编出来还是 4:2:0”），通过才在编码和解码能力里报 HEVC 4:4:4（排在最前）。被控端只在 P2P 时把它拿去挑（经中转不用：4:4:4 更费码率）。Windows 的解码能力里没有 4:4:4，Windows 控制端照旧 4:2:0。

实测（一像素宽的红蓝竖条，编解一帧，比红蓝通道的平均误差，0–255）：4:2:0 是 119（红蓝糊成紫），4:4:4 是 9。合成画面滚动 60 fps、码率和 4:2:0 差不多（32–39 Mbit/s，局域网），0 解码失败。`YREMOTE_NO_444` 关掉它（对比用）。

## 真实网页滚动（2026-12-20）

合成画面太好编，看不出问题。改用真实网页：浏览器以 2 倍渲染一张长的维基百科页面（`page.png`，3840 宽，缩到 1920 宽），实验台的合成源按 `YREMOTE_LAB_IMAGE` 读它（`"W H\n"` 加 BGRA），每帧往下滚 28 像素再往回（`YREMOTE_LAB_SCROLL_PX`），左上角画出偏移的条码；控制端 `YREMOTE_LAB_DUMP=<目录>` 每 15 帧存一张 PPM；`tools/lab/quality.py <目录> <page.png> [crop.png]` 按条码找回源画面、算亮度的 PSNR。不截用户的真屏幕（试过一次，截到了用户自己的窗口，删了）。

Mac → 102windev（局域网直连，1080p，清晰档）：

| | 帧率 | 码率 | PSNR（滚动中） | 收到→解码 |
|---|---|---|---|---|
| 修之前 | 41–57 fps（被控端自己压到 30） | 1.3–2.7 Mbit/s | 48 dB 上下 | p50 1.4 ms |
| 帧率规则改后 | **60 fps 稳定** | 1.3–2.8 Mbit/s | 47–48 dB | p50 2.2、p95 4.4、最大 18 ms（不存帧时） |

- 被控端的帧率规则：以前按预算算“每像素多少 bit”，这一页 60 fps 只要 2 Mbit/s，预算 5 Mbit/s 被判成“1080p60 不够”而降到 30 fps。现在只在路径不够时（libnpf 说比媒体慢、或最近 4 s 丢过帧）才按每像素比特降帧率，否则用档位的帧率。
- Windows 解码器：硬件解码器刚收到一帧时常说“还要输入”，以前就等下一帧带出来（延迟一个帧间隔）；现在最多再问 12 ms。（p95 116 ms 是存帧本身卡住解码线程造成的，不是解码器；去掉存帧后 p95 4.4 ms。）
- 编码：M4 上 1080p HEVC 约 8 ms 一帧；`PrioritizeEncodingSpeedOverQuality`（`YREMOTE_VT_SPEED=1`）没有改善。
- ScreenCaptureKit 的 `captureResolution` 设成 Best（macOS 14+）：HiDPI 屏按自己的像素截再缩，不按点（“看起来像 1080p”的 4K 屏不会先被截成 1920 × 1080）。没法不截用户屏幕地验证。

## “闪画面”（2026-12-20 之前的版本）

用户说修复版之前画面会闪。同样的真实网页（静止 4 s 后滚动），逐帧（每隔一帧存一张，`YREMOTE_LAB_DUMP_EVERY=2`）算 PSNR，修复前的 `2eac370` 对比现在：

- 修复前：滚动开始的头约 1.3 s，19 / 151 张在 33–38 dB（字发糊、拖影），然后跳到 50 dB 以上；同时被控端的帧率上限在 30 → 15 → 30 → 60 之间换，编码码率 1.2 → 1.8 → 2.9 → 5.5 → 35 Mbit/s 地爬。清楚 → 糊 → 清楚、帧率忽高忽低，看上去就是“闪”。
- 现在：第一张 41 dB，之后 49–52 dB，0 张低于 38 dB；帧率上限一直 60，码率从一开始就在 9–35 Mbit/s。
- 更早的一个中间版本（P0 刚做时）还有一处：libnpf 偶尔给“没有估计”，编码码率在 35 / 3 / 35 Mbit/s 之间跳（同一类的闪），P0 提交前已经修了（记住上一个估计）。
