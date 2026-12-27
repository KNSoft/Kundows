# 第 097 层独立静审：原生文件上下文支持查询

**通过，准接 096-Requestor。** 2026-12-22，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `NativeFileSupport.patch` SHA-256：`0a94c8ab4bc18a52fc271670bb28aded0097933b7b801ace162cb97578096969`
- 096 前树：`73b78575bfbde63a2fc2c5025f3d4bc768230992`
- 097 后树：`244a5a68a382bea81a7a6d4ddbdb91b7dae9293e`

**本次静核。** 完整 ReactOS 树号据主核。与 `fm96-nativefile-6493` 原片逐字节一致（两文件两块，2,711 字节，+43/−0）。核 `fm96-rlout-197d` 清单及双架构源码，内存正套零偏移，前后 blob 吻合，逆向逐字节复原。

1. **接口。** 对照 WDK 22621/26100 及本机 IDA 12616：Windows AMD64 `fltMgr.sys` 10.0.26100.9974 的 `FltSupportsFileContexts` 为 `@257`、RVA `0x19140`；项目 `@198` 无版本门，最高 `APC_LEVEL`。Windows 另对空 `FileObject` 返回假，本片按 `_In_` 要求有效对象。
2. **判定。** 同 `FsRtlSupportsPerFileContexts`：`FsContext` 为空或头版本低于 V1 即假；否则只看 `FileContextSupportPointer` 非空，不读槽值，不看流标志。项目 SP1 的 `FsRtlSetupAdvancedHeader` 置 V0；局部重列 V1 字段，i386 推锁复用 V0 尾填充，槽指针偏移分别为 `0x38/0x50`。
3. **边界。** 只问文件系统原生能力。未引入 Ex 模拟、文件上下文分配或存取删除。

**主核已验，本次复核。** 核清单、记录及产物。`fm97-filerun-3a66` 两份摘体与源码一致，模拟头每架构 4,610 次查询、3,072 次槽字段求值，退出零。`fm97-krun-584c` 两架构 Vista 头布局探针及 SP1 DBG、`0x600` 导出集、原生 FAT 关/开四份 SYS 编链通过。逐份核 PE：105 名、198 槽，旧序号和导入集与 096 一致，取址表与导出相符，表内 210 处重定位齐全。无客测结论。

`InstanceContext.c` 保留 © 2026 Kundows contributors，MIT；ReactOS `fltmgr.spec` 沿用 GPL，见 COPYING。Kundows contributors 于 2026-12-22 新增原生文件上下文查询及导出。
