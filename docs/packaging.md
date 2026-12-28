# 构建和打包

入口是根目录的 `Makefile`（`make help` 列出全部）；真正做事的是 CMake、`tests/run.sh`、`tools/package.sh`、`tools/win-build.sh`。产物都在 `dist/`（不进版本管理）。

| 命令 | 做什么 |
|---|---|
| `make` / `make release` | 调试构建（ASan / UBSan，`build/`）/ 发布构建（`build-rel/`） |
| `make run` | 跑调试构建的程序 |
| `make test`、`make unit`、`make fuzz`、`make check` | 全部测试、单元测试、fuzz 语料跑一遍、分层检查 |
| `make package` | macOS：ad hoc 签名的 `YRemote-<版本>-macos.zip` 和 `.dmg`（本机能跑，别的 Mac 上 Gatekeeper 会拦） |
| `make package-signed` | macOS：用**本机钥匙串里的证书**签名。`SIGN_ID=auto`（默认）先找 “Developer ID Application”（能发给别的 Mac），没有就用 “Apple Development”（只在自己的设备上跑）；也可以 `SIGN_ID="名字或 SHA-1"`。开 hardened runtime，Developer ID 带苹果的时间戳；签完 `codesign --verify` 和 `spctl` 检查（没公证时 spctl 说 “Unnotarized Developer ID”，正常）；dmg 也签 |
| `make notarize NOTARY_PROFILE=名字` | 在 package-signed 之后交给苹果公证并 staple。**会把安装包上传给苹果**；凭据先用 `xcrun notarytool store-credentials 名字` 存进钥匙串一次（Apple ID + app 专用密码，或 App Store Connect 的 API key） |
| `make package-win` | 经 ssh 在 `WIN_HOST`（默认 102windev，`WIN_DIR` 默认 `yr/yremote2`）上用 VS 2022 构建、跑单元测试，取回 `YRemote.exe`，打成 `YRemote-<版本>-windows.zip`。`WIN_SIGN=<证书的 SHA-1>`：用那台机器证书库里的证书在那边 `signtool` 签名（加 DigiCert 的时间戳） |
| `make identities` | 本机钥匙串里能签代码的身份 |
| `make clean` / `make distclean` | 删构建目录 / 连 `dist/` 一起删 |

- 版本号只有一处：`packaging/macos/Info.plist.in` 的 `CFBundleShortVersionString`（`make version`；手机应用的跟着它，`tools/version.sh`）。CI 和发版：`releasing.md`。
- 这台 Mac 上有两个身份（2026-12-19）：`Developer ID Application: xiaoxiang Li (K3A8GL65N8)`、`Apple Development: yuworm@163.com (XR5XTC2Q2D)`；`make package-signed` 用前者，签出来的程序在 hardened runtime 下照常运行（截图验过）。
- 第三方许可证：根目录 `THIRD-PARTY-LICENSES.txt`，`tools/gen-third-party-licenses.py` 生成（加了库就改它的 `PARTS`，`tests/run.sh` 用 `--check` 查）；macOS 放在 app 的 `Resources` 里和 zip 里，Windows 放在程序旁边。
- 大小（第 13 批 T3 加了终端，`libghostty-vt`）：macOS 可执行文件 4.43 → 7.09 MB，zip 2.40 → 3.61 MB；Windows 的 exe 3.29 → 5.45 MB，压缩后 1.58 → 2.60 MB。
- entitlements 只有一条 `com.apple.security.automation.apple-events`（`packaging/macos/YRemote.entitlements`）：重启、关机、注销是发给 loginwindow 的 Apple 事件，第一次要用户在系统的“自动化”提示里允许（`Info.plist` 的 `NSAppleEventsUsageDescription`）。不用 JIT、不用麦克风（系统声音经 ScreenCaptureKit）、不进沙盒。屏幕录制、辅助功能权限按签名的身份记：换了签名身份，系统设置里要重新允许。
## macOS 的 dmg

`YRemote-<版本>-macos.dmg`：打开是 640×400 的窗口，背景上一个箭头和“把 YRemote 拖进‘应用程序’”，左边 YRemote.app、右边“应用程序”的替身，卷有 YRemote 的图标。做法（`tools/package.sh` 的 `make_dmg`）：可写的镜像（`-size` 多留 16 MB，`-srcfolder` 本身留的空间放不下卷图标）里由 Finder 的 AppleScript 摆好窗口和图标，**之后**才放 `.VolumeIcon.icns`（Finder 那一步会把之前放的删掉），再压成 UDZO。Finder 不能被脚本控制时（没权限、没有图形会话）照样出 dmg，只是没有摆放。签名时 dmg 也签。

## Windows 的安装程序

`YRemote-<版本>-windows-x64-setup.exe`（NSIS 3，`packaging/windows/yremote.nsi`；这台 Mac 上用 Homebrew 的 `makensis` 打，exe 在 102windev 上编）：

- 给所有用户装（`C:\Program Files\YRemote`，要管理员）：开始菜单、可选的桌面快捷方式（都是所有用户的）、“程序和功能”里的卸载项。中英两种语言。
- 组件：YRemote 本身；**后台服务（无人值守）**，默认不勾，勾上就跑 `YRemote.exe --install-service`（建服务、加防火墙的允许规则）；已经装过服务的升级时自动勾上并锁定，服务改指向新的 exe（`yr_svc_install` 遇到已有的服务会 `ChangeServiceConfig`）。
- 升级前先停服务、关掉在跑的 YRemote（Windows 不能替换在跑的 exe）。
- 静默安装：`setup.exe /S`；带服务：`setup.exe /S /SERVICE`；装到别处：`/D=<目录>`。
- 卸载：`YRemote.exe --uninstall-service`（服务和防火墙规则），删程序、快捷方式、注册表；**数据留着**（`%ProgramData%\yremote`：编号、密钥、访问密码、平台；用户的 `%USERPROFILE%\.yremote`）。再装时服务目录照用：只有以前的安装锁过的目录（所有者是 SYSTEM / Administrators、DACL 受保护、只有这两者的条目：`yr_dir_is_system_locked`）才用，别人先建的目录照旧挪开不读。`--install-service` 从当前用户的 `.yremote` 只补服务目录里没有的文件，不覆盖（以前会覆盖：102windev 上用户目录里一个旧的 `access` 把服务的访问密码冲掉了）。
- 没有人在电脑前的机器上：`YRemote.exe --set-platform <地址>`、`--set-password <访问密码>`（写服务目录、重启服务）、`--status`、`--new-code`。
- 图标和版本信息编进 exe（`packaging/windows/yremote.rc.in`，版本取 Info.plist）。

102windev 上测过（2026-12-19）：装在已有服务上（服务挪到 Program Files、编号不变）、卸载（服务、文件、防火墙规则、卸载项、快捷方式都没了，数据在）、`/S /SERVICE` 再装（编号 161762477 和临时码照旧）；Mac 经平台连上装好的服务（P2P 11 ms）。

## 图标

`tools/gen-icons.py`（`make icons`）画的（2026-12-19 定的 E 版，`research/icons/` 里有几个候选）：照 ycode 的深色圆角底和银色笔画，系列的标志 Y（ycode 的 Y 原样）放在一块屏幕上，鼠标指针压在屏幕右下角（ycode 是 Y + 终端，YRemote 是 Y + 远程控制）；出 `packaging/icons/yremote-1024.png`、`packaging/macos/YRemote.icns`、`packaging/windows/yremote.ico`、dmg 的背景（1x、2x）、托盘图标 `src/app/tray_icon.c`（同一个图形，macOS 黑色模板、Windows 白色带描边）。产物进版本管理。

## 签名卡住

`make package-signed` 的 `codesign` 要用钥匙串里 Developer ID 的私钥：macOS 会弹窗问“codesign 想访问钥匙串中的密钥”，点“**始终允许**”以后就不再问；点的是“允许”，下一次还会弹，没人点时 `codesign` 一直等（12-19 卡过一次 10 分钟）。

- 还没做（`docs/blockers.md` 6 / 安装包）：应用内更新；安装程序和卸载程序的签名要在 Windows 上 `WIN_SIGN=`（卸载程序还没签）。
