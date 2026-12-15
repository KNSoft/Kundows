# ResourcePoolR2 独审

**通过，限 NT 5.2 SP1、MSVC x86 / AMD64 开发源码与 ABI。** `ResourcePoolR2.patch` 原件可接指定第 62 层；省略 Setup 或直接接 59 也可原样使用。三条路线互斥，前置候选须各自获准。

## 完整树实放

核 `SHA256SUMS`：ResourcePoolR2 `48afe1a2558bc378eeb02bb77aecd93bdddb982b7ef73be309e83024c0791584`（8/8），IntegratedManagementR2 `0307ae83c54c0773d9dd4b1f50dcf75b9b8d2d05a0ed4cc29d19de258fe0d291`（102/102）。S `bcfeceb2b8d2def8737bce9ffb3c7e93756b2589` 的 gitlink 命中 pin `4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6`。私有对象库、索引从 pin 逐层核到 59；18 + 010 聚合亦同树。按指定 SHA-256 依次实放 MultiContextsR2（60：`75c8845e0ae4dcc963eacdb610c8bc52055d9c20`）、ParseFileNameR2（61）、SetupDependenciesR2（62）。

```text
第 63 层（59 + MultiContexts + ParseFileName + SetupDependencies）
before_tree:  c8fbd31ad7776ee0fa9f929087249a5f2fee7fe8
after_tree:   831ea88bae67d7b0f24b9a419be82446e9eab71a
patch_sha256: 9a4455a5c80d6c38a1e7c163c3e38ae40a33f5a3038cd7560e4ecc285c03d854
inverse_tree: c8fbd31ad7776ee0fa9f929087249a5f2fee7fe8

后备：省略 Setup（59 + MultiContexts + ParseFileName）
before_tree:  fad230d327a00e18b0c78ecfe4652a33e1ff5fa3
after_tree:   43ed4bcd723e5aea683afbead588cef53ea21864
patch_sha256: 9a4455a5c80d6c38a1e7c163c3e38ae40a33f5a3038cd7560e4ecc285c03d854
inverse_tree: fad230d327a00e18b0c78ecfe4652a33e1ff5fa3

后备：直接接 59
before_tree:  a9771402d68c3ec3cb10eff3c4c5ef7cb35186a4
after_tree:   d7c437262a73b09f7295ace99e0be59ccf4268a4
patch_sha256: 9a4455a5c80d6c38a1e7c163c3e38ae40a33f5a3038cd7560e4ecc285c03d854
inverse_tree: a9771402d68c3ec3cb10eff3c4c5ef7cb35186a4

原交付收据：接 53
before_tree:  d0722da4d6a00851faff516a13f4b61ca2654031
after_tree:   81424dc9f95720ee910037d7b55cf2a0edcc6108
patch_sha256: 9a4455a5c80d6c38a1e7c163c3e38ae40a33f5a3038cd7560e4ecc285c03d854
inverse_tree: d0722da4d6a00851faff516a13f4b61ca2654031
```

四组 `git apply --cached --whitespace=error-all` 正、逆、再正、再逆均先 `--check`，`write-tree` 逐次命中，`diff-tree --check` 通过。仅 `Object.c` +125、`fltmgr.spec` +6。接 53 两次 full-index 净差与原件字节相同；合流仅 spec 的 index 和起行变化（38→43，直接接 59 为 42），无实质冲突。带、略 Setup 两后像仅 `dll/win32/setupapi/install.c` 不同。

## 语义与边界（行号按第 63 层）

- **资源。** WDK 10.0.19041.0 `fltKernel.h:5209–5233`、树头 `fltkernel.h:2156–2175` 与 Learn [FltAcquireResourceExclusive](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltacquireresourceexclusive)、[FltAcquireResourceShared](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltacquireresourceshared)、[FltReleaseResource](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltreleaseresource)：调用者初始化非分页 `ERESOURCE`，≤ APC 先禁普通内核 APC，再等待相应 Lite（TRUE）；Ex 返回 Win32 线程指针，NULL 也非失败。S/S、X/X、X/S 递归，X/S 保持 X；排队写者挡新读者，S→X 先放。持有线程每次先释锁再退一层，≤ DISPATCH。
- **释放上限。** [Ex 释放页](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nf-wdm-exreleaseresourceandleavecriticalregion) 标 APC，WDK `wdm.h:24991–25003` 和树 `xdk/exfuncs.h:1296–1303` 标 DISPATCH。核 `ex/resource.c:775–1026,1822–2017,2192–2290`、`internal/ke_x.h:77–123`、`ke/apc.c:36–60`，退出最外层且允许交付时，仅 PASSIVE 立即派送，较高 IRQL 置 pending、请求 APC。此判断限该内核。
- **池。** 按 [FltAllocatePoolAlignedWithTag](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltallocatepoolalignedwithtag) / [FltFreePoolAlignedWithTag](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltfreepoolalignedwithtag) Remarks 和 `ARM3/expool.c:416–436`，仅 `NonPagedPool` / `PagedPool` 及两种 CacheAligned（0/1/4/5），原类型、原 tag 传 Ex；拒 Nx、session、must-succeed 和附加标志。非分页分配、释放 ≤ DISPATCH，分页均 ≤ APC。两套头的分配 SAL 仅对 Nx 放开 DISPATCH（WDK 2574，树 1038），本目标依 Remarks。分页前缀也可换出，读头后检查不能保护违规释放。
- **对齐、大小。** FastFAT `fsctrl.c:1086` → `iomgr/device.c:170,1064–1089` → frame DO，取 `Volume.c:77` 同一低位掩码，非扇区大小。`A=max(mask+1,8/16,可选 KeGetRecommendedSharedDataAlignment())`，各项为 ≤4096 的二次幂。`ULONG_PTR` 向上对齐，16/24 B 前缀自然对齐，填充 ≤ A−1。零长按 1；先减法限载荷 + 前缀 + A−1 ≤ `0xfffff000`，x64 也保守限长。Ex 失败、坏掩码、零 tag、ARM3 保留 `' GIB'` 或 `PROTECTED_POOL` 位返回 NULL（`expool.c:1920–1928,1966–2059,2596–2611,2684–2695`）。
- **寿命。** 调用者保证同一有效实例；`DiskLifecycle.c:123–140,443–477,1153–1173,1224–1225,1308–1312` 非分页实例持卷 rundown，非分页卷引用 frame DO。观察到实例或卷 draining 拒新分配，检查不串行化拆卷。前缀的实例指针仅作身份比较，不增减引用；同实例、原指针、同 tag 释放一次，归还原基址，不追卷。实例或 tag 不符时不释放（DBG 断言）；失效指针、重复释放不在契约内。

## 编链与同源验证

- MSVC 19.52.37029、`NTDDI_WS03SP1`，接 53、直接接 59、正式候选各实编双架构 × Native OFF/ON × DBG 0/1 前后完整 `Object.c`。旧 17 个 Flt 定义保留。WDK / 同树头无强转探针均匹配：按上列三锁、分配、释放顺序，`VOID/VOID/VOID/PVOID/VOID FLTAPI`，x86 `_名@4/4/4/16/12`，AMD64 原名；`SIZE_T` 随指针宽，`POOL_TYPE`、`ULONG` 为 4 B。
- 同树 `spec2def --ms`、MASM、LINK：仅增本树 @181–185，旧名号保留。按 `0x502 / 0x600`（S 用后者），正式及略 Setup 为 **84→89 / 87→92**，直接接 59 为 **83→88 / 86→91**，DBG 同。两套探针对前库恰缺五名，后库及 WDK 库均按名导入五项。另抽五函数做无入口 PE，`.text` 和重定位与三组完整对象一致；实链同树 `ntoskrnl.spec:72,82–83,90,139,599` 生成库（x86 Ex 释放 FASTCALL），x86 另链 `hal.spec:76` 的 `KeGetCurrentIrql`，AMD64 内联读 CR8。
- 七个生成头、`Added.inc` / `Pairs.inc` 摘要和原收据符号、重定位、ABI、桌面结果吻合；COFF 含私有绝对路径，整件散列未复现。接 53 与正式候选每架构 12 组递归/APC、四组双线程、3,511 次配对、741/743 次拒绝、4 次注入及极限请求模拟失败均通过。另抽取原 Lite 获取、所有者查找和释放函数做三逻辑线程交接，验证排队写者、递归和特殊 APC 禁用状态保留；双实例同时持不同池、跨合法 IRQL 归还、引用配平通过。

**限制：** Native 默认 OFF，无默认卷源；ON 限同树同开关内核、导入库、私有头及 FltMgr 的受支持 FastFAT 路径。等待、唤醒、池、设备和 IRQL 为桌面模拟；结论不覆盖真实内核调度、换页、拆卷竞争或整机运行。
