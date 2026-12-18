# 第 4 批：Windows

[计划总览](README.md) · 设计：[画面](../design/video.md)、[被控端](../design/host.md)、[输入](../design/input.md)

**状态**：进行中（2026-12-19）：步 1 完成；步 2 做了 Desktop Duplication；步 3 做了 Media Foundation（Intel）；步 4 编译过、没在真实输入上验；步 5 界面能跑（RGBA 上传）。没做的和卡住的见 `docs/blockers.md` 的 4 / *。前置：第 3 批。实机：102windev（`ssh 102windev`）；还要一台 AMD 或 Intel 显卡的 Windows（向用户要）。

## 目标

Mac ↔ Windows 互控（四个方向：Mac 控 Windows、Windows 控 Mac、Windows 控 Windows、Mac 控 Mac 不回归）。Windows 被控端是临时模式（程序开着时；服务在第 5 批）。

## 范围和顺序

| 步 | 内容 | 前置 | 做到什么算完 |
|---|---|---|---|
| 1 Windows 构建 | MSVC 构建、交叉检查、CI；102windev 上跑单元测试 | 第 1 批 | 102windev 上全部单元测试通过 |
| 2 截屏 | WGC（按显示器、不带光标、D3D11 纹理），退路 Desktop Duplication；DPI 和多显示器的坐标 | 1 | 多显示器、125% / 150% 缩放下画面和坐标对得上 |
| 3 编码 | NVENC（超低延迟、HEVC 4:4:4、LTR / RFI）、AMF、oneVPL、Media Foundation；检测和退路；头文件 vendor 前核实许可证 | 2 | 三种显卡（或模拟的退路）都出码流；E1 在 NVENC 上重做一遍 |
| 4 注入和光标 | `SendInput`（鼠标、键盘的扫描码和 Unicode）、光标形状（`GetCursorInfo` / `DrawIconEx` 取图）、剪贴板 | 2 | 端到端能打字、能点；中文输入法上屏的字到达 |
| 5 控制端 | D3D11 解码（DXVA，HEVC 4:4:4 的能力探测）、导入外部纹理到 CUI 的 D3D12（在 ycode 里改）、低级键盘钩子 | 1 | Windows 控 Mac、控 Windows |
| 6 验收 | 四个方向 × 三种路径；E8（各平台的硬件解码能力）的 Windows 部分 | 5 | 设计的目标；数字写进 `docs/` |

## 不做

服务、登录界面、UAC（第 5 批）。
