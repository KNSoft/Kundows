# 第 112 层独立静审：文件锁分配与释放

**通过，准接 111-DirectoryResult。** 2026-12-28，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。仅支持完成回调为空的分配路径。

- `FileLockPool.patch` SHA-256：`ab4846ae1cf133e1ce5eeedc3b5e97483f7250a8090a9e8b27fb062624cf3962`
- 111 前树：`b10dbfb75e4007693073a84c11eb262430528d8d`
- 112 后树：`926c58d6021117d6e6b44124af7b2e85177e2744`

**静核。** 完整树号据主核。与 `fm112-fpool-260a` 原片逐字节一致（2,347 字节，2 文件 3 块，+34/−0）。核 `fm102-rlout-b6a9` 双架构源码、清单及 102 包记录；104 缺的 16 份语言资源取自 `fm73-msg-54ad`。采用 `fm108-fsd3-59c8`、`fm114-layers-A1c6` 的 109、`fm114-layers-B837` 的 110 和 `fm111-dir2-1c4a` 的 111，在内存顺套 103–112 涉及的 36 个文件、154 块。零偏移，各层前后 blob 均符，逆套逐字节复原。

1. **`drivers/filters/fltmgr/Lib.c`**（`42b205d37763` → `7206b37204d3`）。第 175–202 行与新 109 `fltkernel.h:2199–2211` 及 WDK 22621/26100 声明相符。两入口均为 `FLTAPI`，最高 `APC_LEVEL`，有 `PAGED_CODE()`。分配结果须检查。非空完成回调直接返回 NULL，不取池；否则原样返回 `FsRtlAllocateFileLock(NULL, UnlockRoutine)` 的结果，包括分配失败的 NULL。只将成功取得的有效指针交给 `FltFreeFileLock` 一次，直传 `FsRtlFreeFileLock`。调用方自备存储仍用 @203/204 初始化、反初始化。
2. **`drivers/filters/fltmgr/fltmgr.spec`**（`65e507f0ec9d` → `abd2add8bf7c`）。保留 @212/213 的 `0x600+` 门槛，追加 `214 stdcall FltAllocateFileLock(ptr ptr)`、`215 stdcall FltFreeFileLock(ptr)`，均无版本门。名称及显式序号无重复，静算 `0x502` 108→110 项、`0x600` 120→122 项。102 双架构 `libntoskrnl.lib` 均含所需 FsRtl 导入名。未增加 `FltProcessFileLock` 导出。

**Windows 对照。** 静读本机 AMD64 `fltMgr.sys` 10.0.26100.9974（SHA-256 `5afe3647c4903af4f5d49cad57ee89bb136ab8f44d10db81fa95f85600e85dd8`）的导出、分支和导入调用。`FltAllocateFileLock`（#17，RVA `0x6CDC0`）完成回调为空时直调 FsRtl；非空时另取分页 lookaside 存储，成功后把内部完成例程及原解锁回调传给 `FsRtlInitializeFileLock`，在 `+0x60` 保存原完成回调。`FltFreeFileLock`（#96，RVA `0x6CB10`）按首字段是否为该内部例程分流：匹配时先反初始化再归还专用存储，其余交 `FsRtlFreeFileLock`。本片未实现该完成适配。

**固定的 FsRtl 源码。** 单独核 `I:\kw96s31\src\ntoskrnl\fsrtl\filelock.c`（48,269 字节，SHA-256 `2f96a099255f4ce06b0cadc6a6d9f9a2975cb687666d974cdd5ac7086f975173`）。

- 第 1266–1276、1322–1351 行：从分页 lookaside 取锁，成功才清零并初始化；释放先反初始化再归还。`UnlockRoutine` 原样传入并保存。通读本文件，单次解锁、全部解锁、按键解锁和反初始化均未调用它，不能据此承诺解锁通知。
- Flt 完成回调接收 `PFLT_CALLBACK_DATA`，FsRtl 完成例程为 `NTAPI`，接收 `PIRP`。第 204–245、991–1016 行可见取消和解锁重试传 NULL 上下文。单次解锁按范围取待决 IRP，遇同代请求重新入队后退出。支持非空完成回调还需按 IRP 保留原回调数据和上下文，不能强转函数指针。
- 第 1283–1315 行：存在私有状态时先释放共享区间、删除范围表项，再从取消安全队列逐个取 IRP，以 `FsRtlProcessFileLock(FileLock, Irp, NULL)` 重试，最后释放私有块并清空 `LockInformation`。此处没有同代退出检查；重试可重新建项或入队，循环后没有再次清表。不能保证带待决请求释放时全部取消、完成或无残留。使用范围限调用方已同步并排空请求的锁。

**既有 Host 实录。** 核 `fm112-run-a420` 清单 17/17、36 项输入与 20 项工具和库摘要，四条命令前后记录相符。`fm112-log-a420/host` 的入口、参数和工作目录与内录一致，外录退出 0、双流空。既有桌面 MSVC 每架构各构建、运行一次，均退出 0；构建仅 stdout 为 `Cases.c\r\n`，运行双流空。OBJ/PE 机器码分别为 i386 `0x014C`、AMD64 `0x8664`。

**投影与摘体。** `fm112-host2-d392/Host.py` 复用 `fm109-host-cdde`，解析 10 片 47 节，实际仅套 105 的 spec、109 的 spec 和公头、112 的两文件，共 3 路径 5 节 7 块。原录列新 108 和旧 `fm111-dir-16b3`，明确排除旧 111 唯一的 `InstanceContext.c`。新 111 `DirectoryResult.patch`（SHA-256 `ea158741abb75d038b01f06e07184ff3b755119e6e11b10e7a68327ce440a141`）同样只改该文件，五块内容相同，前后 blob 不同。新 109、110 与原录对应补丁逐字节相同，110 只改 CLI。重算 102、105、109、112 三文件投影均符；新 110 和 111 的投影保持 109 值。

两份实际构建输入 `Cases.c` 均与 `fm112-cases-47be` 原件一致。按其第 45–50 行从新链源码和单独固定的内核源码重取 13 段，逐段核对范围、字节数、摘要及六个函数位置。两份 `Body.inl` 均逐字节相同（291 行，8,484 字节），含两个 Flt 封装和 FsRtl 初始化、反初始化、分配及释放的真实函数体。spec 仅作静核。

**覆盖边界。** 每架构串行模拟 PASSIVE、APC 两级，共 16 次分配（成功 8、耗尽 4、拒绝 4）和 8 次释放（无私有状态 6、空私有状态 2）。核双槽、护栏、复用、回调指针和归还顺序。IRQL、lookaside、表和队列操作用桩；实际调用回调、删除非空表项或重试 IRP 会令测试失败。未覆盖非空表清理、待决 IRP、取消、并发或异常。仅复用同一摘体的既有宿主结果。Host 未跑整树；本次仅静核，无产品编链、内核运行或客测结论。

- `fm112-run-a420/SHA256SUMS`：`545b2ef0e6d791841386b6c61c6f1bb8729287e073e2a84192c78b302104bf49`
- `commands.json`：`52019f417c03dc193ac83aef3db3c5cb2b6985dea25c83be965dc25a61d12644`
- `fm112-host2-d392/Host.py`：`aa2465574a3eeccec04efa05086885d55f640e3b261ab0193e079d21816c50de`
- `Cases.c`：`00b70885f52f42aee098b80aa249a8063203b6503beb14b8826f253ff902de26`
- 112 三文件投影：`3f19792db06f36f4cd371e4057179550da5f7b95949967fe2de3a0c9ac6f7066`
- `Body.inl`：`acd43d92066abf61844f8faed9be12fb85339892287c0f48218d20244fc02c99`

ReactOS FltMgr `Lib.c`（Ged Murphy，gedmurphy@reactos.org）、`fltmgr.spec` 及核对用 `filelock.c`（Alex Ionescu，alex.ionescu@reactos.org）沿用 GPL，见顶层 COPYING。保留历次修改通知。文件锁分配、释放及导出：Kundows contributors，2026-12-22。宿主摘体保留 ReactOS DDK 公有领域声明及 Amine Khaldi、Timo Kreuzer 署名；`Cases.c` © 2026 Kundows contributors，MIT。
