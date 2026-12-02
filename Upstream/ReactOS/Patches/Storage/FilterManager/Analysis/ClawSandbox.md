# ClawSandbox：客户端样品与 Windows 11 对照

在 Windows 11 上，原版 CLI 可以运行；驱动包没有签名，测试停在签名核验，未安装或加载驱动。在 [ReactOS RC1 客体](ClawSandboxGuest.md)上，同一 CLI 安装服务成功，但驱动在导入绑定时已经失败。两次都没有运行该驱动的文件 I/O 回调。

## 样品身份

证据来自使用者用自有外部源码构建的 [KNSoft/ClawSandbox `17a64e8cadac2ca925a1a1305977de0a69b218db`](https://github.com/KNSoft/ClawSandbox/tree/17a64e8cadac2ca925a1a1305977de0a69b218db)。源树为 `abdbfa6d7d45428798945f43f1cb146940545f4d`；构建输入与该提交的 47 个受跟踪文件逐一相符。原方案 `Source/ClawSandbox.sln` 的 `Release|x64` 构建成功：MSBuild `17.14.60`、MSVC 工具集 `14.44.35207`、`WindowsKernelModeDriver10.0`，使用的头文件和内核库为 `10.0.26100.0`。

| 本次构建 | 用途 | SHA-256 |
|---|---|---|
| `ClawSandbox.sys` | AMD64 驱动，17,920 字节，版本 `1.0.0.0` | `ad2a4e27e63b9e4ed28292b9f9d5140b9b09c8ee2ebb2c1e1ce853dbe32f2704` |
| `ClawSandbox.dll` | CLI 与 GUI 共用的用户库 | `406cc56bd60067832150f1884a6d855879236db850782cae1bea9c44c2f1c39c` |
| `ClawSandbox.exe` | CLI | `b58d909834bf81eb8ab34fcf95b8b76a332c319aed10e44adc5f26095c51d4a5` |
| `Launcher.exe` | GUI | `210d430106306d2b40f6a5aa17df4cfcb1c6c21f8a3e9aa2fde8765823b1a47c` |

哈希用于识别当时送测的字节，不要求重新构建后的时间戳或哈希相同。[CLI](https://github.com/KNSoft/ClawSandbox/blob/17a64e8cadac2ca925a1a1305977de0a69b218db/Source/CLI/Main.c) 的 `install` 通过[用户库](https://github.com/KNSoft/ClawSandbox/blob/17a64e8cadac2ca925a1a1305977de0a69b218db/Source/UserDll/Main.c)配置服务，引用与 DLL 同目录的 SYS；`start` 才请求加载。服务的默认实例名是配置值，不是已经附加到卷的证据。

## Windows 实测

对照为正常启动的 Windows 11 Enterprise 26H2 x64 客体，OS build `10.0.26300.9457`，Secure Boot 开启。`ClawSandbox.exe status` 输出 `not installed` 并退出 `0`；独立执行 `Launcher.exe status` 也退出 `0`。检查前后 SCM 都报告没有该服务（`1060`）。

`SetupVerifyInfFileW` 对本次 `ClawSandbox.inf` 返回 FALSE，`GetLastError=0x800B0100`（`TRUST_E_NOSIGNATURE`）；同次检查系统 `disk.inf` 成功。`signtool verify /kp` 对 SYS 及明确指定配套 CAT 的检查均报 `No signature found`，退出 `1`；系统 FltMgr 的目录签名对照通过。**没有在 Windows 发起 `FilterLoad`**，因此这里没有驱动加载返回码，也没有带此过滤器的 I/O 结果。

从自有源码复核构建、签名和客体首错，见[复核步骤](../Tests/ClawSandbox/README.md)。
