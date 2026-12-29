# Windows Filter Manager：一次文件 I/O 怎样经过各层实例

一次打开可能经过多个 minifilter。FltMgr 在卷的设备栈上接到请求，按实例高度从高到低调用操作前回调（pre）。若各层都放行，它把请求交给下层。完成时，FltMgr 逆序调用先前约定的操作后回调（post）。**每层 post 看到本层进入时的参数，以及从下层传回的当前结果**。

本文讨论 Windows 的普通 IRP 路径。注册与查询详见 [KernelReference.md](KernelReference.md)，Kundows 的实现和限制见 [FastFatIo.md](FastFatIo.md)。

## 怎样复核证据

* **公开约定**：依据 WDK `10.0.26100.0` 的 `km/fltKernel.h` 和下列 Microsoft Learn 链接。样例仅说明客户端怎样调用，推断另行标明。
* **静态样本**：Windows 11 Enterprise `26300.9974` 的 AMD64 `fltMgr.sys`，PE 固定版本 `10.0.26100.9974`。先按[映像清单](KernelReference.md#which-binaries)核 SHA-256 和 CodeView。下文 RVA 均为该驱动内的十六进制相对地址，`#` 后为十进制导出序号。
* **符号文件**：`fltMgr.pdb`（SHA-256 `2a906f8291210a2c19a055b484ede7dbd508ec9f7fbb2b75dc9f0232445535db`）与 PE 的 CodeView 记录给出同一 GUID `3155AEBA-9797-B598-0D52-4AB5CF3FA01E`。本件用 PE 的 RSDS Age 对照 PDB 的 DBI 流 Age，两者均为 `1`；PDB 信息流中的 Age 是独立字段，值为 `4`。
* **导出与内部符号**：用 `dumpbin /exports` 查可导入的名字，用 `/imports` 查内核依赖。将公开 PDB 的 `S_PUB32` 记录中的节号和节内偏移换算为 RVA，已核实下文 `FltpPassThroughInternal`、`FltpProcessIoCompletion`、`FltpPerformPreCallbacksWorker`、`FltpPerformPostCallbacksWorker`、`FltpGetFileNameInformation` 和 `FltpGetNormalizedFileName` 的名称与位置。这些内部符号仅供定位；行为须沿分支对照磁盘指令、交叉引用和反编译数据流。
* **复核范围**：`WindowsReference/REPORT.md` 与 `Changes.zip`（SHA-256 `ecef9cc8aa9819caa7f08e6476073505e7617f7def53b4e52a0d7473a1c3a1c3`，按 `series` 查各篇说明）是库外开发记录。复查静态结论需另备匹配的 PE 和 PDB。下文 FAT16 实测与 KD 模块核对来自两次独立客体观察，均未直接观测本版的内部执行路径。

## 实例怎样收到 IRP

1. **注册**：驱动在 `DriverEntry` 交给 `FltRegisterFilter`（`73700`）一份 `FLT_REGISTRATION`。操作表按主功能码列出 pre、post 和跳过条件，以 `IRP_MJ_OPERATION_END` 结束。静态可见注册发布点 `74351–7435F`，以及操作表遍历 `5A85E`、按主码取回调 `1C420–1C4C9`。
2. **开始与附加**：`FltStartFiltering`（`50D30`）经 `FltpDoVolumeNotificationForNewFilter`（`50D70`）检查已有卷；新卷另有通知。一次自动或手动附加成功，才建立过滤器在该卷上的一个实例。`InstanceSetupCallback` 可用 `STATUS_FLT_DO_NOT_ATTACH` 拒绝这次附加。驱动在 Start 返回前就要能接回调；成功启动的过滤器仍可能有零个实例。
3. **分派**：同一 [frame][frames] 中，FltMgr 按卷、主码和跳过条件选出参与的实例。在 `B2FE–B354`、`6F145–6F1AD` 可见读写的分页、缓存筛选；读写专用条件不适用于所有主码。

**静态**：从 `FltpPassThroughInternal`（`AD40`）看分派入口，沿 `FltpMoveIrpToCallbackData`（`EC60`）核对 IRP 与当前 `IO_STACK_LOCATION` 怎样填入 CBD 和 IOPB。调用每层时，FltMgr 还会单独传入 `FltObjects`：

| 回调看到什么 | 来自哪里、怎样使用 |
|---|---|
| [FLT_CALLBACK_DATA][cbd]（CBD） | `EC74/EC7E/ECC0/ECC8` 可核 `IoStatus.Status`、指针宽的 `Information`、发起线程 `Thread` 和 `RequestorMode`。pre 读到的是当时的状态。 |
| [FLT_IO_PARAMETER_BLOCK][iopb]（IOPB） | `Data->Iopb` 指向当前参数。`IrpFlags` 来自 IRP；主次码、`OperationFlags` 来自栈位置。按主码解释 `Parameters`：CREATE 有选项、共享和访问上下文，SET_INFORMATION 有类别、长度和 `InfoBuffer`。 |
| `FLT_RELATED_OBJECTS` | 给出本层的过滤器、卷、实例和文件对象（FO）等关联对象。下行时还要按当前目标填写 IOPB 的 `TargetInstance` 和 `TargetFileObject`，见 `B3C5–B3E3`。 |

**请求者**：`FltGetRequestorProcess`（`106F0`）在 IRP 分支调用 [`IoGetRequestorProcess`][request]，进程归属要考虑请求线程的附着状态。`FltGetRequestorProcessId`（`106A0`）对取得的进程取 PID。取不到时分别为 `NULL`、`0`。`10713` 取当前进程属于非 IRP 分支；不能在 IRP 查找失败时填入工作线程的 PID。

## 谁继续请求，谁收到完成

`FltpPerformPreCallbacksWorker`（`B190`）逐层调用 pre，`FltpHandlePreCallbackReturnStatus`（`D8D0`）解释其决定。下表是[公开 pre 约定][pre]，返回值省去 `FLT_PREOP_` 前缀。

| 决定 | 后续动作 |
|---|---|
| `SUCCESS_NO_CALLBACK` | 继续向下，本层不收 post。 |
| `SUCCESS_WITH_CALLBACK` | 继续向下，记下本层 post 和可空的 `CompletionContext`。 |
| `SYNCHRONIZE` | 同样可以传完成上下文。对适用的 IRP，FltMgr 承诺在调用 pre 的线程上下文中、至多 `APC_LEVEL` 执行本层 post。 |
| `COMPLETE` | pre 填好终态 `Data->IoStatus`，停止下行，跳过本层 post；此前要求 post 的上层仍要收到结果。 |
| `PENDING` | 暂停这笔 IRP 的下行。即使只登记了 pre，调用方也可能稍后才作决定。Fast I/O 不能这样挂起。 |

WITH 和 SYNCHRONIZE 都要求已登记 post。若某层只登记 post，FltMgr 下行经过该层时也要记下它，回调时 `CompletionContext` 为 `NULL`。

**挂起后交还**：持有者对原 CBD 调用一次 [`FltCompletePendedPreOperation`][pendpre]（`#49/D1A0`）。`FltpInternalCompletePendedPreOperation`（`D3E0`）从暂停处继续。可交回两种 `SUCCESS_*`（至多 `APC_LEVEL`）或 `COMPLETE`（至多 `DISPATCH_LEVEL`）；其中只有 WITH 可带本层完成上下文。不能通过这个接口补交 `SYNCHRONIZE` 或再次交回 `PENDING`。

**下发和完成**：两层都要 post 且一路放行时，次序为 **高 pre → 低 pre → 下层 I/O → 低 post → 高 post**。下层派发可返回 `STATUS_PENDING`，终态要从完成路径取得。此时 IRP 已经下发，和 pre 暂扣请求分属两个阶段。静态可从 `FltpProcessIoCompletion`（`6500`）追到 `FltpPerformPostCallbacksWorker`（`6800`），后者在 `6CFF` 调用 post。

[普通 post][post] 可在别的线程、最高 `DISPATCH_LEVEL` 执行。返回 `FLT_POSTOP_FINISHED_PROCESSING` 后继续向上；允许保留的 IRP 可返回 `FLT_POSTOP_MORE_PROCESSING_REQUIRED`，再用 [`FltCompletePendedPostOperation`][pendpost]（`#48/12740`）恢复。拆卸时若收到 `FLTFL_POST_OPERATION_DRAINING`，拿到的是副本，只清理本层状态并返回 FINISHED，不能把它当下层完成通知。

**同步有两层含义**：`FltIsOperationSynchronous`（`165B0`）对 IRP 转交 `IoIsOperationSynchronous`，非 IRP 返回真。它回答操作的同步属性。即使打开了同步 FO，也不能据此断言下层内联完成或本层已要求同步 post。

* FltMgr 已同步普通 CREATE，非排空的 post-create 在发起线程、`PASSIVE_LEVEL` 执行。要接收它用 WITH；[同步说明][sync]也明确提醒异步读写不要请求 SYNCHRONIZE。`6B22–6B37` 对失败和 `STATUS_REPARSE`（`0x104`）另有判断，收到 post 不保证打开成功。
* SET_INFORMATION 等可由 pre 直接要求同步。静态可沿 `BE86` 的下层栈复制、`13100` 的完成分支、`BEE0/C1A0` 的等待、`BF25` 的原线程 post 和 `BF3C`、`6298–62CD` 的清位及恢复检查。**推断**：若上层已获此保证，下层挂起后由另一线程交回，也要为上层保留回到原线程的途径。

## 每层留下什么

**公开约定与静态对照**：允许改参的 pre 修改 IOPB 后须调用 [`FltSetCallbackDataDirty`][dirty]；只改 `IoStatus` 不需要。`B7C1–B823`、`1330D–133BB` 处理 Dirty 和目标更新。`6AC8–6AF1`、`6B64–6B8C` 在 post 取回该层进入时的参数和关联对象。下层传来的完成状态仍随 CBD 向上走，不随 IOPB 一起回退。

**推断示例**：一次 SET_INFORMATION 到达高层时，目标 FO 和 `InfoBuffer` 是 A、P。若高层合法改为 B、Q 并标脏，下层 pre 和 post 看见 B、Q，高层 post 仍看见 A、P。快照中的指针只保留地址；若在 P 指向的改名缓冲内原地改字节，恢复 P 不能恢复旧名。需要旧名的过滤器须另存内容。

`CompletionContext` 只连接**本次操作、本实例**的 pre 与 post。CBD 的 `FilterContext[4]` 与排队字段共用存储，只在本过滤器处理或合法挂起期间使用。交还后不能再用 CBD 地址识别这一轮，也不能靠这四个槽跨层保存数据。要在多次 I/O 间保留状态，应按对象选择上下文。

## 同一文件的两次打开，何时撤掉上下文

**公开约定**：对同一实例，`STREAMHANDLE` 跟随一次打开的 FO。复制句柄仍指向同一个 FO；重新打开同一数据流可得到另一个 FO。`STREAM` 跟随流，可以跨这两个 FO；`FILE` 跟随文件，可以跨流。能否设置各类上下文取决于文件系统支持。

**静态**：`FltSupportsStreamContexts` 与 `FltSupportsStreamHandleContexts` [共用入口](../Development/Reviews/108-StreamSupport.md) `12C30`，两个关联的寿命仍然不同。查找流控制结构可从公开 PDB 符号 `FltpGetStreamListCtrl`（`8B90`）入手。

| 时点 | 对这次打开的意义 |
|---|---|
| [`IRP_MJ_CLEANUP`][cleanup]（`0x12`） | 该 FO 的最后一个句柄已关，仍可有内核引用。这里不能假定 FltMgr 已自动摘除 STREAMHANDLE 或该流已消失。 |
| [`IRP_MJ_CLOSE`][close]（`0x02`） | 最后一个 FO 引用消失，文件对象进入最终关闭。若要在关闭时取得流句柄上下文，应在 pre-close 查询，不能等到 post-close。 |
| 流拆除 | 文件系统通过 [`FsRtlTeardownPerStreamContexts`][fsrtl] 清理流头上的每流关联，调用登记的释放例程。多个 FO 可共用流头，不能由某一个 FO 的 CLOSE 确定此时点。 |

**静态，普通仅 pre 的 CLEANUP/CLOSE**：CBD `Flags=1`（IRP），沿用原线程、模式和 `IoStatus`；IOPB 传 IRP 标志、栈标志、主次码，参数区为零。交给 pre 的 `CompletionContext` 初值为 `NULL`。按 [pre 约定][pre]，两种操作都可以 PENDING，也可用成功状态 COMPLETE；过滤器不得使它们失败。

**CLOSE 的清理位置**：正常路径在本帧 pre 结束、向下发送前检查清理（`BB15/BC49`）；提前 COMPLETE（`BC13`）和挂起后交还（`D703/D8A8`）也有相应路径。沿下列内部符号可查同一 FO 上各实例的流句柄关联怎样被摘除：

`FltpCleanupStreamListCtrlForFileObjectCloseWithStreamListCtrl`（`13550`） → `FltpRemoveAllStreamHandleContextsForFileObject`（`56DC0`） → `FltpDeleteContextList`（`56DF0`）。

**实例退役**：`FltpFreeInstance`（`70840`）先标记回调删除（`70949`），通知 TeardownStart（`70978`），排空并等待在途操作（`709BF/709CA`），通知 TeardownComplete（`70A4F`）。随后在 `70A8A` 调用 `FltObjectDereference` 归还实例引用，在 `70A92` 调用 `FltpObjectRundownWait` 等待剩余引用归还，再清理剩余关联（`71150/71186/712D3`）和实例上下文（`7135D–71362`）。

**摘除与释放**：[删除关联][delete]后，新的 Get 不再命中旧值；已取得的引用仍须逐份 `FltReleaseContext`（`3920`）。只有最后一份归还才触发最终清理，高 IRQL 下可转工作线程（`3D52/3C0F`）。FsRtl 的释放通知、CLOSE 和 TeardownComplete 都不能单独证明客户的 `ContextCleanupCallback` 已执行。

**样例**：Microsoft Corporation 的 WDK Ctx 示例在 `CtxInit.c:137–188` 登记操作。`operations.c:123,143,230,315` 在 post-create 依次查名、处理 STREAM、STREAMHANDLE 和 FILE，`406–645` 可查 CLEANUP、CLOSE 两处 pre。这些调用位置不证明 Windows 在某次打开中执行了示例。

## 查名、生成 I/O 与提供者缓冲

**先决定能否查询**：[`FltGetFileNameInformation`][name]（`#112/2390`）使用当前 CBD；`FltGetFileNameInformationUnsafe`（`#113/5C8D0`）接受显式 FO，调用方要自行检查时机。OPENED 保留打开时的拼法，NORMALIZED 请求规范名。pre-create 即使查到了名字，最终打开仍可能因缺少该叶而失败。

[查询方法][options]与格式分开选择。DEFAULT 在可安全查询文件系统时先查缓存；FILESYSTEM_ONLY 直接查文件系统；CACHE_ONLY 不下发；ALWAYS_ALLOW_CACHE_LOOKUP 允许在不宜下发时仍查缓存。分页 I/O、清理完成、非空顶层 IRP 或所有 APC 禁用都须考虑重入风险。

**静态路径**：`FltGetFileNameInformation` 在 `23B2/23FF/2408` 有早退分支，`2412–245B`、`2623–263E` 区分能否查缓存和能否向文件系统发请求。并非所有拒绝都返回 `STATUS_FLT_NAME_CACHE_MISS`。

* **查询上下文**：在一条成功路径上，`24E4` 分配名称生成上下文，`2511` 调用 `FltpGetFileNameInformation`（`2980`），`2547–254F` 交出名字对象引用，`2555` 释放临时上下文。调用方持有的名字对象仍有效。
* **实例与缓存**：`FltpGetFileNameInformation` 在 `29E5/29F3` 按实例取得回调节点，在 `2A15/2A2F` 继续查找。缓存未命中时，`2EB6/2EBD` 检查能否继续，允许时可在 `2ED0` 构名。`3029/313F` 的缓存插入另有条件，查询成功不保证已缓存。
* **按需规范化**：`FltpGetNormalizedFileName`（`5BB60`）可在 `5BB80` 或 `5BCDE` 调用 `FltpCallOpenedFileNameHandler`。解析流名（`5BC56`）、展开短名（`5BC79`）也各有条件，不能把这些分支当作每次查询的固定步骤。

**解析与归还**：`FltParseFileNameInformation`（`54EB0`）只切分现有 `Name`，不产生规范名。普通带叶的本地路径在 `54FFC–55031` 以已有卷、共享前缀为起点，`ParentDir` 含叶前的 `\`。切片借用同一缓冲，长度按字节计；用完 `FltReleaseFileNameInformation`（`555D0`）。根和短名的实际输出须另测。

**谁会看到生成的 I/O**？过滤器从实例发起的[同步 I/O][send] 从它下方开始，较低实例仍可能收到回调。可对照本版两条不同的路径：

1. `FltQueryInformationFile`（`#201/602D0`）为查询分配独立 CBD。以 `FileStandardInformation`（类 5）为例，沿 `FltPerformSynchronousIo` 路径看：`A5E0` 保护发起实例并记当前线程，`9D40` 从下一实例查找，`A71A` 分配独立 IRP，`C240` 按 `KernelMode`、线程、IOPB 主次码和操作标志、FO、缓冲、长度和类别填写 IRP。完成结果在生成的 CBD 中。
2. 私有 `FltpQueryInformationFile`（`637B0`）可直接构造查询 IRP。查 `FileNormalizedNameInformation`（类 48）时，`638B9–638D0` 可核 `Flags=4`（`IRP_SYNCHRONOUS_API`）、主码 5、原 FO 和 `SystemBuffer`，`638DD–638ED` 设置完成例程与 `Control=0xE0`，`638F1` 下发。`63953` 有调用 `FltpCancellableWaitForIo` 的可取消等待分支。不能据此认定查名必经公开的 `#201` 或每次都发 IRP。

分配与提交也要分开。`FltAllocateCallbackDataEx`（`#11/13710`）可[预分配 IRP](../Development/Reviews/114-CallbackDataEx.md)。自行生成 I/O 的一方等请求完成后，才可复用或释放自己的 CBD（`FltReuseCallbackData`，`18AF0`；`FltFreeCallbackData`，`7720`）。收到回调的过滤器不能用这两个接口处置借来的 CBD。

**谁拥有名称缓冲**？WDK `fltKernel.h:2045–2072,2081–2089` 规定 `GenerateFileName` 接收管理器给的 `PFLT_NAME_CONTROL`。`FltpCreateFileNameInformationWorker` 在 `5B84B–5B88F` 分配初始化、`5B8F0–5B914` 把同一对象交给提供者。公开 PDB 类型 `_FLT_NAME_CONTROL` 只有 `0x10` 字节的 `Name`，它位于私有 `_NAME_CONTROL`（`0x120` 字节）的开头。

* `FltpInitNameControl`（`5EA50`）起始长度为零，内嵌容量 254 字节。提供者调用 [`FltCheckAndGrowNameControl`][grow]（`#34/5C2D0`）传所需**总字节数**。本版为一个 WCHAR 留空间，`0xFFFF` 返回 `STATUS_NAME_TOO_LONG`。
* 容量不足时，`FltpReallocNameControl`（`5C320`）分配至少 `0x400` 字节，较大时取 `NewSize + 0x202`，按 `Name.Length` 复制，公开 `MaximumLength` 封顶 `0xFFFE`。成功后须重读 `Name.Buffer`，不可自行更换或释放；回收见 `FltpCleanupNameControl`（`5E530`）。这些私有尺寸不能用来构造客户端对象。

## Windows 客体实际记录了什么

**同步 CREATE 实测**：Hyper-V，Windows 11 Enterprise 26H2 x64 `26300.9457`。客体磁盘 `fltMgr.sys` 为 `10.0.26100.9278`（SHA-256 `33fe4804a039e5d52c53a3a656ebf6aa1ea767e955ca7ff1643e8ac55c2c7a09`），`ntoskrnl.exe` 为 `10.0.26100.9457`，`fastfat.sys` 为 `10.0.26100.9444`。记录取自有界遥测版观察器；未加遥测的对照版没有采到回调行。

**复测方法**：在独立 FAT16 卷手动附加三个只观察 CREATE 的实例，确认均在 frame 0：高 `370198.63` 仅 pre，中 `370198.62` 同时登记 pre/post，低 `370198.61` 仅 post。用两个进程分别同步调用 `NtOpenFile` 打开已有普通文件、同一目录下不存在的叶，均用 `FILE_OPEN`。记录客户端 PID/TID，两层 pre 核名字，中层 pre 把每例独有的标记（cookie）放入 `CompletionContext`，post 核对是否为同一指针。

按客体性能计数器（QPC）排序，两例均为 **高 pre → 中 pre → 低 post-only → 中 post**。表中状态取自 `Data->IoStatus`；两层 post 读数相同，收到的 cookie 不同。

| 目标 | 客户端 PID/TID | 两次 pre：Status / Information | 两次 post：Status / Information | 低层 cookie | 中层 cookie |
|---|---|---|---|---|---|
| 已有 | `4444/5524` | `00000000 / 0` | `00000000 / 1`（`FILE_OPENED`） | `NULL` | 精确匹配 1 |
| 缺叶 | `5980/5284` | `00000000 / 0` | `C0000034 / 0`（`STATUS_OBJECT_NAME_NOT_FOUND`） | `NULL` | 精确匹配 2 |

* 八条记录的 `FltGetRequestorProcessId(Data)`、`PsGetThreadId(Data->Thread)` 均匹配客户端。另取的 `PsGetCurrentThreadId()` 恰与原 TID 相同，`RequestorMode=UserMode`，IRQL 均为 0（PASSIVE）。这些数据不能检验跨线程归属。
* 主次码均为 0，关联对象匹配，`Create.Options=0x01000060`，共享 `7`，所见访问 `0x00100081`，`IrpFlags=0x00000884`，`OperationFlags=0`。CBD `Flags` 从 pre 的 `0x00000009`（IRP、系统缓冲）变为 post 的 `0x00080009`（增加 POST_OPERATION），另传的 post 回调标志均为 0。
* 原始高、中、低层共 `2/4/4` 条。低层不在 post 读文件名；两个客户端各有一条落在名字与 cookie 界定的区间外，均不归给目标。复核 `Kernel-R2/REPORT.md` 和 `132-kernel-verdict.json` 的 `Observed`、`TraceSources`（JSON SHA-256 `bb124fc7a05d1dd38a661a4d616049c212c371ec7f501ff06db943ba348a9a0f`）。

已有文件读回 47 字节，缺叶未获句柄。观察点限于公开回调，既未记录文件系统驱动入口或其完成例程，也未采集 I/O 管理器最终写给用户的 `IO_STATUS_BLOCK`。不能靠两次回调的时间间隔确定下层如何完成，或把 post 读数直接填作用户结果。

**另一次 KD 只核模块身份**：原模块列表两次未列出 FltMgr，不能据此判定未加载。执行 `.reload /s fltmgr.sys;lm t m fltmgr;g` 后，AMD64 客体显示映射大小 `0x9A000`，可复现构建标记 `54AD72BC`（`evidence.json`，SHA-256 `79ca94e6d70e771352a007b2b1078b7a922c4a2e33f48c4d3ea695980193823a`）。两项与 `10.0.26100.9278` 参考磁盘件吻合；标记不表示日期，也不足以证明整像字节相同。此次没有观测上述函数执行。

**尚待实测**：分别记录两层改参前后的 IOPB 与原缓冲、挂起交还者与同步 post 的线程；再用同流两次独立打开和额外上下文引用分开观察 CLEANUP、CLOSE、实例拆卸和最后释放。名称查询须另记查询状态、实际返回的 `Name`、解析前后切片，以及下层是否收到独立请求。以上结论不外推到其他文件系统、NT 5.2 或 i386。

[frames]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ifs/filter-manager-concepts
[cbd]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/ns-fltkernel-_flt_callback_data
[iopb]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/ns-fltkernel-_flt_io_parameter_block
[request]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/ntifs/nf-ntifs-iogetrequestorprocess
[pre]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nc-fltkernel-pflt_pre_operation_callback
[post]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nc-fltkernel-pflt_post_operation_callback
[pendpre]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltcompletependedpreoperation
[pendpost]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltcompletependedpostoperation
[sync]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ifs/returning-flt-preop-synchronize
[dirty]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltsetcallbackdatadirty
[cleanup]: https://learn.microsoft.com/en-us/windows-hardware/drivers/kernel/irp-mj-cleanup
[close]: https://learn.microsoft.com/en-us/windows-hardware/drivers/kernel/irp-mj-close
[fsrtl]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/ntifs/nf-ntifs-fsrtlteardownperstreamcontexts
[delete]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ifs/deleting-contexts
[name]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltgetfilenameinformation
[options]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ifs/flt-file-name-options
[send]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltperformsynchronousio
[grow]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltcheckandgrownamecontrol
