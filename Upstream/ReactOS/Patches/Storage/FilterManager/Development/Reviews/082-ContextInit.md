# 第 082 层独立静审：FltAllocateContext

**通过，准接 081。** 2026-12-21，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码。

- `ContextInit.patch` SHA-256：`f491905ff96447ed43ade73222b13cdebff589984c940197047f42ca24cdc695`
- 081 前树：`a17dbc7916bd55be8fc77c96ad2a375773cfb9ae`
- 082 后树：`a2181f92604cd90d18dd59b5c2a9db984de07217`
- 081 `layers.json` SHA-256：`3917de6bb2d50aabbda05384dab15a70d5a19603d9a49cde4f1ef377065923d1`

**本次静核。** 与 `OutDir/FilterManager-Completion/SourceUpdatesR4/ContextInit/ContextInitR4.patch` 逐字节相同（1,073 字节）。原选件针对 070；本件仅接 081。仅 `drivers/filters/fltmgr/InstanceContext.c` 一块（+3/−3），正向核得 blob `5aeeec9793e706fe26dba074c4f54d5b335bcf0b` → `61dda15067d6b43e561ed32ac63000c6809bb9d4`，逆向逐字节复原；081 → 082 → 081 → 082 整树重算吻合（29,568 项）。

1. **清零合同。** 据 R4 所引 Microsoft Learn《FltAllocateContext》，Windows 11 起保证变长上下文清零，取决于运行系统，不取决于注册版本。此前系统及定长上下文无此保证。项目目标仍为 NT 5.2 SP1，Native FAT ON 主动采用该合同。仅删清零条件中的 `Filter->ContextTypes203 &&`：被动 2.00 新增清零；075 接入的 2.02 与 2.03 共用预捕获路径，前树已清零。掩码仍参与准入。
2. **分配与清理。** `@96` 限 `APC_LEVEL` 及以下、`NonPagedPool`。卷、实例、流、流句柄各至多一行，整表须合格。变长标记不计入长度；成功时 `RtlZeroMemory(Header + 1, Size)` 只清返回区的请求字节（1–65,535），卷节点也以该头收尾。定长仍按登记量分配，不清载荷。失败和引用路径不变；末次释放时先调已登记的清理回调，再还池、释放筛选器引用。
3. **默认 OFF。** 清零分支不参与编译。2.00 仅支持单一定长卷、实例或流分配；变长行可登记但分配返回 `STATUS_NOT_SUPPORTED`。2.02/2.03 拒绝非空上下文表指针，含仅 END。

**回归缺口。** 075 模拟池对 ON 2.00 变长载荷的 `A5` 预期仅适用于前树。建议 MSVC i386/AMD64、前后树、OFF/ON 复编完整 `InstanceContext.c`，配对五档 SDK 客户，核四类定长 37、变长 1/37/65,535 字节的初值、尾哨兵、拒绝边界及末释清理。本层未编译、链接或运行，R4 结果不计入 082。

`InstanceContext.c` 保留 © 2026 Kundows contributors 及 MIT 全文。Kundows contributors 于 2026-12-15 编写 ContextInitR4，2026-12-21 接入 081 基线。
