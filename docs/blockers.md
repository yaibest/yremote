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
