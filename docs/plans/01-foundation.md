# 第 1 批：骨架和实验

[计划总览](README.md) · 设计：[架构](../design/architecture.md)、[画面](../design/video.md)、[传输](../design/transport.md)

**状态**：2026-12-19 立项，当天基本做完。步 1–6 做完：构建、base、协议和 fuzz、会话层和主机 / 查看引擎（第 2 批的步 1–3 一起做了）、实验台、E1 / E2 / E4 / E6、输入往返；结果在 [`docs/lab.md`](../lab.md)，结论回填了 `video.md`、`transport.md`、`architecture.md`。步 7（跨两个真实网络）要用户准备网络和平台的型号，记在 [`docs/blockers.md`](../blockers.md)；E3、E5 挪到第 2 批，E8、E9 见 `lab.md`。

## 目标

仓库能构建、能测；被控端和控制端之间的约定（控制消息、帧头）定下来并有 fuzz；编码和抗丢包的选择在实验里有数字，回填到设计。这一批不出界面。

## 范围和顺序

| 步 | 内容 | 前置 | 做到什么算完 |
|---|---|---|---|
| 1 构建 | `CMakeLists.txt`：引用 `YREMOTE_YCODE_DIR` 下的 CUI、libnpf（带 ycode 的补丁）、libuv、yyjson；`src/` 的分层目录和依赖检查脚本（照 ycode 的 `tools/check-deps.sh`）；Debug + ASan/UBSan；`tests/unit/` 和 `tests/run.sh` 的骨架 | — | macOS 上 `cmake --build` 通过；Windows 交叉语法检查通过（照 ycode 的 `tools/check-cross.sh`）；依赖检查在 `tests/run.sh` 里 |
| 2 base | 从 ycode 拿过来改名：UTF-8 安全的格式化和截断、arena、带上限的队列、单调时钟、日志 | 1 | 单元测试 |
| 3 协议 | `src/proto/`：控制消息的编解码（`transport.md` 的表）、视频帧头、光标消息、能力和版本 | 2 | 单元测试；fuzz target（消息、帧头、能力 JSON）跑 60 s 无崩溃 |
| 4 实验台 | `tools/lab/`：把 ycode P0 的 spike（`ycode/desk-p0` 分支的 `spike/desk/`）按新协议改写成实验程序：被控端（合成画面 / 真实截屏）、控制端（无界面的计时）、netem 转发器、经平台的配对 | 3 | 本机回环、netem、真实中转各跑通一次，数字和 P0 对得上 |
| 5 编码实验 | E1（LTR 恢复 vs 关键帧，H.264 High 和 HEVC）、E2（H.264 vs HEVC）、E3（4:4:4）、E4（QP 封顶）、E5（静止补清晰）、E6（单帧上限）、E9（FEC 比例） | 4 | 每项有数字（netem 的 2% / 80 ms 和真实中转各一遍）；结论回填 `video.md`，定下默认参数 |
| 6 输入往返 | 实验台加输入通道和注入（macOS `CGEvent`），测“点击 → 上屏”（`transport.md` 的测量） | 4 | 本机、P2P、中转各有数字；回填 `architecture.md` 的延迟预算 |
| 7 真实网络 | 跨两个网络的 P2P（Mac 走手机热点 ↔ 102windev 在家；Windows 端用实验台的“只收不解码”模式）、只走中转、限速的中转（含 libnpf 补丁 0003 的误判） | 4、5 | 三种路径的单程 p50 / p95 / p99 写进 `docs/lab.md`；限速中转上没有误切到 WS，或者找到原因 |

## 不做

界面、正式的被控端和控制端（第 2 批）、Windows 的编码（实验里 Windows 只当接收端）。

## 风险

- VideoToolbox 的 LTR 在低延迟模式下能不能用、HEVC 支不支持：E1 先验证；不行就退回“小关键帧 + 单帧上限 + FEC”，并重新评估中转档的目标。
- 4:4:4 的码率涨幅太大：中转档默认 4:2:0。
