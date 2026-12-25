# 系统服务和会话进程（第 5 批）

[设计：被控端](design/host.md) · [安全](design/security.md)

## 进程

```
yremote --service（Windows：SYSTEM 服务，session 0；macOS：LaunchDaemon，root）
  ├─ 一个 libnpf 实例（session/node_relay.c）：身份、在线、打洞、中转
  ├─ 管道（os/ipc：Windows 命名管道 \\.\pipe\yremote-agent，只许 SYSTEM；POSIX 是 /var/run/yremote-agent.sock，按代码签名认；实验台用 <目录>/agent.sock）
  └─ Windows：起会话进程、看着它（service/service.c）

yremote --agent（会话进程：Windows 是控制台会话里的 SYSTEM；macOS 是每个 Aqua 会话里的 LaunchAgent）
  └─ 被控端引擎 host.c，原样不改；它的 node 换成走管道的那个（yr_node_cfg.pipe → session/node_pipe.c）
```

- **引擎不分家**：截屏、编码、权限、密码、记录都还在 `host.c`，跑在会话进程里；服务只持有 libnpf 并转发。这样服务进程里只有 libnpf 和一个固定格式的管道解析器（`proto/npipe.c`，有 fuzz target），攻击面小；会话进程解析网络来的主通道和输入通道（和临时模式一样的代码、一样的上限和 fuzz）。
- **node.h 的接口不变**：`yr_node_open` 看到 `cfg.pipe` 就不开 libnpf，每个调用经管道发给服务、由服务在真的 node 上做；hooks 从服务发回来，在会话进程的一个“hook 线程”上一个一个跑（和 libnpf 的线程同样的规矩）。有返回值的调用等回复（最多 10 s），发送和关闭不等。
- **背压和上限**：服务往会话进程的队列最多 4096 条 / 64 MB，满了就断开这个会话进程（libnpf 的线程绝不等它）；会话进程收 hook 的队列最多 1024 条 / 32 MB，满了同样断开。一条消息的数据最多 8 MB（`YR_NP_MAX`）。
- 会话进程断开时，服务把交给它的服务（viewer 的会话）全部结束，控制端看到断开；没有会话进程时，新的请求回 `{"why":"unavailable"}`。

## 窗口经服务去控别人（12-19）

装了服务时，窗口的控制端也用服务的那一个 libnpf 实例（`architecture.md`：一台电脑一个实例、一个编号）：

- 服务另开一个给窗口的管道（Windows `\\.\pipe\yremote-ui`，SYSTEM 和已登录的用户可连；macOS `/var/run/yremote-ui.sock`，0666，因为服务目录是 root 的 0700），每个控制端一条连接（最多 8 条，满了这个窗口就自己开实例）。连不上服务时窗口也自己开实例。
- 管道上多了控制端的调用：`CONNECT_DIRECT`、`CONNECT_NUMBER`、`DISCONNECT`、`ASK`，和事件 `EV_ANSWERED`、`EV_CHANNEL_OPEN`、`EV_MEDIA_OPEN`；`viewer.c` 不用改（`yr_node_cfg.pipe`）。
- **按连接隔离**（`node_relay.c`）：每个对端、会话、服务、通道、媒体流都记着归谁（谁连的对端，它的会话就归谁；谁请求的服务，它的通道和流就归谁；没人认领的是别人连进来的，归会话进程）。hook 只发给它的主人；窗口的每个调用都先查是不是它自己的，不是就拒绝并计数（`refused`）；被控端才有的调用（应答、开流）窗口一律不能用。一个窗口走了，它的对端断开、服务结束。所以同一台电脑上另一个用户的窗口碰不到这次连接，也碰不到会话进程给来访者的画面。
- 测试：单元测试 `session_relay`（一个窗口客户端去发别人的通道、关别人的流、替被控端应答、开流、结束不是它的服务，全被拒）；`service-check.sh` 最后一段（经服务的实例去看另一台被控端）；Windows 上经命名管道同样跑通。
- 延迟：Mac 回环截屏到解码完 p50 11.2 ms（不经服务 11.0），Windows 26.7 ms（不经服务 25）。

## 管道协议（`proto/npipe.h`）

一条消息：`u32 长度 | u8 op | u8 f1 f2 f3 | u32 id | u32 a b c d | i32 rc | 数据`，每种 op 用同一个固定形状（各字段的意思在头文件里）。调用（会话进程 → 服务）：ANSWER、END、OPEN_MEDIA、OPEN_CHANNEL、SEND_FRAME、SEND、CLOSE_*、MEDIA_STATS、SESSION、SESSION_PEER、NUMBER；回复 REPLY 按 id 配对；hook（服务 → 会话进程）：EV_SESSION、EV_REQUEST、EV_CHANNEL_*、EV_MEDIA_*、EV_SERVICE_END。不认识的 op 忽略（有 id 的回 `NPF_EUNAVAIL`），新旧版本能共存。

## Windows

- 服务主函数：`yr_svc_dispatch`（`os/svc_win.c`）把主线程交给服务管理器；从控制台跑 `--service` 时它立即返回 false，照常跑（测试用）。
- 起会话进程（`os/proc_win.c`）：复制服务自己的 SYSTEM 令牌，`SetTokenInformation(TokenSessionId)` 换到 `WTSGetActiveConsoleSessionId()` 的会话，`CreateProcessAsUser`，桌面 `winsta0\default`。
- 截屏和注入的线程跟着输入桌面（`yr_win_follow_input_desktop`：`OpenInputDesktop` + `SetThreadDesktop`）：Desktop Duplication 丢了（切到登录界面、UAC）重开时、每次注入前。
- 重起：会话进程退出后马上重起；60 s 内起了 3 次就停 60 s。控制台会话变了（切换用户、注销、RDP）就杀掉重起。服务自己崩溃由服务管理器的恢复动作重起（1 s / 5 s / 30 s）。
- 安装：`YRemote.exe --install-service`（要管理员）：把当前用户的 `~\.yremote`（身份、密钥、访问密码、平台配置）复制到 `%ProgramData%\yremote`（已有的文件不覆盖，编号不变），建服务（自动、延迟启动）并启动。卸载：`--uninstall-service`（停、删服务，目录留着）。
- 服务跑的程序：自己所在的目录只有管理员能改（安装器装的 `Program Files`）就直接用；否则拷一份到 `%ProgramFiles%\YRemote`（旁边放 `service-copy` 标记，卸载时只删有标记的），服务和防火墙规则都指向拷贝（`os/progdir`）。
- 换主人账号（登录、注销）、访问密码、平台、“我账号下的设备免访问密码”：窗口以管理员身份再跑一次自己（`--service-login <文件> <sha256>`、`--service-logout`、`--take-password <目录> <sha256>`、`--take-platform …`、`--owner-password on|off`）。交过去的文件都带哈希，系统弹确认的时候被别的程序换掉就不收。
- 装了服务时，窗口不再自己当被控端（侧栏写明由服务接受连接）。

## 改设置：不重启服务（2026-12-25）

原来每改一项都重启服务。窗口手里那条旧管道断了却没发现，页面一直是刚连上时的设置；开关每次提交整套（旧设置加减一项），所以连着开几项，只有最后一项留下，退出重开才看得到。断了以后窗口也看不到编号、临时码和谁连着，“有人连着就锁住开关”也跟着失效。

- **服务重读**：命令写好文件后放一个 `reread` 标记，服务 0.2 s 内拿走它、重读 `access`、`owner-no-password`、`tools`，把 `YR_NP_EV_CONF` 再发给会话进程和每个窗口（`yr_conf_reread`、`yr_relay_set_conf`）。3 s 没人拿（服务停着，或是旧版本），命令就照旧重启服务。换平台仍要重启：libnpf 实例是按它开的。
- **会话进程**：工具变了当场生效，关掉的从正连着的控制端收回（画面不断；不记进“10 分钟内拿不回来”，再打开后重连就有）。访问密码或“免访问密码”变了，会话进程以 `YR_AGENT_AGAIN`（5）退出、马上重起，所有人重新验证一次。
- **窗口**：`svc_follow` 每秒看管道断没断，断了就重开。管理员那次运行结束后，要等管道上来了新设置（最多 10 s）才算完；没连上服务或正在改时，开关不能点（`A.svc_ready`）。
- 检查：单元测试 `relay_viewers`，`service-check.sh` 最后一段。

## 会话进程以用户身份运行（可选，12-19）

服务目录里有 `agent-as-user` 这个文件时：

- 正常桌面（Default）上，会话进程用控制台用户的令牌（`WTSQueryUserToken`）运行；输入桌面变成 Winlogon（锁屏、登录界面、UAC）时，它够不着那个桌面，以 `YR_AGENT_WANTS_SYSTEM`（3）退出，服务改起一个 SYSTEM 的；SYSTEM 的那个看到正常桌面回来了，以 `YR_AGENT_WANTS_USER`（4）退出，换回用户的。两种之间的交接不算崩溃（不计进 60 s 内 3 次），控制端收到 `bye: update` 后自己重连。没人登录（拿不到令牌）时直接用 SYSTEM。
- 好处：解析网络来的主通道和输入通道的进程，大部分时间只有用户的权限（`security-review.md` 留下的那条风险）。代价：用户身份的进程按 UIPI 不能往管理员权限的窗口注入（UAC 提升过的程序点不动），所以默认不开，由用户选。
- 用户身份的会话进程连不上只许 SYSTEM 的管道：开了这项时管道放宽给已登录的用户，服务只接受 SYSTEM 或它自己刚起的那个进程（按 PID 对上）；会话进程这边认服务：读不到 SYSTEM 的令牌时，看管道的服务端在会话 0、而且是同一个程序。访问密码照样经管道给（用户读不到服务目录），日志写到用户自己的 `%LOCALAPPDATA%\yremote\agent.log`。
- 102windev 上装成服务测过：会话进程是 `DESKTOP-…\visionx`，控制端凭访问密码连上、看到画面；测完卸载、删目录。锁屏时换成 SYSTEM 的那一步没测（锁了解不开，同 `blockers.md` 5 / 3）。
- 内存（Windows，1080p，画面不动时）：被控端约 145–160 MB（D3D11 设备、编码器、截屏的纹理），控制端约 215 MB（硬件解码的表面和 6 个共享纹理）；看 20 s 不增长，集显的显存算在进程的工作集里。

## macOS

- `--install-service`（要 root）写 `/Library/LaunchDaemons/best.yai.yremote.service.plist`（`--service`）和 `/Library/LaunchAgents/best.yai.yremote.agent.plist`（`--agent`，`LimitLoadToSessionType = Aqua`），`launchctl bootstrap`。服务不起会话进程，等 launchd 起的 LaunchAgent 来连套接字。
- 会话进程以用户身份运行，读不到 root 的服务目录：服务在会话进程连上时先发一条 `YR_NP_EV_CONF`（有没有访问密码、盐和密钥），会话进程的管道在拿到它、设好密码（`yr_host_set_access`）之前不放行任何 hook（`pipe_hold`），所以不会有请求赶在密码之前被处理。读不到目录时会话记录不写（服务那边以后补）。本机测过：会话进程指向一个不存在的目录，凭服务发来的密码，对的进、错的拒。
- 没在这台机器上装过（要 root 和屏幕录制权限，见 `blockers.md`）；同一套代码用 `yremote-lab service` 在本机测过。

## 用户进程（`--user-host`，第 13 批 S2）

碰用户东西的事（收发文件、剪贴板的图片和文件，以后的终端和端口映射）不在会话进程里做：Windows 上它是 SYSTEM，往用户能写的目录写文件就等于替别人写系统目录（V4）。所以会话进程另起一个 `yremote --user-host`，用登录用户没提升的令牌（`WTSQueryUserToken`）；没装服务时也一样另起，只有一条路径。

- **谁起、什么时候**：`host/uhost.c`。有控制端拿到文件或剪贴板权限时起；没人用了，它自己 60 s 后退出；会话进程走了（标准输入到头）立刻退出。崩了 1 s 后重起，60 s 内第 3 次停 60 s；没人登录（起不来）每 2 s 再试。SYSTEM / root 身份跑它会直接退出。
- **管道**：标准输入输出，`proto/upipe.h`（`u32 长度 | op | 通道类别 | u16 连接号 | 数据`）。会话进程查完权限把通道的字节原样转过去，不解析；两头都不信对方，`fuzz_upipe`。
- **背压一路传到底**：用户进程的磁盘慢 → `xfer` 的 `hold`（4 MB）→ `YR_UP_PAUSE` → 会话进程停 libnpf 的通道；往网络发得慢 → 会话进程回 `YR_UP_PAUSE`，用户进程停读文件。原来磁盘慢会让文件失败（“too slow”），控制消息忙 0.5 s 就丢，都没有了。服务和会话进程之间也有额度（`npipe.h` 的 `YR_NP_CREDIT` 1 MB），原来 libnpf 的缓冲满时服务会丢字节。
- **锁屏**（`os/person.h`）：锁着或没人登录时，新文件回 `locked`；正在传的接着传。macOS 没有公开的锁屏接口，只看是不是前台会话。
- **剪贴板**：远端来的图片和文件由它放上剪贴板，并打上标记（`yr_clip_from_remote`），别的 YRemote 进程看到标记就不再往外发，两边都开着也不来回弹。文字留在会话进程。
- **ycode 要做的**：`yr_ident.user_host = 1`，main 里把 `--user-host` 交给 `yr_user_host_main`；不设就没有文件功能。
- 检查：`tools/lab/user-host-check.sh`（两个方向各传一个文件，中途杀掉它：画面不断，重起后又能传；被控端退出后它不留下），`service-check.sh` 里经服务传一个文件。102windev 装好的服务上：用户进程是登录用户、没提升（服务和会话进程是 SYSTEM）；屏幕锁着时文件被拒，控制端显示 `locked`。**没测的**：解锁状态下文件的所有者、把“下载”换成指向 `C:\Windows` 的 junction（要人在 102windev 前解锁）。

## 窗口是谁（管道的另一头）

服务按窗口的令牌决定它能做什么：登录、注销要提升过的；看和换临时码要控制台上的人或管理员。Windows 上 `ImpersonateNamedPipeClient` 在读到对方的数据之前不可用，所以身份在第一条消息读完、处理之前才认（`node_relay.c` 的 `identify`）。S1 刚做完时是连上就认，结果提升过的窗口也被当成外人，`--status` 看不到临时码、`--service-login` 会被拒（2026-12-23 在 102windev 上发现并修好）。

## 临时码

归持有 libnpf 的进程管（服务，没装时是窗口）：启动时换一个，有人用它配对后换一个，每 10 分钟换一个（`yr_node_code_tick`，看配对列表有没有新行）。ycode 的桌面服务不开这个（`yr_service_opts.temp_code`）。102windev 上经测试平台实测：凭码和访问密码连上一次后，码就变了。

## 日志

服务和会话进程没有控制台：stderr 写到数据目录的 `service.log`、`agent.log`（超过 1 MB 时重开）。截屏和编码器的前几个错误总写进去（DXGI、Media Foundation），其余要 `YR_MF_DEBUG=1`。

## 静止的屏幕

截屏只在变化时出帧；一个刚连上的控制端（或丢了帧要补的）在静止的屏幕上会一直等不到画面。所以截屏在 500 ms 没有新画面时把上一张再交一次（DXGI 和 ScreenCaptureKit 都是），引擎照常编（多半是很小的 P 帧，或者正好用来出关键帧 / 补帧）。

## 测试和实测

- `tools/lab/service-check.sh`（`tests/run.sh` 里跑）：`yremote-lab service --spawn`（会话进程是实验台的 agent，合成画面）、一个控制端经服务看、杀掉会话进程、服务重起它、再看一次。
- 延迟（Mac，回环，Release，1080p60 合成画面，各两次）：截屏到解码完 p50 经服务 11.03 / 11.09 ms，直接 10.83 / 11.10 ms，差在误差里（目标“多不到 1 ms”）。
- 102windev（2026-12-19）：控制台模式（计划任务里起）合成画面 360 / 361 帧，对的密码进、错的拒；装成真的服务：服务在 session 0、会话进程在控制台 session 1，都是 SYSTEM；控制端凭访问密码连上，看到真实桌面（静止时每 500 ms 一帧）。测完卸载、删掉 `%ProgramData%\yremote`。

## 谁连着、记录、标志条

- 会话进程把“现在谁连着”（`proto/record.h` 的 `yr_who`，变了才发）和每条记录经 `YR_NP_POST` 交给服务；服务记在 `<数据目录>/records.jsonl`，最多 10000 条、90 天（满了先删到 9500，不是每条都重写文件）。
- 窗口用 `YR_NP_HOST` 问服务：谁连着、读记录、断开一个、收回权限，只给电脑前的人和管理员；清空要当时就有管理员权限的（`yremote --clear-records`，“本机”页的按钮会弹 UAC）。会话进程一断，服务就当没人连着。
- 断开和收回用的编号（`yr_who.slot`）带着连接的序号，晚到的点击不会落到下一个人身上。
- 标志条：被控端引擎的 `yr_host_cfg.mark`，会话进程和窗口自己当被控端时都开；实验台默认不开（`--mark` 打开），测试不在用户屏幕上放东西。macOS 上它要主线程转事件循环，没有界面的进程用 `yr_mark_pump` 代替睡眠。
- 检查：单元测试 `relay_viewers`、`proto_record`、`session_records`，`fuzz_record`；`files-check.sh` 查记录里有路径和大小。102windev 装好的服务上（窗口没开）：一连上小条就在、置顶、5 秒后变小、断开后消失，普通用户的程序发 `WM_CLOSE` 被系统挡住。Mac 上：小条在屏幕上，`screencapture` 和我们自己的画面里都没有它。
