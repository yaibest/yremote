# 接进 ycode（2026-12-22）

[设计总览](README.md) · 计划 [`../plans/12-embed.md`](../plans/12-embed.md) · 决定 [`../decisions.md`](../decisions.md) 的 G 节（G1–G9、H1–H7）

## 目标

在 ycode 里连上一个环境，就能远控那台电脑：点环境上的“远程桌面”，在 ycode 的标签页里打开它的屏幕，看、操作、剪贴板、文件、声音全都有（G2、G6）。不用另输编号、密码，也不用再配对一次。

边界：

- 只支持经**直连**或**平台**连上的环境。用 SSH 连上的环境不提供远程桌面（H1）；Linux 的环境也没有（G2）。被控端只做 macOS 和 Windows。
- YRemote 先发第一版，再接（G1）。
- 为了接进 ycode，YRemote 拆成独立的库（G4）。以后别的程序也照同样的方式接。

## 拆成库（G4）

新仓库 `yaibest/libyremote`（Apache-2.0），YRemote 和 ycode 都以 submodule 引用。仓库里有两个 CMake 目标：

| 目标 | 内容（现在的目录） | 依赖 |
|---|---|---|
| `yremote_core` | `base/`（除了 `app.c`）、`proto/`、`os/`、`session/`、`host/`、`service/`、`viewer/` | ybase、libnpf、libuv、yyjson、Monocypher、Opus |
| `yremote_ui` | `ui/remote_view.*`，界面文字走 YKit 的多语言（G7） | `yremote_core`、CUI、YKit |

留在 YRemote 程序里的：`src/app/` 的全部内容（main、窗口、托盘、设置、登录）、`YB_APP`、平台配置的读取和保存，以及 `src/ui/strings.c`（改成 YKit 的语言文件）。

库的规矩，也是别的程序接入时的约定：

- **include 一律带 `yremote/` 前缀**（`#include "yremote/viewer/viewer.h"`）。ycode 也有 `proto/msg.h`、`proto/platform.h`，不加前缀会冲突。
- **库不定义 `YB_APP`，也不假定数据目录和程序名**：数据目录、程序名、版本都由程序经 `*_cfg` 传进来，比如 `yr_node_cfg.data_dir`、`app_name`。日志写到哪里也由程序决定。
- **对外的接口只有几个头文件**：`viewer.h`、`host.h`、`service.h`、`remote_view.h` 和它们要的 `proto/caps.h`、`proto/input.h`。其余的头文件只给库自己用，不保证稳定。符号一律是 `yr_` 前缀（现在已经是）。
- 分层照旧：`tests/run.sh` 的分层检查、单元测试和 fuzz target 搬进库的仓库，YRemote 的 CI 跑库的测试。
- `YREMOTE_*` 这些环境变量开关（`YREMOTE_PREDICT` 等）留在库里，名字不改：它们是调试用的，不属于程序的设置。

## 进程

### 普通模式（macOS、Windows）

```
控制端（ycode 窗口进程）                                被控端（环境那台电脑）
 ycode 的 libnpf 节点（link_npf.c，已有）── "ycode" 服务 ──>  ycode --remote-host（已有）── core（已有）
   ① CMD_DESK_OPEN（带控制端的桌面节点公钥）                         │ ② core 经本机管道向 desk-agent 要一张凭据
   ④ EV_DESK（编号或直连地址、凭据、权限）  <───────────────────────  │ ③ desk-agent 发凭据，绑定那把公钥
 yr_viewer（yremote_core）自己的节点，型号 yremote                   ▼
   ⑤ 按编号加凭据连接 ────────── 第二次 libnpf 会话 ──────────>  ycode --desk-agent：yr_host 引擎和它自己的节点
 yr_remote_view 在 ycode 的标签页里                                  （型号 yremote，身份放在 <ycode 数据目录>/desk/）
```

- **core 拉起 desk-agent、看着它**，做法照 core 管 `--remote-host`：开着“允许远程桌面”时才拉起；退出了 1 s 后重起，60 s 内第 3 次就停。core 自己不碰画面，也不跑 libnpf（ycode 的不变量）。
- **desk-agent 就是 YRemote 不装服务时的跑法**：引擎和节点在一个进程里，引擎的代码不改。和 core 之间走一条本机管道，只有两种消息：“要一张凭据”和“现在谁连着”（给 core 显示用），格式固定、有长度上限，并有 fuzz target。
- **控制端的节点**：每台电脑一个，由 ycode 窗口进程在第一次打开远程桌面时建，几个标签共用。它的身份放在 `<ycode 数据目录>/desk/viewer/`，不登录账号。

### 服务模式（Windows，可选，H5）

在环境那台 Windows 上，设置里有“安装远程桌面服务”，要管理员权限。装上后，结构和 YRemote 的服务一样（`../service.md`）：

```
ycode --desk-service（SYSTEM 服务，session 0）：桌面节点、管道
  └─ ycode --desk-agent（控制台会话里的 SYSTEM 进程）：yr_host 引擎，它的节点走管道
```

- 用的是库里 `service/` 的代码：服务名、管道名、目录都带 ycode 的标识，比如服务名 `ycode-desk`、目录 `%ProgramData%\ycode\desk`，和装着的 YRemote 互不干扰（H4）。
- 装上服务后，core 不再自己拉起 desk-agent，凭据改向服务要；锁屏、登录界面、UAC、管理员窗口都能看、能操作。
- 卸载在同一个设置里，同样要管理员权限。macOS 不做服务模式：macOS 本来就没有公开的锁屏控制（F9），普通模式已经覆盖了别的情况。

## 身份和平台（G3、G8）

- **桌面节点是 `yremote` 型号的一台设备**。型号凭据从环境所在的平台取：`/.well-known/ycode-platform.json?model=yremote`（`ycode-platform/CONTRACT.md` 4b）。
- **桌面节点要归到同一个账号**，这样中转按这个账号的套餐、按 yremote 型号计费和限速（G8，平台已经支持按型号的速率和额度，不用改平台）。做法：desk-agent 第一次登记拿到编号以后，由已登录的 `--remote-host` 用 ycode 现有的认领码流程，把它认领进同一个账号。**这一步要先在测试平台上验证**（计划的 E3）。走不通的话，就问用户要不要改平台。
- **控制端的节点不登录账号**：它只拿着凭据去连。中转费记在被控端所属的账号上。

## 交接的凭据（H2）

- ① 控制端发 `CMD_DESK_OPEN`，带上控制端桌面节点公钥的指纹。这条消息在 ycode 的 `proto/route.c` 登记为 VIEW 档。
- ② 被控端的 core 先检查：“允许远程桌面”开着，而且这个连接的配对档允许。然后向 desk-agent 要一张凭据。
- ③ 凭据的规矩：
  - **一次性**：用过一次就失效，不管成没成。
  - **有效期 60 s**。
  - **只认 ①里那把公钥**：被转给别人也没用。
  - **权限有上限**：VIEW 档只有 `YR_PERM_VIEW`；FULL 档是 `YR_PERM_ALL`，其中 `YR_PERM_LOGIN` 只在服务模式下有。
  - desk-agent 同时最多有 8 张没用掉的凭据，满了就丢最旧的。
- ④ `EV_DESK` 把编号（直连的环境给地址、端口和直连密钥）、凭据和权限上限交给控制端。⑤ 控制端用凭据连接，连上后要的权限不超过上限。
- **不留长期配对**：在 ycode 里删掉这台设备，或者撤销它的配对，以后就再也要不到凭据。
- **只认凭据（H7）**：桌面节点拒绝没有凭据的会话，同账号的 owner 也不例外，所以 YRemote 独立版连不上它。在 YRemote 的“我的设备”里，它会显示成 yremote 型号的一台设备；要把它藏起来，平台的设备记录得加一个标记（比如 `kind: "ycode-desk"`，`device_list` 默认不列），这要改平台、部署前问用户（计划的 E6）。在那之前它照样显示，只是连不上。
- **还能带文件和端口映射**（2026-12-31，libyremote 0.2.0）：要凭据时明确写了 `YR_PERM_FS`、`YR_PERM_FWD` 才有，不写就和原来一样；终端、防窥、重启永远不给。不开画面也能单独用。多了什么风险、怎么拒绝见 [`security.md`](security.md) 的“一次性凭据”。ycode 现在只发 VIEW 或 ALL 两种，要用得在 `src/core/remote/desk.c` 里放开。
- **手机也能用**：`viewer/phone.h` 收 `EV_DESK` 里那条 `give` 消息原文，经平台按编号、直连两种都行；断线后要另一张凭据时，正在传的文件不丢。界面用 `yaibest/yremote-kit`（[`mobile.md`](mobile.md)）。
- 引擎要改的地方：加一种“凭据”认证方式（一次性、绑定公钥、带权限上限），再加一个“只认凭据”的开关。凭据的解析有长度上限和 fuzz target。

## 被控端的规矩，和 YRemote 一样

- **“允许远程桌面”只能在那台电脑本机打开**，默认关。远程的 ycode 客户端改不了它：这项设置的作用域是 LOCAL 档。
- 被控时屏幕上一直有标志：YRemote 的被控横幅放进 ycode 窗口，desk-agent 再显示屏幕上的标志。被控端随时可以一键断开。
- 看、操作、剪贴板、文件、声音分开记录；会话记录写在 `<ycode 数据目录>/desk/` 里。

## 控制端在 ycode 里

- 入口：环境列表和状态栏的环境菜单里有“远程桌面”。只有经直连或平台连上、对方是 macOS 或 Windows、对方开了“允许远程桌面”时才出现。是否出现，由被控端 core 在 `EV_HELLO` 的 s1 里报告。
- 一块屏一个标签：标签里是 `yr_remote_view`，标签条、控制中心和画质菜单照 YRemote 第 11 批，做成库里的部件，由 ycode 的标签系统放进去。关掉最后一个标签就断开。
- 线程：`yr_viewer` 的解码线程和 libnpf 的线程把画面交给 UI 线程（`yb_wake_ui`），照 ycode 的“worker 不调 CUI”规矩。
- 权限（G9）：控制端截获系统快捷键，要“输入监控”或“辅助功能”权限（macOS），或者 Windows 的低层键盘钩子，第一次打开远程桌面时请求。被控端的 YCode 要“屏幕录制”和“辅助功能”权限（macOS），第一次打开“允许远程桌面”时请求。权限都给 YCode.app，因为 desk-agent 编在 YCode 里（H3）。

## 代价

- **第二次打洞**：P2P 单轮 P50 约 24 ms，打不通走中转约 1.4 s（ycode 第 16 批的实测）。这只发生在打开远程桌面那一刻，不影响 ycode 自己的连接。
- **多一个进程、一组套接字**：desk-agent 空闲时的内存和 CPU 在 E3 量。连着时和 YRemote 一样（Windows 1080p 静止时约 145–160 MB，`../service.md`）。
- 账号的设备列表里，每个开了远程桌面的环境多一台 yremote 设备，直到 E6 的标记做完。

## 不做

- SSH 环境、Linux 环境的远程桌面。
- 和 ycode 共用一个 libnpf 节点（G3 改成了不共用）。
- 用同一台机器上装着的 YRemote 当被控端（H4）。
- YRemote 独立版去控 ycode 的环境（H7）。
- macOS 的服务模式。
