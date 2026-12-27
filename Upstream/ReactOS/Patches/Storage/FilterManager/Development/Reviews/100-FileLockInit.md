# 第 100 层独立静审：调用方持有的文件锁

**通过，准接 099-DecodeParameters。** 2026-12-22，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `FileLockInit.patch` SHA-256：`679eb190705c8a2d81c567d576f7741bbdc0a4b01546cf2701c0878adafb8cc9`
- 099 前树：`0ce7c0ddcde58247093773d42967ba4a4a4f11ea`
- 100 后树：`d550254788added717837d794205498904bc2702`

**本次静核。** 完整 ReactOS 树号据主核。与 `fm101-lockchain-04bd` 原片逐字节一致（1,855 字节，两文件三块，+25/−0）。核 `fm96-rlout-197d` 双架构源码及清单，依 `fm101-kernel-63b5/Build.py` 顺序在内存叠加 097–099 再接本片。零偏移，完整 blob 核符，逆向逐字节复原。`Lib.c`：`80f76c6939b8` → `bc7891308daa`；`fltmgr.spec`：`6a13e2888d11` → `84ead8c72093`。

1. **公开接口。** WDK 22621/26100 与本树声明一致。`FltInitializeFileLock`、`FltUninitializeFileLock` 均为 `VOID FLTAPI(PFILE_LOCK)`。项目 `@203/204` 仅追加 `stdcall(ptr)`，无版本门或新增私名。静算 `0x502` 99→101 项，`0x600` 109→111 项；两架构 096 内核导入库均含所需 FsRtl 名。
2. **正常路径。** 本机 IDA 12616 与磁盘 `fltMgr.sys` AMD64 固定版 10.0.26100.9974 摘要一致。公开导出 RVA `0x4AE40/0x4AE70` 的反汇编、反编译均见原指针直传对应 FsRtl，初始化的完成、解锁回调均为 NULL。Flt 声明未标 IRQL 上限，本片按 FsRtl 限至 `APC_LEVEL`。本树 FsRtl 清零初始化，反初始化清理内部状态；外层存储及同步归调用方，不含分配、释放或锁请求处理接口。
3. **既有宿主。** `fm101-lockrun-8d24` 的 `commands.json`、`SHA256SUMS` SHA-256 分别为 `6fa3820295a7e26b133b46fd9d6cea5393b534fbfd3b0873978d3c3559bfa0f7`、`dac8b4b409c8b6f385451a8c4f9f5ee1c05cc95fefa34868f514956dd8043fc0`。33 项核符，八令及 `fm101-locklog-e9c3/run` 均退 0。096 上的 `fm100-filelock-469c` 独立片与本片第 17–35 行去首个 `+` 后，和两架构 `Body.inl`、正套源码逐字节相同（332 字节）。据 `Cases.c`，每架构 8 次调用（4+4）通过，核双槽、护栏、空回调及单次转发。IRQL、FsRtl 均为桩；旧 `spec` 不同，不计集成导出、内核或客体实测。

ReactOS `Lib.c`（Ged Murphy，gedmurphy@reactos.org）、`fltmgr.spec` 沿用 GPL，见 COPYING。保留既有署名；Kundows contributors 于 2026-12-22 添加文件锁封装及导出。
