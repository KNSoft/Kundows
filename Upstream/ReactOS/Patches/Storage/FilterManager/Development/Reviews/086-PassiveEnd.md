# 第 086 层独立静审：2.02/2.03 被动 END 注册

**通过，准接 085。** 2026-12-22，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `PassiveEnd.patch` SHA-256：`0431a890676d0130d79bbe9b52ecfc65cabf3908627c7970197ae9c31f9f3aa7`
- 085 前树：`aa597a386184fac5ea6c595f414f45bf1f5c2c2c`
- 086 后树：`c99eb0824c1baaa9e528bb63224e657cd0a8adad`

**补丁核对。** 在 083 源码子集上依次套用 `VolumeDevice.patch`、`Contexts.patch` 和本件，逐块核对前后 blob，逆向逐字节还原。树号据批准输入，未重算整树。本件两文件 6 块（5,931 字节，+26/−32）。与宿主所用 083 版补丁相比，仅 `InstanceContext.c` 的前后 blob 号和块起点（112 → 113）不同，该块只改注释。

1. **操作表。** `FltpCaptureRegistration` 让 2.02/2.03 与 2.00 共用判定。调用方须提供有效记录；对非空操作表只读一次首行 `MajorFunction`。首行为 `IRP_MJ_OPERATION_END`（`0x80`）与空表指针同样归为 `NULL`，后续不再访问该表。任一非 END 首码（含仅有后回调的 SET）均在捕获上下文行、分配过滤器、读配置及发布前返回 `STATUS_NOT_SUPPORTED`。
2. **版本与上下文。** 2.00/2.02/2.03 的精确长度依次为 i386 48/56/60、AMD64 88/104/112 字节；只允许服务停止保护位。扩展版三个名称回调及各自的两槽或三槽尾部均须为空。Native FAT 默认关闭，扩展版拒绝非空上下文表指针；开启后至多复制卷、实例、流、流句柄各一行，空表归零。2.00 沿用原上下文路径。

**证据边界。** 静核 `Cases.c`、四份 `Body.inl`、清单、命令和外录。主核见证 083 加原补丁（SHA-256：`1d55c12f6ce435cad17dd2abedefdd45ec08aa015c393ab89c41a4bd6cc1142a`）的宿主摘体测试：i386/AMD64 × Native FAT 关/开，四格各 400,000 次，共 1,600,000 次，退出码均为 0。用例分别穷举长度和版本，覆盖 255 个非 END 首码、四种回调组合、上下文和保护页边界。`Filter.c` 摘体 6,072 字节与本层一致；`Context.c` 摘体用旧 `FLT_ALL_CONTEXTS`，085 起改用 `FLTP_CONTEXT_SLOT_MASK`，本目标均为 `0x3F`。本次未重跑，本层产品未编译、链接或客测。

ReactOS `Filter.c`（Ged Murphy）沿用 GPL，见 ReactOS COPYING。`InstanceContext.c` 保留 © 2026 Kundows contributors 及 MIT 全文。Kundows contributors 于 2026-12-15 加入被动 2.03/2.02 注册，2026-12-21 加入扩展版 END-only 支持。
