# Windows 虚拟屏：调研结论（P2）

2026-12-23 查 · 用途见 [`tools.md`](tools.md) 的“虚拟屏” · 要用户决定的在 [`../decisions.md`](../decisions.md) 的 J5

只看了微软文档、微软的示例仓库和公开页面，没看别的虚拟屏产品的源码。来源分三种：**微软**（文档、仓库、官方博客）、**社区**、**推断**（我们自己推的，没有人写过）。驱动一行没写，下面没有实测。

**建议：现在不做。** 技术上走得通，卡在签名：要公司主体的 EV 证书和微软的硬件开发者账号，而且微软宣布 2027 下半年起零售驱动必须过 HLK，“attestation 签名就能发”的便宜路快要没了。先建议没显示器的机器插 HDMI 假负载；等有了公司主体和账号、并且真有用户要，再做。

## 三个问题的答案

| 问题 | 结论 | 来源 |
|---|---|---|
| 只用 C 写得了吗 | 多半可以，要编译一次才算数。UMDF 2 文档写明可以用 C，`wdf.h` 兼容 C；IddCx 的函数和结构是 C 的样子，但没有一处明说支持 C；微软的示例是 C++。交换链那段要 D3D11 / DXGI 的 COM，用 `COBJMACROS` 就行 | 微软：[UMDF 2](https://learn.microsoft.com/en-us/windows-hardware/drivers/wdf/getting-started-with-umdf-version-2)、[wdf.h](https://github.com/microsoft/Windows-Driver-Frameworks/blob/main/src/publicinc/wdf/umdf/2.33/wdf.h)、[示例](https://github.com/microsoft/Windows-driver-samples/tree/main/video/IndirectDisplay)；IddCx 那句是推断 |
| 签名要什么 | 见下一节 | |
| 我们的截屏能不能截到 | 应该能，没有明说。DirectX 把间接显示器列在渲染它的显卡上，Desktop Duplication 按输出工作 | 微软：[1.4 的说明](https://learn.microsoft.com/en-us/windows-hardware/drivers/display/iddcx1.4-updates-for-console-and-remote-idds)、[DuplicateOutput](https://learn.microsoft.com/en-us/windows/win32/api/dxgi1_2/nf-dxgi1_2-idxgioutput1-duplicateoutput)；结论是推断 |

## 签名

- **账号**：注册硬件开发者计划要一张 EV 证书、Entra ID 的全局管理员和能签协议的人（[微软](https://learn.microsoft.com/en-us/windows-hardware/drivers/dashboard/hardware-program-register)）。EV 只发给注册的组织，不发给个人（[SSL.com](https://www.ssl.com/faqs/which-code-signing-certificate-do-i-need-ev-ov/)）。
- **证书价钱**（2026-12-23 看的官网）：[SSL.com](https://www.ssl.com/products/software-integrity/code-signing/ev/) 一年 349 美元，密钥存储另计，验证 3–5 天；[Certum](https://shop.certum.eu/certum-ev-code-sigining.html) 359 欧元起。注册账号要不要钱、批多久，文档没写。
- **attestation**（不用跑 HLK）：Windows 10 桌面版起认，Server 2016 起不认；文档现在写“仅供测试”（[微软](https://learn.microsoft.com/en-us/windows-hardware/drivers/dashboard/driver-signing-offerings)）。提交后 5 个工作日内处理。
- **2026-12-18 的公告**：2027 下半年起零售驱动必须过 HLK、由 WHCP 签名，新账号默认不开 attestation；已装的不失效；零售 Windows 以后怎么对待 attestation 驱动还没定（[微软博客](https://techcommunity.microsoft.com/blog/hardware-dev-center/driver-certification-requirements-are-changing-attestation-signing-for-testing-w/4583417)）。没有单独说用户态驱动。
- **用户态和内核态不同**：“必须由微软签才能加载”只管内核态；安装时看的是目录文件的签名，自己的发布证书也算数，但 **x64 以外（arm64）要求 WHQL**（[微软](https://learn.microsoft.com/en-us/windows-hardware/drivers/install/pnp-device-installation-signing-requirements--windows-vista-and-later-)）。只用自己的 EV 证书在 x64 上能不能装，社区的说法互相矛盾，要实测。

## 真做的话

- 做**控制台**驱动，不做远程会话驱动：后者只能用在系统远程桌面建的设备上（[微软](https://learn.microsoft.com/en-us/windows-hardware/drivers/display/iddcx1.4-updates-for-remote-idds)）。
- 最低 IddCx 1.4（Windows 10 1903；带运行时检查可以到 1803，[微软](https://learn.microsoft.com/en-us/windows-hardware/drivers/display/building-iddcx1.4-drivers)）。
- 插：`IddCxMonitorCreate`、`IddCxMonitorArrival`；拔：`IddCxMonitorDeparture`。我们的服务用 `SwDeviceCreate` 建设备（要管理员），句柄一关系统就移除，正好满足“没有连接时一定拔掉”；命令走 `EvtIddCxDeviceIoControl`。
- 没有物理显示器时能不能用：没找到针对 IddCx 的限制。

## 第一步要什么（要用户给）

一台 Windows 11 虚拟机，能关 Secure Boot：`bcdedit -set TESTSIGNING ON`、重启、测试证书装进本机的 `root` 和 `trustedpublisher`、`pnputil /add-driver x.inf /install`。先编一个空驱动答“C 行不行”，再看截屏截不截得到，约一天的活。

## 还没核实

IddCx.h 能不能用 MSVC 的 C 模式编译；x64、开着 Secure Boot 时自己的证书能不能装；没有硬件的虚拟显示器过不过得了 WHCP；2027 下半年起会不会拦 attestation 的用户态驱动；锁屏和 UAC 桌面上截不截得到。
