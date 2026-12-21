# 第 078 层独立静审：FltGetFileSystemType

**通过，准接 077。** 2026-12-21，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码及 SDK 声明。

- `FileSystemType.patch` SHA-256：`01f65c7825785f37c557be368eaa0ec9e5a6cb019953e9d8b2cccf2225ae16ad`
- 077 前树：`33c3025a2a8bb6dbd168860b5d2f926552d2e386`
- 078 后树：`0e8fc363e92e42486c0e98b6dad60b73db9476e9`
- 077 `layers.json` SHA-256：`072f74f0cc9b8045e36e183aeac08522060b97fbac76aa9286930951979539ad`

**本次静核。** 源自 `OutDir/FilterManager-Completion/FileSystemTypeR4/FileSystemTypeR4.patch`（SHA-256：`febc5fa5eb2dd69fc2dcdeb637acfbc5fd89ba207cb8d7c2aef529eca6626955`）。原选件仅适用 070。本件仅接 077：075 已补 `PKTRANSACTION` 声明，公头补丁块起点由 2430 移至 2442；除该行号及公头前后 blob 标识外，与原件逐字节相同。三文件四块（+40/−1）正向核对前后 blob，逆向逐字节复原；29,566 项整树按 077 → 078 → 077 重算吻合。

1. **声明与导出。** `fltkernel.h` 仅将 `FltGetFileSystemType` 的 SAL 上限由 `APC_LEVEL` 改为 `DISPATCH_LEVEL`，与 WDK 22621、26100 一致；R4 引用的 Learn 上限为 `APC_LEVEL`。`NTSTATUS FLTAPI (PVOID, PFLT_FILESYSTEM_TYPE)` 仍从 Vista 起声明，WS03 SP1 下隐藏。按 `fltmgr.spec` 静算，项目 `@189` 限 `0x600+`，`0x600` 为 94 → 95 项，`0x502` 仍为 91 项，原序号无冲突。
2. **对象与返回值。** 静核 Windows x64 `fltMgr.sys` 10.0.26100.9974（RVA `0x1D300`，非分页）：先置 `UNKNOWN`，实例取父卷、卷取自身，缓存为 `UNKNOWN` 也成功，Filter 返回 `STATUS_INVALID_PARAMETER`。Windows 先判实例位再判卷位；本件只读一次 `Base.Flags`，按实例、筛选器、卷三位掩码拒绝混合位或无类型位。空输出、空对象、实例缺卷也返回同一参数错误；有输出时先置 `UNKNOWN`。
3. **引用与寿命。** `Volume.c` 查询路径非分页，不加锁、不增减引用。`DiskLifecycle.c` 在非分页池分配实例和卷，实例持卷至末次释放，卷在发布前写定 `FLT_FSTYPE_FAT`，回收前等待卷引用耗尽。调用方须全程持有有效实例或卷引用，输出独立可写，高 IRQL 时常驻。`DRAINING` 期间仍可读缓存，成功不证明卷仍挂载。

**签审边界。** Native FAT 默认关闭。本次仅静审，未编译、链接或运行，未实测并发或高 IRQL。

ReactOS `Volume.c`（Ged Murphy）及 `fltmgr.spec` 沿用 GPL，见 ReactOS COPYING；DDK `fltkernel.h`（Amine Khaldi）属公有领域。Kundows contributors 于 2026-12-16 修改代码，2026-12-21 接入 077 基线。
