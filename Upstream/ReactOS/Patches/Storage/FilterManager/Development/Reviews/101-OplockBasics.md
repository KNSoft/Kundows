# 第 101 层独立静审：机会锁初始化、清理与查询

**通过，准接 100-FileLockInit。** 2026-12-22，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `OplockBasics.patch` SHA-256：`b35a4745808f9664d2f1d283245768906b3c6cb7ee17dc3711756d69a3823191`
- 100 前树：`d550254788added717837d794205498904bc2702`
- 101 后树：`e714cad17f724462311a2916af32d8f6de01fd6e`

**本次静核。** 完整 ReactOS 树号据主核。与 `fm101-lockchain-04bd` 原片逐字节一致（2,417 字节，两文件三块，+50/−0）。核 `fm96-rlout-197d` 双架构源码及清单，依 `fm101-kernel-63b5/Build.py` 顺序在内存叠加 097–100 再接本片。零偏移，完整 blob 核符，逆向逐字节复原。`Lib.c`：`bc7891308daa` → `42b205d37763`；`fltmgr.spec`：`84ead8c72093` → `15d5b4fc8636`。

1. **公开接口。** WDK 22621/26100 与本树均声明 `FltInitializeOplock`、`FltUninitializeOplock`、`FltCurrentBatchOplock`、`FltOplockIsFastIoPossible`，单参 `POPLOCK`，最高 `APC_LEVEL`。项目 `@205–208` 依次追加 `stdcall(ptr)`，无版本门或新增私名。静算 `0x502` 101→105 项，`0x600` 111→115 项。双架构 096 内核导入库均含所需 FsRtl、Ke 名。
2. **正常路径。** 本机 IDA 12616 与磁盘 `fltMgr.sys` AMD64 固定版 10.0.26100.9974 摘要一致。上述公开导出 RVA 依次为 `0x4C130/0x1C20/0x4C0F0/0x4C300`。反汇编、反编译均见原槽地址直传 FsRtl，仅反初始化按 `KeEnterCriticalRegion` → `FsRtlUninitializeOplock` → `KeLeaveCriticalRegion` 配对，两查询原样返回 `BOOLEAN`。虽标 `_Out_`，本树 FsRtl 初始化不写槽，调用方首次及复用前须置 NULL。空槽查询依次为假、真。临界区不代替并发互斥；不含申请、破锁或等待处理。
3. **既有宿主。** `fm101-lockrun-8d24` 的 `commands.json`、`SHA256SUMS` SHA-256 分别为 `6fa3820295a7e26b133b46fd9d6cea5393b534fbfd3b0873978d3c3559bfa0f7`、`dac8b4b409c8b6f385451a8c4f9f5ee1c05cc95fefa34868f514956dd8043fc0`。33 项核符，八令及 `fm101-locklog-e9c3/run` 均退 0。096 加旧文件锁片后的 `fm101-oplock-481a` 独立片与本片第 17–58 行去首个 `+` 后，和两架构 `Body.inl`、正套源码逐字节相同（757 字节）。据 `Cases.c`，每架构 120 次调用（12+12+48+48）通过，核两槽、外层深度 0–2、调用次序及非规范布尔值。IRQL、临界区、FsRtl 均为桩；旧 `spec` 不同，不计集成导出、内核或客体实测。

ReactOS `Lib.c`（Ged Murphy，gedmurphy@reactos.org）、`fltmgr.spec` 沿用 GPL，见 COPYING。保留既有署名；Kundows contributors 于 2026-12-22 添加机会锁封装及导出。
