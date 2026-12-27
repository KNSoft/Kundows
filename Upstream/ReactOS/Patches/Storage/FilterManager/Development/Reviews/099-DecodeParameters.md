# 第 099 层独立静审：回调数据参数解码

**通过，准接 098-GenericWorkItem。** 2026-12-22，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `DecodeParameters.patch` SHA-256：`fbd34ba4e62b8fc46b656806e3693084715c3cd4db84745941626b8bac61f3d1`
- 098 前树：`fb427eb26e6c1a56268b0115efeac90d400598bd`
- 099 后树：`0ce7c0ddcde58247093773d42967ba4a4a4f11ea`

**本次静核。** 完整 ReactOS 树号据主核。与 `fm99-decode-2ec1` 原片逐字节一致（两文件三块，7,984 字节，+177/−0）。核 `fm96-rlout-197d` 清单及双架构源码，依次内存套 097、`fm98-generic2-38d2` 的 `GenericWorkItem.patch` 和本片。三片 SHA-256、各前后 blob 均吻合，零偏移，逆序逐字节复原。

1. **接口。** 对照 WDK 22621/26100 和本机 IDA 12616：Windows AMD64 `fltMgr.sys` 10.0.26100.9974 的 `FltDecodeParameters` 为 `@62`、RVA `0xF020`，初始化时建偏移表；项目 `@202` 无版本门，按字段取址。静算 `0x502` 98→99 名，`0x600` 108→109 名。
2. **普通请求。** 要求有效回调数据和 IOPB。17 个普通主码按需返回 MDL、缓冲区、长度的字段地址及访问方向；字段值为空仍给地址，缺字段才给 NULL。读请求需写权限，写请求需读权限；目录查询和通知共用槽。
3. **控制请求。** FSCTL 仅接次码 0/4，与两类 IOCTL 共用输出长度。Fast I/O 优先，取输出缓冲区；缓冲方式取系统缓冲区，两者均无 MDL 槽。直接方式和 Neither 均给输出 MDL 槽，IN/OUT 分别读/写，其余控制方式为修改。不支持的主码或 FSCTL 次码报 `STATUS_INVALID_PARAMETER`，不写输出。未锁页或开放活动操作表。

**主核已验，本次复核。** `fm99-drun-ac90` 清单、命令及输出吻合。两架构 `Body.inl` 与补后 `Misc.c` 摘体、`Layout.inl` 与 096 头文件切片逐字节一致。桌面桩用 `NTDDI_WIN11_GE`，遍历主次码、六组标志、四种方法、两种填充值和 16 种输出组合；每架构 50,331,648 次，成功 3,737,088 次，预期无效 46,594,560 次，退出零。仅宿主摘体，未集成 spec，无产品编链或客测结论。

ReactOS `Misc.c` 保留 Ged Murphy 署名，与 `fltmgr.spec` 沿用 GPL，见 COPYING。Kundows contributors 于 2026-12-22 新增参数解码及导出。
