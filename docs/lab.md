# 实验记录（第 1 批）

数字回填到 `design/video.md` 和 `design/architecture.md`；这里留原始结果和条件。

## E1：长期参考帧恢复 vs 关键帧（编码器层面）

2026-12-19，M4 Mac mini，macOS 26.6，`tests/unit/test_video.c`（`yremote_unit video_codec`）：1280×720 的合成编辑器画面（每帧滚 3 像素），60 fps，8 Mbit/s，VideoToolbox 低延迟码率控制（`EnableLowLatencyRateControl`）+ `EnableLTR`。第 40–44 帧“丢了”（解码器跳过），第 45 帧请求 `ForceLTRRefresh`；之前收到的 LTR 帧都确认过。

| 编码 | 关键帧 | 丢包后的恢复帧 | 普通 P 帧（平均） | 结果 |
|---|---|---|---|---|
| H.264 High | 48 073 B | **3 791 B**（从 LTR，不是 IDR） | 7 200 B | 85 帧全部解开，跳过 5 帧后恢复帧直接可解 |
| HEVC Main | 50 144 B | **3 189 B**（从 LTR） | 7 210 B | 同上 |

- 低延迟码率控制和 LTR 可以同时开，H.264、HEVC 都可以。
- VideoToolbox 的 LTR 由编码器挑（几乎每帧都带 token），我们只负责把对方确认过的 token 交回去、在丢包后请求刷新。`proto/policy.c` 的“每秒标一帧”在 VT 上不用：由编码器决定，状态机只管“要刷新 / 要关键帧 / 确认”。
- 恢复帧是关键帧的 1/13–1/15：经中转时 420 ms 的关键帧（P0 实测）换成几 KB 的帧。端到端的延迟在实验台上量（步 4–5）。
