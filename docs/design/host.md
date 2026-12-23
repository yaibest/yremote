# 被控端：进程、权限、开机自启

[设计总览](README.md)

远控产品和“看一个窗口”最大的区别在这里：被控端要在没人的时候、锁屏的时候、登录界面上都能用。

## Windows

```
yremote --service（SYSTEM，服务，开机自启，session 0）
  ├─ libnpf 实例：身份、在线、配对、打洞、中转
  ├─ 会话管理：一次远控 = 一次服务；权限判断、确认弹窗的请求、记录
  ├─ 替本机的界面去控别人：本机管道，按用户隔离（architecture.md）
  ├─ 起会话进程：WTSGetActiveConsoleSessionId → 用服务自己的令牌换到那个会话
  │   （DuplicateTokenEx + SetTokenInformation(TokenSessionId) + CreateProcessAsUser）
  ├─ 会话切换（WTS_CONSOLE_CONNECT / 登出 / 切换用户）时重起会话进程
  └─ Ctrl+Alt+Del：SendSAS（要服务身份，且组策略允许软件发 SAS）

yremote --agent（SYSTEM 身份，但在用户的会话里）
  ├─ 截屏：WGC；输入桌面是 Winlogon（登录、UAC、锁屏）时换 Desktop Duplication
  ├─ 跟着输入桌面走：OpenInputDesktop + SetThreadDesktop，切换时重建截屏
  ├─ 编码：NVENC / AMF / oneVPL / MF
  ├─ 注入：SendInput；剪贴板；光标形状
  └─ 和服务之间：命名管道（只允许 SYSTEM 和这个服务的 SID，带上限，见 architecture.md）
```

- 会话进程用 SYSTEM 身份是为了能进 Winlogon 桌面（登录、UAC 的安全桌面）。它不解析网络来的东西：网络来的字节只到服务，服务转给它的只有已经解析、校验过的输入事件。
- **用户进程**（第 13 批，[`../service.md`](../service.md)）：`yremote --user-host`，会话进程用登录用户的令牌起，文件、终端、端口映射、剪贴板的图片和文件都在里面做；会话进程只按权限转字节，不解析（[`tools.md`](tools.md)）。
- 会话进程崩溃：服务 1 s 后重起，60 s 内第 3 次就不再起，并在控制端显示原因（照 ycode 的主机辅助进程）。
- 没装服务的“临时模式”（像 UU 的“免安装”）：程序以当前用户身份直接当被控端，不能进登录界面和 UAC，退出就没了。第 4 批先做这个，第 5 批再做服务。
- 待验证：WGC 和 Desktop Duplication 在登录界面、UAC、锁屏、多显卡、远程桌面会话（RDP 连着时）下各自的行为；SendSAS 的组策略默认值。

## macOS

```
LaunchDaemon（root，开机自启）：yremote --service
  ├─ libnpf 实例：身份、在线、配对、打洞、中转
  ├─ 会话管理
  └─ 替本机的界面去控别人：本机管道，按 uid 隔离（architecture.md）

LaunchAgent（每个登录用户，LimitLoadToSessionType = Aqua）：yremote --agent
  ├─ 截屏：ScreenCaptureKit；编码：VideoToolbox
  └─ 注入：CGEvent；剪贴板：NSPasteboard；光标形状

LaunchAgent（登录窗口，LimitLoadToSessionType = LoginWindow）：yremote --agent --login-window
  └─ 登录界面的截屏和注入（待验证：哪些接口在登录窗口里可用）

服务 ↔ 会话进程：Unix 域套接字（只允许 root 和本程序，带上限）
```

- **权限只能在本机由人点同意**：“屏幕录制”（截屏）、“辅助功能”（注入）。远程授予不了，这是 macOS 上所有远控产品的共同限制。安装向导里逐项引导；没授权时被控端照样上线，但控制端看到“对方还没允许屏幕录制”，不是黑屏。
- 系统升级后权限偶尔被重置：会话进程每次起来检查，没了就在被控端弹提醒，并告诉控制端。
- 权限挂在单独签名的 `YRemote.app` 上（Developer ID 签名、公证）；不上 Mac App Store（要沙盒，做不了）。
- “临时模式”：不装 LaunchDaemon，程序自己当被控端（同 Windows）。第 2 批先做这个。

## Linux

第 7 批再做：X11 先（XShm / XDamage 截屏、XTest 注入）；Wayland 每次要门户授权，无人值守难（待验证门户的 `restore_token`）；无头服务器要虚拟显示。

## 开机自启和更新

- Windows：服务 `yremote`，自动启动（延迟启动）；安装包装服务、卸载删服务。
- macOS：`/Library/LaunchDaemons/best.yai.yremote.service.plist`、`/Library/LaunchAgents/best.yai.yremote.agent.plist`。bundle id 是 `best.yai.yremote`（12-19 定，和 ycode 手机应用的写法一致）。
- 装服务时程序先拷到只有管理员能改写的位置再登记（`security.md` 的“以谁的身份做事”；设计，第 13 批 S1）。
- 更新：照 ycode 的应用内更新（minisign 签的清单）；更新服务时先断开会话、告诉控制端“对方在更新，稍后重连”。

## 数据目录

装了服务时，服务的在系统位置（Windows `%ProgramData%\yremote`，macOS `/Library/Application Support/yremote`，只有 root / SYSTEM 可写）：libnpf 的身份、配对、平台配置、访问密码的哈希、会话记录。临时模式下这些在当前用户的 `~/.yremote`；装服务时搬进系统位置（身份不变，编号不变）。界面自己的（设备列表的缓存、窗口布局、设置、本机管道的令牌）总在当前用户的 `~/.yremote`。
