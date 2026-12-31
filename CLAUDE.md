# yremote

用 CUI 做的原生远程控制应用（对标 UU 远程、TeamViewer）：同一个程序既是被控端也是控制端。画面用系统的硬件编码器，传输、打洞、中转用 libnpf，账号、设备、配对和中转用 ycode 的平台（ycode-platform）。

## 这份文件

这里只放规则、方向和基础信息：每次改动都要遵守、或者决定往哪走的东西。**功能怎么实现的、实测数字、踩过的坑写在 `docs/`**。设计在 `docs/design/`（“做成什么样、为什么”），分批的计划在 `docs/plans/`（“先做哪个、做到什么算完”）。只有规则、方向、选型或分层变了才改这份文件。

## 方向与边界

- **先做独立的 YRemote**，第一版发出以后再接进 ycode（2026-12-19 定，2026-12-22 定了接法：`docs/design/embed.md`）。接进去时，YRemote 拆成独立的库 `yaibest/libyremote`，ycode 和以后别的程序都通过 submodule 用它，不反过来；库不认识具体的程序（不定义 `YB_APP`、不假定数据目录，include 带 `yremote/` 前缀）。
- **公网优先**：默认参数、档位和验收按“跨城、可能走中转、有丢包”定。局域网的极致档（JPEG XS、无损区域，要 200 Mbit/s 以上）不做。
- **编解码一律用系统和厂商的硬件接口**（VideoToolbox、Media Foundation、NVENC、AMF、oneVPL、VAAPI、MediaCodec）；软件编解码只当兜底，只用宽松许可证的 C 库。
- **只看文档，不看源码**：Sunshine、Moonlight（GPL-3.0）、RustDesk（AGPL-3.0）以及其他 GPL / AGPL / 闭源的远控产品，只读它们公开的文档、wiki、issue 和协议说明，不读、不抄、不翻译源码。
- **平台不碰内容**：画面、输入、剪贴板、文件都在 libnpf 的端到端加密会话里；中转只转发密文。平台只管账号、设备、配对、打洞、中转和套餐。
- **被控端的权限如实声明**：看、操作、剪贴板、文件、声音分开授予；被控时屏幕上一直有标志，被控端随时一键断开。
- **名字的写法**：给人看的是 **YRemote**（窗口标题、菜单栏、`YRemote.app`、安装包、界面文字）；标识一律小写 **yremote**（可执行文件、数据目录 `~/.yremote`、服务名、分支前缀 `yremote/`、平台上的型号 `yremote`、协议里的 `name`）。
- 参考过的产品只在 `README.md` 的致谢里列一次；`docs/` 里直接写我们的设计和理由。

## 语言与依赖

- **Apache-2.0**（根目录 `LICENSE`）。引进的代码和依赖必须能并进 Apache-2.0：宽松许可证可以，GPL/LGPL/AGPL/MPL 和来源不明的代码不行。
- **我们自己写的代码全部用纯 C（C99）**。平台层只在系统要求时用 Objective-C（`.m`）；Windows 的 COM 接口用 C（`COBJMACROS`）。不使用 Rust、Go、C++。例外只有 `apps/`（手机应用，2026-12-25 用户同意）：那里用 Swift、Kotlin，只写界面和系统接口，规则、协议、手势都在库里用 C 写。如果某部分看起来非用别的语言不可，先停下来问用户。
- **ybase 是 submodule**（`third_party/ybase`，`yaibest/ybase` 的 `main`，和 ycode 共用，2026-12-20 ycode 第 18 批）：字符串、UTF-8 截断（`yb_snprintf`、`yb_utf8_cut`）、分配（`yb_malloc` 等）、SHA-256、写盘（`os/fs.h`，库的 `os/files.c` 用它）、唤醒 UI 线程（`yb_wake_ui`）都用它的，不再自己写一份；它要的程序名在 `src/app/ident.c` 的 `YB_APP`（库里不定义）。改它照 ycode 的流程（在 submodule 里提交、推送，两个应用钉同一个提交）。
- **libyremote 是 submodule**（`third_party/libyremote`，`yaibest/libyremote` 的 `main`，公开仓库）：YRemote 的引擎。Opus、zstd 跟着它（它的 `third_party/`）。
- **yremote-kit 是 submodule**（`third_party/yremote-kit`，`yaibest/yremote-kit` 的 `main`，公开仓库，2026-12-31 从 `apps/` 拆出）：手机上的画面、文件页、桥和引擎的合并构建，ycode 的手机应用也用。它不认识账号和设备列表，没有自己的词；改它先读它的 `CLAUDE.md`。
- **CUI、YKit、libnpf 是 submodule**（2026-12-19 用户定，和 ycode 共用）：`third_party/cui`、`third_party/libnpf` 指向 yaibest 的 fork（`yaibest/CUI`、`yaibest/libnpf` 的 `yaibest` 分支，2026-12-20 前叫 `ycode`），`third_party/ykit` 指向 `yaibest/ykit` 的 `main`（ycode 的 kit、layout 的 split / stack、look 抽出来的组件）。改它们：在 submodule 里改、照它的规矩记录（CUI 先读它的 `CLAUDE.md`，改动记进 `README.ycode.md`；libnpf 每项一个提交，记进 `README.ycode.md`）、推到 fork，再在这里提交新的 submodule 指针；ycode 也要更新到同一个提交。libuv、yyjson、Monocypher 以源码目录 vendored，和 ycode 的 `third_party/` 逐字节相同（2026-12-20 起，原来是上游的 submodule；ycode 的第 18 批 LB0）：libuv v1.53.0 带 ycode 的两处 Windows 改动（`uv_win_spawn_job`、`CREATE_NO_WINDOW` 时不加 `DETACHED_PROCESS`，标着 “ycode's change”），yyjson 0.13.0，Monocypher 4.0.3（只有那五个文件）。升级在 ycode 做，再原样拷过来。克隆后 `git submodule update --init`。
- 其他第三方依赖只用宽松许可证的 C 库，以源码形式 vendored 在 `third_party/`，用 CMake 构建；厂商 SDK 只 vendor 头文件（接入前打开它的 LICENSE 核实），运行库在用户机器上检测到才用，不捆绑。加或换依赖后更新 `THIRD-PARTY-LICENSES.txt`。
- 纯 C 的内存安全靠这几样兜住：按生命周期分配的 arena；“指针 + 长度”的切片；开 ASan/UBSan 的调试构建；**所有解析外部输入的代码（网络消息、码流头、剪贴板、文件名）都有 fuzz target**。

## 约束

照 ycode 的性能、资源与健壮性约束（`../ycode/CLAUDE.md` 的同名一节）执行，下面是这里特别要紧的：

- **一切都有上限**：每个队列、缓存、缓冲都有条数或字节上限，定义成常量，旁边写明到上限时怎么办（丢最旧的、背压、报错）。视频帧宁可丢，不排队。
- **热路径不 malloc、不拷贝**：每帧的截屏、编码、解码、上屏走复用的缓冲或 GPU 纹理；能零拷贝的地方不经 CPU。
- **不阻塞**：网络线程、编码线程、UI 线程互不等待；跨线程只传消息或转交所有权的数据块；共享的可变状态只允许少数几处（队列、取消标志），用互斥锁保护并注明。
- **性能结论要有测量数字**：延迟按段计（截屏、编码、排队、网络、解码、上屏），每个改动在 netem 和真实网络下各量一次，超出预算就是回归。
- **被控端是最高风险的部分**：Windows 上是 SYSTEM 服务、听网络。服务进程只做身份、连接和转发，不解析画面以外的复杂输入；解析一律有长度上限和 fuzz。

## 目录与分层

**引擎在库里**：`third_party/libyremote`（`yaibest/libyremote` 的 `main`，2026-12-22 第 12 批 E1 拆出去）。base、proto、os、session、host、service、viewer 和 `ui/remote_view` 都在 `third_party/libyremote/src/yremote/<层>/`，分层的表和规矩在它的 `CLAUDE.md`；`docs/` 里写的 `src/host/host.c` 这类路径，现在指库里的 `src/yremote/host/host.c`。改库照 submodule 的流程：在库里提交、推送，再在这里提交新的指针（ycode 钉同一个提交）。

留在 YRemote 的：

| 目录 | 内容 | 可以依赖 |
|---|---|---|
| `src/app/` | 程序的 main、窗口、托盘、设置、登录；`ident.c`（ybase 的 `YB_APP` 和库的 `yr_ident`，main 第一件事 `yr_ident_set`）；界面文字 `strings.h`（`S()`、`SF()`），词在 `src/app/locales/<语言>/yremote.ftl`（YKit 的多语言，G7），`tools/gen-i18n.sh` 生成 `tr_ids.h`、`tr_table.c`（不手改） | 库的对外头文件（`yremote/…`）、CUI、YKit |
| `apps/ios/` | iPhone、iPad 应用；Xcode 工程由 `project.yml` 生成，不进仓库 | yremote-kit 的两个 framework 和 `tools/build-phone.sh` 打出来的引擎 |
| `apps/android/` | Android 应用：`app/` 是应用（`app/src/main/c` 是它自己的 JNI），`uitest/` 是界面测试 | yremote-kit 的三个模块和 `tools/build-phone.sh` 打出来的引擎 |
| `apps/locales/` | 手机应用的词（`<语言>/phone.ftl`），`tools/gen-i18n.sh` 生成 `Words.swift`、`words.xml` 等（不手改） | |
| `site/` | 官网（Hugo，中英文）和宣传片：实录、合成、配乐、编码的脚本；画面里的桌面和文件都是编的，不录用户的东西（`site/README.md`） | 实验台、`src/app/take.h` |
| `tools/lab/` | 实验台 `yremote-lab` 和端到端检查 | 库、`src/app/ident.c` |

界面上给人看的词一律放进 `.ftl`，改完跑 `tools/gen-i18n.sh`；`tests/run.sh` 用 `--check` 查生成的文件是不是最新的。

## 构建与测试

- 开发构建：`cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DYREMOTE_ASAN=ON && cmake --build build -j8`；量延迟用 Release（`build-rel`），ASan 会拖慢。
- 快速检查：`tools/check.sh`（构建、单元测试、分层、密钥、版本、生成的文件、fuzz 种子，约一分钟；新工作树先跑 `tools/worktree-setup.sh`，ycode 开工作树时自己会跑）。
- 全部自动测试：`tests/run.sh`（库的分层检查、单元测试、fuzz 种子，界面文字表的检查，然后实验台的端到端检查：服务、重连、文件、声音、多显示器）。改到解析外部输入的代码后跑 `third_party/libyremote/tools/fuzz.sh 60 <目标>`。
- 手机：`tools/build-phone.sh ios`（或 `android`），再 `cd apps/ios && xcodegen generate` 后用 Xcode 构建；界面测试 `tools/lab/phone-ui.sh`、`phone-app.sh`、`phone-away.sh`，量延迟 `tools/lab/phone-run.sh`；Android 用 JDK 21 在 `apps/android` 里 `./gradlew :app:assembleDebug`，界面测试 `tools/lab/android-ui.sh`、`android-app.sh`、`android-away.sh`；改了 yremote-kit 再跑 `tools/lab/kit-check.sh`，直连和 `number` 各一次（`docs/lab.md` 的“手机”）。
- Windows：102windev 上构建和跑单元测试，交互会话里的事（截屏、注入、服务）用计划任务 `/it` 起（`docs/lab.md`）。

测试不碰用户的东西：数据目录一律指向临时目录（`YREMOTE_DATA_DIR`）；真实网络测试用测试平台 ycc.yai.best，部署和改平台要用户先同意。

## docs 索引

| 文件 | 什么时候读 |
|---|---|
| `docs/design/README.md` | 已定的决定、来源、各设计文件 |
| `docs/plans/README.md` | 分批计划和先后 |
| `docs/lab.md` | 实验台、各实验和实测数字、Windows 上怎么测 |
| `docs/service.md` | 系统服务和会话进程：进程、管道协议、重起、日志、安装和卸载、测试 |
| `docs/audio.md` | 声音：截取、Opus、tag 12、播放队列、测试 |
| `docs/files.md` | 文件传输：通道、消息、引擎、续传、名字的清理、测试 |
| `docs/forward.md` | 端口映射：目标检查、窗口和在途量、界面、实测 |
| `docs/terminal.md` | 终端：用户进程里的 shell、限速、断线接回、标签、实测 |
| `docs/privacy.md` | 防窥：黑窗口、锁输入、看门狗、核对截屏、实测和没测的 |
| `docs/record.md` | 截图、录像（MP4）、重启和关机、远程开机：怎么做的、坑、实测 |
| `docs/security-review-2.md` | 第二次安全审查（V0–V15）、各种攻击者能做到什么；改认证、权限、服务、收文件的代码前 |
| `site/README.md` | 官网和宣传片怎么做、怎么重录、哪些数字要一起改 |
| `docs/releasing.md` | CI、发版、官网部署：各工作流、要配置的 secrets、发版步骤；改 `.github/`、版本号、最低系统前 |
| `docs/decisions.md` | 等用户决定的事（产品行为、平台和发布、以后做不做） |
| `docs/blockers.md` | 卡住的和要用户做的 |
