# 第 077 层独立静审：实例 SDK 声明

**通过，准接 076。** 2026-12-21，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码及 SDK 目标版本声明。

- `InstanceSdk.patch` SHA-256：`d6108cf0d99397a1e04c613128c56b8507013f1f3c3adb935fdb4ba0a33ad15e`
- 076 前树：`04a96fd4d9b205e8686b50def27a81dc17993dc8`
- 077 后树：`33c3025a2a8bb6dbd168860b5d2f926552d2e386`

**本次静核。** 源自 `FilterManager-Completion/SourceUpdatesR4/InstanceSdkStrict/InstanceSdkStrictR4.patch`（070 独立选件）。`fltkernel.h`、`iotypes.h` 已由 075 纳入，剔除这两段后与本补丁逐字节相同。仅余三头四块（+16/−0），正向核对前后 blob，逆向复原原文；29,566 项整树按 076 → 077 → 076 重算吻合。

1. `fltuser.h` 与 075 的 `fltkernel.h` 均在引入共用头前定义 `FLT_MGR_WIN8`，条件为 `NTDDI_VERSION >= NTDDI_WIN8`。
2. `fltuserstructures.h` 的 `INSTANCE_AGGREGATE_STANDARD_INFORMATION` 与 WDK 26100/28000 布局相符。i386/AMD64 上，WS03 SP1 无此结构，Vista/7（含项目 `fltmc` 的 Win7 目标）为 36 字节；Win8 起为 40 字节，`ULONG SupportedFeatures` 相对结构起点在 MiniFilter +36、LegacyFilter +24。
3. `winnt_old.h` 影响共用的生成头 `winnt.h`。仅在 `_MSC_VER` 且为 C++ 时对 `ACTIVATION_CONTEXT_COMPATIBILITY_INFORMATION` 局部压制 C4200，随即恢复；保留 `Elements[]`、版本门及布局。

**旧 F2 记录。** 据原选件的 `InstanceSdkStrictR4.md`，478 格中，274 格编译成功、172 格为有效负控、32 格为 WDK 头内失败。该记录不计作 077 实编。

**签审边界。** 本次未编译、链接或运行。077 仅改头文件，未实现实例聚合信息类 3；不作运行时或产品验收结论。

Kundows contributors，2026-12-15，MIT 仅限独立新增内容。保留 ReactOS DDK（Amine Khaldi）及 XDK 模板（Amine Khaldi、Timo Kreuzer）的公有领域与免责通知。`winnt_old.h` 原声明由 Mark Jansen 在 ReactOS `ee7f479c57623dffcf92507380a16d7b0a51dbb5` 同步 Wine actctx `3.2-37c98396` 时引入，不据模板变更其许可。
