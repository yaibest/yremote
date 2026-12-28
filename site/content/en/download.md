---
title: "Download YRemote"
description: "The first public version is being prepared. Until then, YRemote can be built from its source."
type: download
---

## Build it yourself

You need Git, CMake 3.20 or later, and the platform’s C compiler (on macOS: the Xcode command line tools).

```
git clone --recurse-submodules https://github.com/yaibest/yremote.git
cd yremote
make release
```

`make help` lists the rest, packages included. How they are made is in [docs/packaging.md](https://github.com/yaibest/yremote/blob/master/docs/packaging.md).

## What it asks for

On macOS, the computer being controlled needs two permissions in System Settings: Screen Recording, to show its screen, and Accessibility, to take the mouse and keyboard. The computer in front of you needs neither.
