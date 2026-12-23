# 终端（第 13 批 T3，2026-12-23）

[设计：远控工具](design/tools.md) · 协议 `proto/term.h`（tag 20，prio 0，消息 48–55，`fuzz_term`）

## 被控端

- 每个终端是用户进程（`service.md`）里的一个 shell，普通用户权限：`session/terms.c`，一个线程管全部。会话进程和服务只转字节，不解析。没装服务时用户进程就在程序自己里面。
- shell 只能从被控端自己列出的里选（`SHELLS`，最多 24 个），控制端发不了命令行。shell 的环境里没有 `YREMOTE_*`。
- **背压**：256 KB 没确认就不再读这个 shell。
- **限速**：每个控制端最多 256 KB/s，RTT 不到 20 ms 时 1 MB/s；`rate.c` 再按路径往下降。来由：20 Mbit/s、RTT 120 ms 的路上不限时，`yes` 会让画面掉帧。1024 字节以内的输出不排队，先走：不然 `yes` 跑着时，另一个终端的回显要 12–37 ms（直连）。
- **断线**：shell 留 5 分钟，最近 256 KB 能重放。`OPENED` 给的 32 字节凭证接回，凭证接不上就是“没有这个终端”。标志条上写“还有 N 个终端开着”，可以在那里结束。
- 锁屏时不收输入、不开新的；收回“终端”权限时全部挂断。开和关各记一条会话记录，不记内容。
- 上限：一个控制端 4 个，全部 16 个（含断线留着的）；没处理的消息 4 MB。

## 控制端

- `viewer/termc.c`：开、输入、确认、凭证；断线后等通道回来自动接。没有连接时输入不收，也不攒着。没发出去的输入最多 1 MB。
- 标签 `ui/term_page.c`：`kit_term`。标题跟着程序走，`.exe` 路径只显示程序名。多行粘贴先问。标签条的 `+` 里有新终端，关掉就回到上一个标签，设备卡片菜单也有（只开终端，不要画面）。
- 按键：终端拿着键盘时，窗口只截 ⌘（Windows 上 Ctrl+Shift）开头的；程序在自己的输入钩子里先问 `yr_desk_term_key`，YRemote 用 `yr_desk_install`。
- 只在有 `libghostty-vt` 的平台编进来（`YR_HAVE_TERM`）：macOS arm64、Windows x64。别的平台没有入口，仍然能当被控端。
- ycode 默认不显示：要在 `yr_desk_host.features` 里写 `YR_DESK_F_TERM`。

## 测试和实测

- 单元测试 `proto_term`、`session_terms`；`tools/lab/term-check.sh`（`tests/run.sh` 里断网 15 s，`OUT=60` 是验收用的）。
- 实验台：`yremote-lab view --term run:命令`、`--term bench`（回显延迟，单独和旁边有 `yes`）、`--term outage`（断网后接回，再用错的凭证试）。界面：`YREMOTE_TEST_TAB=4`、`YREMOTE_TEST_PASTE=文字`、`YREMOTE_TEST_INPUT`。

| 项 | 要求 | 量到（Release，M4） |
|---|---|---|
| 回显，直连 | `yes` 跑着时不变差 | 单独 0.3 ms，有 `yes` 0.4 ms，画面 60 fps；`yes` 1.05 MB/s |
| 回显，RTT 120 ms、20 Mbit/s | 同上 | 单独 122.8 ms，有 `yes` 130.8 ms，画面 58.8 fps |
| 断网 60 s | 接回原来的 shell | 是，同一个进程号；错的凭证接不回 |
| zsh、vim、中文、改大小 | 正常 | 截图看过 |
| Windows PowerShell | 正常 | 102windev 上中文、Tab 补全正常 |
| 服务模式的身份 | 登录用户，没有提升 | `whoami` 是登录的用户，Medium 完整性，Administrators 组仅用于拒绝 |

没看过的：装好的服务上从界面开终端（102windev 锁着屏）；窗口最小化时长时间大量输出（最多停在 256 KB，回来继续）。

## 修掉的别的问题

- 断网超过一次请求的时限后，控制端把超时当成“被拒绝”，不再重连（`viewer.c`）；现在继续重试。
- Windows 上程序退出前最后的输出会丢（ybase 0.4.1，`pty_win.c`）。
- 确认框开着时，按键会漏进后面的终端（YKit 0.19.0）。
