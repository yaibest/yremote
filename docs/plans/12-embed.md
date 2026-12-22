# 第 12 批：接进 ycode

**状态**（2026-12-22）：用户让提前开始（第 6 批还没发，G1 原定等它）。

- E0 做完：CUI、libnpf、ybase 两边本来一致，YKit 从 0.11.1（1c812b8）升到 0.16.0（9a92b08，和 ycode 一致），`tests/run.sh` 全过。
- E1 做完：`yaibest/libyremote`（公开，用户定）建好，YRemote 用 submodule `third_party/libyremote`。程序的身份（服务名、管道、系统目录、launchd 标签、对话框和 HTTP 的名字）改由程序传 `yr_ident`；`YB_APP` 搬到 `src/app/ident.c`；Opus、zstd 跟着库；`cmake/deps.cmake` 让单独构建和 YRemote 共用一份依赖的写法；`YREMOTE_ZSTD_TARGET` 给自己带 zstd 的程序（ycode）用。界面文字换成 YKit 的多语言（`src/app/locales/*/yremote.ftl`，287 条，两种语言逐条和原表对过）。实测：`tests/run.sh` 全过；库单独 `tests/run.sh` 过；102windev 构建、单元测试 29 项 781 次检查全过；Mac 回环截屏到解码 p50 拆之前 9.43 / 9.64 / 9.71 ms，拆之后 9.40 / 9.45 / 10.16 ms（各 12 s，Release）。

- E2 做完（2026-12-22，ycode 第 19 批 D1）：`proto/grant.h`（一次性凭据、绑定公钥、权限上限，表 8 张）、`host` 的 `grant_only`、`viewer` 的 `grant`；`service/granted.h`（只认凭据的被控端，ycode 的 `--desk-agent`）；平台上用节点的配对密码（每次换、没人看后作废并删掉配对：没有主人的节点开不了分享码）。`tools/lab/grant-check.sh`。
- E3、E6（2026-12-23）：桌面节点归到主机所在的账号（平台 `claim_new`，领取码绑定节点的号码；节点标 `kind: desk`，不进设备列表）；归了账号改用一次性分享码。库里是 `proto/grant.h` 的 `node`、`claim` 两种消息；顺带修了 `yr_viewer` 留着调用方的 `name` 指针（打开之后才发的“你好”读到的是乱字节，会话永远停在“正在连接”）。平台 12-23 已部署到 ycc.yai.best。撤销设备时换直连密钥：`rekey` 消息，服务模式由 `yr_conf_rekey_ask` / `_take` 让服务原地换。
- E4 的控制页进库（2026-12-22，ycode 第 19 批 D4a）：`ui/desk.h`（`yr_desk`：会话、键、剪贴板两个方向、`yr_desk_page`、`yr_desk_rows`、`yr_desk_banner`；程序自己的事经 `yr_desk_host`），词在库自己的目录（`kit_tr_yremote_desk`，116 条）。YRemote 改用它：`tools/shots.sh` 的 11 张控制页截图和搬之前逐字节一致，`tests/run.sh` 全过。

[计划总览](README.md) · 设计：[接进 ycode](../design/embed.md) · 决定：[`decisions.md`](../decisions.md) 的 G 节

**目标**：在 ycode 里连上一个环境（直连或平台），就能在标签页里远控那台 macOS 或 Windows 电脑，看、操作、剪贴板、文件、声音全都有。YRemote 拆成独立的库 `yaibest/libyremote`，以后别的程序也照这样接。

## 步

| 步 | 在哪个仓库 | 内容 | 做到什么算完 |
|---|---|---|---|
| E0 对齐 | 两边 | CUI、libnpf、YKit、ybase 两边都更新到最新（G5） | 两边的提交一致；YRemote 的 `tests/run.sh` 和 ycode 的 CUI ctest、受影响的自测都过 |
| E1 拆库 | YRemote、新仓库 | 建 `yaibest/libyremote`（`yremote_core`、`yremote_ui`），include 带 `yremote/` 前缀，库里不定义 `YB_APP`、不假定数据目录；分层检查、单元测试、fuzz 搬过去；YRemote 程序改成用 submodule；`strings.c` 换成 YKit 的语言文件（G7） | YRemote 的全部测试、`service-check.sh`、102windev 上的构建和单元测试都过；Mac 回环的截屏到解码 p50 和拆之前相差不到 1 ms |
| E2 凭据 | libyremote | 引擎加“凭据”认证（一次性、60 s、绑定公钥、带权限上限）和“只认凭据”的开关；凭据管道的消息格式固定 | 单元测试：凭据过期、用两次、换一把公钥、权限超过上限，全部被拒；同账号的 owner 在只认凭据时被拒；新解析器的 fuzz 跑 60 s |
| E3 被控端 | ycode | `ycode --desk-agent`，由 core 拉起、看着；“允许远程桌面”开关（本机才能改）；型号凭据，以及认领进同一个账号；`EV_HELLO` 报告能不能远程桌面；`CMD_DESK_OPEN` / `EV_DESK` 在 `route.c` 登记 | 在测试平台 ycc.yai.best 上：desk-agent 登记成 yremote 型号、归到同一个账号（改平台、部署之前先问用户）；量 desk-agent 空闲时的内存和 CPU |
| E4 控制端 | ycode | 远程桌面入口、标签页里放 `yr_remote_view`、标签条和控制中心、被控横幅；G9 的权限请求 | Mac ↔ Windows 两个方向各连一次：看、操作、剪贴板、文件、声音都能用；跑真实网络的三种路径（P2P、只走中转、限速的中转）；和 YRemote 独立版相比，延迟各段相差不到 1 ms |
| E5 服务模式 | ycode | Windows 的“安装远程桌面服务”（`ycode --desk-service`，H5），用库里 `service/` 的代码，换成 ycode 的标识；装着的 YRemote 不受影响 | 102windev 上装、卸载各一次；锁屏、UAC 弹窗、管理员窗口都能看、能点；和装着的 YRemote 服务同时跑、互不干扰 |
| E6 设备标记 | 平台 | 设备记录加 `kind`，`device_list` 默认不列桌面节点，这样它不出现在 YRemote 的“我的设备”里（H7） | 改平台要用户先同意；部署前备份、旧容器留着 |

## 先后

E0 → E1 → E2 是 YRemote 这边，可以连着做。E3 依赖 E2，E4 依赖 E3。E5、E6 在 E4 之后，可以穿插做。

## 不做（这一批）

- SSH 环境、Linux 环境（H1、G2）。
- 共用 ycode 的 libnpf 节点（G3）。
- macOS 的服务模式。
- 手机上的 ycode 远控电脑：等第 7 批的手机控制端。
