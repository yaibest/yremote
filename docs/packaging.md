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

- 版本号只有一处：`packaging/macos/Info.plist.in` 的 `CFBundleShortVersionString`（`make version`）。
- 这台 Mac 上有两个身份（2026-12-19）：`Developer ID Application: xiaoxiang Li (K3A8GL65N8)`、`Apple Development: yuworm@163.com (XR5XTC2Q2D)`；`make package-signed` 用前者，签出来的程序在 hardened runtime 下照常运行（截图验过）。
- 没有 entitlements：不用 JIT、不用麦克风（系统声音经 ScreenCaptureKit）、不进沙盒。屏幕录制、辅助功能权限按签名的身份记：换了签名身份，系统设置里要重新允许。
- 还没做（`docs/blockers.md` 6 / 安装包）：Windows 的安装程序（现在是 zip，服务用 `--install-service` 装）、应用内更新。
