---
title: "下载 YRemote"
description: "macOS、Windows 和 Android 的安装包，也可以从源码构建。"
type: download
---

## 第一次打开

- **Windows**：安装包没有签名，SmartScreen 会询问。点“更多信息”，再点“仍要运行”。
- **Android**：安装包不经过应用商店，系统会问要不要允许浏览器或文件管理器安装应用。同意后再点一次安装包。

## 自己构建

需要 Git、CMake 3.20 或更新，以及系统的 C 编译器（macOS 上是 Xcode 命令行工具）。

```
git clone --recurse-submodules https://github.com/yaibest/yremote.git
cd yremote
make release
```

其余命令（包括打包）用 `make help` 查看。安装包怎么做的，见 [docs/packaging.md](https://github.com/yaibest/yremote/blob/master/docs/packaging.md)。

## 需要的权限

在 macOS 上，被控制的电脑要在“系统设置”里打开两项权限：“屏幕录制”用来显示画面，“辅助功能”用来接收鼠标和键盘。你面前这台电脑两项都不需要。
