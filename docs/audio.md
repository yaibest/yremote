# 声音（第 6 批）

[设计：传输](design/transport.md)

## 路径

```
被控端：系统的声音（Windows：默认输出的 WASAPI loopback；macOS：要 ScreenCaptureKit 的音频，还没做）
  → 48 kHz 立体声 float → 每 20 ms（960 样本）一个 Opus 包（RESTRICTED_LOWDELAY，96 kbit/s，复杂度 5）
  → media tag 12，prio 1，max_age 200 ms，FEC 自动（libnpf）
控制端：libnpf 的线程上解码（Opus 很便宜）；按 seq 补洞（最多 5 包用 Opus 自己的丢包隐藏）
  → 播放队列（最多 250 ms，满了丢新来的；先攒 40 ms 再出声，抽干了再攒）→ 默认输出（macOS AudioQueue，Windows WASAPI）
```

- 一路声音给所有被允许“声音”的控制端：第一个来了才开始截，最后一个走了就停（`host.c` 的 `audio_apply`）。
- 包头（`proto/audio.h`，有 `fuzz_audio`）：magic `YRA1`、seq、截取时刻、每声道样本数、声道数、标志、Opus 包（≤ 1500 字节）。
- **静音不发**（2026-12-22，第 9 批 B3）：一帧全是数字静音（每个样本 < 1e-6）时先照发 5 帧（100 ms），之后不编码、不发；再有声音时编码器重置，第一包带 `YR_AUDIO_F_FRESH`，控制端重置解码器、不补中间的空（seq 只数发出的包，看不出洞）。Opus 的 DTX 只在 SILK 层，这条流是 CELT，用不上。被控端的 `host bytes` 一行里有“没发的静音帧”数。
- 权限：“允许看”和“允许控制”都带声音（`security.md`：声音默认给）；服务模式按访问密码时同样。
- 采样率：设备的混音格式不是 48 kHz 时线性插值换算；16 / 24 / 32 位整数和 32 位 float 都认。

## 测试和实测

- `tools/lab/audio-check.sh`（`tests/run.sh` 里跑）：实验台的合成音（左 440 Hz、右 660 Hz，幅度 0.3）经 netem（30 ms ± 5、1% 丢包）：8 s 收到 374 包，没有要补的（libnpf 的 FEC 都补回来了），解出来的电平 0.208（应为 0.212），截取到解码完 + 排队约 40–47 ms。第二段（`YREMOTE_LAB_TONE_GAPS=1`：每 3 s 只有 1 s 有声音）：8 s 里 165 包（一直有声音时 365），没有一包被当丢包补。
- `yremote-lab audiocheck`（Windows 在控制台会话里跑）：往默认输出放 1 s 的 0.1 幅度音，同时 loopback 截：截到的电平 0.064（放的 0.0707，两头有静音），播放和截取都通。
- 音画同步：同一条路上画面截屏到解码完 p50 约 60 ms，声音约 40 ms + 播放队列的 40 ms 起步，差在 ±30 ms 以内（设计要求 ≤ 80 ms）；没做按画面延迟对齐声音的处理。
- macOS 的播放（AudioQueue）编译过，没在这台 Mac 上放出声音来测（不想在用户的电脑上突然出声）；截取等屏幕录制权限（`blockers.md` 2 / 2）。
