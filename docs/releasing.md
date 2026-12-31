# 持续集成和发布

GitHub Actions，都在 `.github/workflows/`；构建和打包用仓库自己的脚本（`packaging.md`），本机跑的和 CI 跑的是同一套。

| 工作流 | 什么时候跑 | 做什么 |
|---|---|---|
| `ci.yml` | 每次推 `master`、`yremote/**`，每个 PR | 分层、密钥、版本、生成文件的检查；fuzz 种子；macOS（ASan / UBSan）的单元测试；再调 `packages.yml` 打没签名的包（留 7 天） |
| `packages.yml` | 被 `ci.yml`、`release.yml` 调用 | macOS 的 dmg、zip（发布时签名、公证）；Windows 用 VS 2022 编、跑单元测试，在 Ubuntu 上打 zip 和 NSIS 安装程序，再到干净的 Windows 上静默安装、启动、卸载。发布时再打签了名的 Android APK（没配密钥就不带，只警告），并核对签名证书和版本 |
| `phone.yml` | `apps/`、`third_party/` 等变了 | 手机引擎，iOS（模拟器）和 Android（debug、release）的应用；debug APK 留 7 天。只编不测 |
| `fuzz.yml` | 每天一次 | 每个 fuzz 目标 90 秒，语料接着上次的跑；崩了就失败，输入在 artifact 里 |
| `release.yml` | 推 `v*` 的 tag | 上面的测试和包，`SHA256SUMS`、来源证明，建 GitHub release，再更新官网 |
| `site.yml` | `site/` 变了、发布或撤回了版本、手动 | 官网构建、检查，`master` 的部署到 Cloudflare Pages |

端到端检查（`tests/run.sh`）和会编码的单元测试（`video_codec`、`video_rate`、`video_floor`）不在 CI 里，由 `tools/release.sh` 在本机跑。GitHub 的 Windows 虚拟机没有硬件编码器；macOS 的有，但系统的编码服务会停住不回应：2026-12-28 试过在上面跑九项端到端检查，三台机器都在三轮之内卡死，线程栈都停在 `VTCompressionSessionEncodeFrame` 等 XPC 回应，我们的代码不在回调里。

GitHub 的 macOS 机器常不够：排队满 15 分钟，任务没开始就被取消。`retry.yml` 把这种任务重排，最多两次；它要在 `master` 上才起作用。

Actions 都钉在提交的 SHA 上，Dependabot 每月提一次更新。

## 发一个版本

1. 写 `changelog/X.Y.Z.md`（英文在前、中文在后，就是 release 的说明），提交。
2. `tools/release.sh X.Y.Z`（预览版 `X.Y.Z-beta.N`，用同一份 changelog，程序里显示 `X.Y.Z`）。它检查共享库都钉在 tag 上（见下）、工作区和 submodule 都推过了，跑全部测试，改版本号、提交、打 tag，**推之前会问**。
3. `gh run watch`。签了名的自动公开；没有签名用的 secrets 时只建**草稿**（没签名的程序别的 Mac 不让开），由人决定要不要公开。

版本号的正本在 `Info.plist.in`；`tools/version.sh --set` 一起改手机应用的两处，`--check` 查一致，`YRemote --version` 是程序自己说的。

撤回：`gh release edit vX.Y.Z --draft=true`，再 `gh workflow run site.yml`，下载页回到上一版。

最低系统是 macOS 13.0（`CMakeLists.txt` 的 `CMAKE_OSX_DEPLOYMENT_TARGET` 和 `Info.plist.in`；`libghostty-vt` 按 13.0 编的）。2026-12-28 前没有设，编出来的程序只能在和构建机一样新的系统上打开；`tools/package.sh` 现在会核对两边一致。

**共享库要钉在它自己的版本上**（正式版和预览版一样，ycode 用同一条规矩）：`third_party/` 下有的 ybase、ykit、yagent、libyremote、yremote-kit，钉的提交要带 annotated tag `vX.Y.Z`，`X.Y.Z` 等于那个提交里头文件的版本（libyremote 的是 `yremote/version.h` 的 `YREMOTE_LIB_VERSION_*`，yremote-kit 的是 `engine/kit.h` 的 `YREMOTE_KIT_VERSION_*`），而且库的 origin 上有这个 tag。`tools/release.sh` 一开始就跑 `tools/check-lib-tags.sh`，不满足就在测试之前停下，一次列出所有不满足的库和打 tag 的命令；也可以单独跑，它什么都不改。CUI 和 libnpf 是 fork，只要求提交已经推到远端分支。

## 要配置一次的

仓库的 Settings → Secrets and variables → Actions。GitHub 不让读回 ycode 仓库里已有的，要从原件再填一次：

| Secret | 是什么 |
|---|---|
| `MACOS_CERT_P12` | “Developer ID Application” 证书连私钥导出的 .p12 的 base64：`base64 -i cert.p12 \| gh secret set MACOS_CERT_P12` |
| `MACOS_CERT_PASSWORD` | 导出时设的密码 |
| `APPLE_ID`、`APPLE_TEAM_ID`、`APPLE_APP_PASSWORD` | 公证用：Apple ID、团队编号、在 appleid.apple.com 生成的 App 专用密码 |
| `ANDROID_KEYSTORE`、`ANDROID_KEYSTORE_PASSWORD`、`ANDROID_KEY_ALIAS`、`ANDROID_KEY_PASSWORD` | Android 的签名密钥（`.jks` 的 base64）、口令、别名，见下 |
| `CLOUDFLARE_API_TOKEN` | 权限只要 Account → Cloudflare Pages → Edit |
| `CLOUDFLARE_ACCOUNT_ID` | Cloudflare 的账户编号 |

**Android 的签名密钥**（2026-12-29 生成，只给 YRemote 用）：RSA 4096，别名 `yremote`，有效期 30 年，证书 SHA-256 是 `a0dc683b5f75a2e39aea25660f95cb1de997790bc54017c45eee5832c2653496`（`packages.yml` 会核对）。`.jks` 在发版机的 `~/.config/yremote-release/android-upload.jks`，口令在登录钥匙串的 “yremote android key”，还要另存一份离线备份：丢了它，装过的人只能卸载重装。用调试密钥装过的测试机，也要先卸载才能装正式版。

官网 2026-12-29 第一次上线（https://yremote.pages.dev ，用本机的 wrangler 手工部署的 CI 产物），Pages 项目 `yremote` 已经建好，以后由 `site.yml` 部署。用 agent 跑 `wrangler pages project create` 时，4.177 会改成建一个 Worker，加 `--force` 才是真的 Pages 项目；只在建的时候要，部署不用。

官网的域名：在 Cloudflare 的 Workers & Pages → `yremote` → Custom domains 里加 `remote.yai.best`（域名在同一个账户里时，它会顺手建好 DNS）。Pages 项目换名字时设变量 `PAGES_PROJECT`。

## 官网的图和片子

不进 git（约 76 MB）。`site/tools/media-archive.py publish` 打成一个包，传到本仓库名为 `media` 的 release，并写好 `site/media.lock`（按内容的哈希命名）；提交这个文件，官网构建时就取它、核对哈希。重录之后跑一次。
