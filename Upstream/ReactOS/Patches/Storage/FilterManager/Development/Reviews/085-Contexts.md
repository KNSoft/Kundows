# 第 085 层独立静审：上下文索引与 FltGetContextsEx、FltReleaseContextsEx

**通过，准接 084。** 2026-12-22，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `Contexts.patch` SHA-256：`b19483a62185febf37fe43de3a90731765f7d4271a45d3e81d47e8145ca976c6`
- 084 前树：`a7a7f6788649d76d86cd95548ca7e563c3b0880a`
- 085 后树：`aa597a386184fac5ea6c595f414f45bf1f5c2c2c`

**本次静核。** 树号据主核。与批准输入逐字节一致（六文件 16 块，15,256 字节，+197/−57）。对照 083 源码和 084 增量，`RoutineAddress.c.in`、`fltmgr.spec` 的前置 blob 均接 084 后像。

1. **接口。** 四个 DDI 均最高 `APC_LEVEL`。保留 `FltGetContexts`、`FltReleaseContexts`（`@177/178`）及其他旧名号。Ex 公开声明限 `FLT_MGR_WIN8`，项目回移到 `0x600+`（`@192/193`），WS03 SP1 局部补指针类型和取址声明。按模块 DEF 取址，静算 `0x502` 仍 92 项，`0x600` 由 98 增至 100 项。`WindowsSymbols.md` 所列 `FltpGetContexts`、`FltpReleaseContexts` 为非导出符号，仅作名称对照。
2. **六槽索引。** 注册和分配独立使用单比特、低六位检查，不随 Win8 公开掩码扩到 Section。普通及预捕获路径均按自有行副本有界找槽，索引保留各类首行，全部成功才发布；无匹配槽则释放临时表并报 `STATUS_FLT_INVALID_CONTEXT_REGISTRATION`。未放宽原有分配和准入条件。
3. **查询与释放。** 旧查询只取低六位，固定六槽。Ex 查询遇 `0x7F` 外位先报 `STATUS_INVALID_PARAMETER`，不写表；合法掩码即使零槽或全未命中也成功。Ex 两端均按 `SIZE_T` 字节数向下取完整指针槽，最多七槽，残字节和超出部分不动。按位序逐槽先清再查，卷、实例、流及流句柄各自命中转交一份引用，非原子快照。流句柄依赖默认关闭的 Native FAT；文件、事务、节无来源。释放时每个非空槽（含保留槽）须各持一份引用，逐槽先释放再清零。末次释放可能同步清理，表须保持可写且回调不得重用；Ex 应按原长度配对。

**布局与宿主证据。** 复核主核见证的清单、命令、探针及夹具。头检查 24 格通过：候选头 WS03 SP1、Win7、Win8、Win10 NI 及 WDK 22621/26100 的 Win8 目标，各交叉 x86/x64 与 C/C++，核版本门、原型和六/七槽布局。双架构 Host3 通过，`Body.inl` 对应 `Context.c` 后像的查询、释放及辅助函数，以桩核掩码、长度边界、哨兵、调用顺序、引用和重复释放。`Cases.c` 双架构合计 **1,064,112** 仅为循环静算。未实测注册、分配或内核并发；本层新树产品未编译、链接或客测。

ReactOS `Context.c`（Ged Murphy）、`fltmgrint.h`、`fltmgr.spec` 沿用 GPL，见 ReactOS COPYING。ReactOS DDK `fltkernel.h`（Amine Khaldi）保留公有领域声明及免责条款。`InstanceContext.c`、`RoutineAddress.c.in` 保留 © 2026 Kundows contributors 及 MIT 全文。Kundows contributors 于 2026-12-21 修改索引、上下文接口及导出。
