# Windows Filter Manager：一次文件 I/O 怎样经过各层实例

FltMgr 在卷设备栈上接到请求，在同一帧内按实例高度由高到低调用各 minifilter 的操作前回调（pre）。各层放行才下发；回卷时逆序调用已约定的操作后回调（post）。**普通 post 看到本层入参的浅副本和传到本层的当前结果。**

下文讨论两版 Windows 的普通 IRP 和实例拆卸。注册与查询见 [KernelReference.md](KernelReference.md)，Kundows 的实现边界见 [FastFatIo.md](FastFatIo.md)。

## 怎样复核证据

* **公开约定**：据 WDK `10.0.26100.0` 的 `km/fltKernel.h` 和文中 Microsoft Learn 链接。样例说明客户用法，推断另标。
* **静态样本**：AMD64 `fltMgr.sys`。宿主 Windows 11 Enterprise `26300.9974`，PE 固定版本 `10.0.26100.9974`，按[映像清单](KernelReference.md#which-binaries)核 SHA-256 和 CodeView；客体磁盘件 `10.0.26100.9278` 见文末。两版各用匹配的 PDB。十六进制 RVA 默认指宿主，并列写作 `宿主 | 客体`；`#` 后为十进制导出序号。
* **宿主符号**：`fltMgr.pdb`（SHA-256 `2a906f8291210a2c19a055b484ede7dbd508ec9f7fbb2b75dc9f0232445535db`）与 PE 的 CodeView GUID 同为 `3155AEBA-9797-B598-0D52-4AB5CF3FA01E`。PE 的 RSDS Age 和 PDB 的 DBI 流 Age 均为 `1`；PDB 信息流的独立 Age 为 `4`。
* **定位**：`dumpbin /exports` 查可导入名，`/imports` 查内核依赖。由 PDB `S_PUB32` 的节号及节内偏移换算 RVA。内部符号只供定位，宿主私有路径均以 IDA 反汇编、交叉引用和原 PE 指令互核。
* **范围**：库外 `WindowsReference/REPORT.md` 和历史 Dev53 `Changes.zip`（SHA-256 `ecef9cc8aa9819caa7f08e6476073505e7617f7def53b4e52a0d7473a1c3a1c3`，按 `series` 查说明）供对照。静态复核须另备对应 PE、PDB。FAT16 实测与 KD 模块核对是两次独立观察，均未跟踪内部调用。

## 实例怎样收到 IRP

1. **注册**：驱动在 `DriverEntry` 向 `FltRegisterFilter`（`73700`）提交 `FLT_REGISTRATION`。操作表按主码列 pre、post 和跳过条件，以 `IRP_MJ_OPERATION_END` 结束。可核注册发布（`74351–7435F`）、遍历操作表（`5A85E`）、按主码取回调（`1C420–1C4C9`）。
2. **开始与附加**：`FltStartFiltering`（`50D30`）经 `FltpDoVolumeNotificationForNewFilter`（`50D70`）检查已有卷，新卷另行通知。自动或手动附加成功才建立实例，`InstanceSetupCallback` 可返回 `STATUS_FLT_DO_NOT_ATTACH` 拒绝。Start 返回前须能接回调；成功启动仍可有零个实例。
3. **分派**：同一 [frame][frames] 中，FltMgr 按卷、主码和跳过条件选出参与的实例。在 `B2FE–B354`、`6F145–6F1AD` 可见读写的分页、缓存筛选；读写专用条件不适用于所有主码。

**静态**：从 `FltpPassThroughInternal`（`AD40`）看分派入口，沿 `FltpMoveIrpToCallbackData`（`EC60`）核对 IRP 与当前 `IO_STACK_LOCATION` 怎样填入 CBD 和 IOPB。调用每层时，FltMgr 还会单独传入 `FltObjects`：

| 回调看到什么 | 来自哪里、怎样使用 |
|---|---|
| [FLT_CALLBACK_DATA][cbd]（CBD） | `EC74/EC7E/ECC0/ECC8` 可核 `IoStatus.Status`、指针宽的 `Information`、发起线程 `Thread` 和 `RequestorMode`。pre 读到的是当时的状态。 |
| [FLT_IO_PARAMETER_BLOCK][iopb]（IOPB） | `Data->Iopb` 指向当前参数。`IrpFlags` 来自 IRP；主次码、`OperationFlags` 来自栈位置。按主码解释 `Parameters`：CREATE 有选项、共享和访问上下文，SET_INFORMATION 有类别、长度和 `InfoBuffer`。 |
| `FLT_RELATED_OBJECTS` | 给出本层的过滤器、卷、实例和文件对象（FO）等关联对象。下行时还要按当前目标填写 IOPB 的 `TargetInstance` 和 `TargetFileObject`，见 `B3C5–B3E3`。 |

**请求者**：`FltGetRequestorProcess`（`106F0`）对 IRP 调 [`IoGetRequestorProcess`][request]，须考虑请求线程的附着状态。`FltGetRequestorProcessId`（`106A0`）从该进程取 PID。失败时分别为 `NULL`、`0`。`10713` 取当前进程仅用于非 IRP，不能用工作线程 PID 补缺。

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

**挂起后交还**：持有者对原 CBD 调用一次 [`FltCompletePendedPreOperation`][pendpre]（`#49/D1A0`）。可交回两种 `SUCCESS_*`（至多 `APC_LEVEL`）或 `COMPLETE`（至多 `DISPATCH_LEVEL`）；其中只有 WITH 可带本层完成上下文。不能通过这个接口补交 `SYNCHRONIZE` 或再次交回 `PENDING`。

**下发和完成**：两层都要求 post 且放行时，次序为 **高 pre → 低 pre → 下层 I/O → 低 post → 高 post**。下层返回 `STATUS_PENDING` 时 IRP 已下发，区别于 pre 暂扣。终态从完成路径取，可从 `FltpProcessIoCompletion`（`6500`）追到 `FltpPerformPostCallbacksWorker`（`6800`）。

[普通 post][post] 可在别的线程、最高 `DISPATCH_LEVEL` 执行。返回 `FLT_POSTOP_FINISHED_PROCESSING` 后继续向上；允许保留的 IRP 可返回 `FLT_POSTOP_MORE_PROCESSING_REQUIRED`，再用 [`FltCompletePendedPostOperation`][pendpost]（`#48/12740`）恢复。

**同步操作与同步 post**：`FltIsOperationSynchronous`（`165B0`）对 IRP 调 `IoIsOperationSynchronous`，非 IRP 返回真。同步 FO 不能说明下层是否内联完成、本层是否要求同步 post，或后续 pre 挂起时是否要等。

* FltMgr 已同步普通 CREATE，非排空的 post-create 在发起线程、`PASSIVE_LEVEL` 执行。要接收它用 WITH；[同步说明][sync]也明确提醒异步读写不要请求 SYNCHRONIZE。`6B22–6B37` 对失败和 `STATUS_REPARSE`（`0x104`）另有判断，收到 post 不保证打开成功。
* SET_INFORMATION 等可由 pre 直接要求同步。宿主下发路径可查下层栈复制（`BE86`）、完成分支（`13100`）、等待（`BEE0/C1A0`）、原线程 post（`BF25`）、清位与恢复（`BF3C`、`6298–62CD`）。

**下发前谁继续（宿主静态）**：对 IRP，若 pre 直接返回 SYNCHRONIZE 且有完成节点，`FltpHandlePreCallbackReturnStatus` 可在 `D979–D9C4` 将 `_IRP_CTRL.Flags`（`+0x4`）的 `0x8` 置位。

| 该位 | 后续 pre 返回 PENDING 时检查（`B774`） | `FltCompletePendedPreOperation` 交还时检查（`D23B`） |
|---|---|---|
| 置位 | `B786` 进入可取消等待 | `D2E7–D303` 保存决定并唤醒等待线程 |
| 未置位 | `BB9C` 返回 `STATUS_PENDING` | `D271` 调用 `FltpInternalCompletePendedPreOperation`（`D3E0`）继续处理 |

**可取消等待（宿主静态）**：`FltpCancellableWaitForIo`（`DD50`）调用 `FsRtlCancellableWaitForSingleObject`。若返回 `STATUS_THREAD_IS_TERMINATING` 或 `STATUS_CANCELLED`，`DD9C` 调 `IoCancelIrp`，`DDBC` 再以 `KernelMode` 非警醒等待事件。前者原样传回，后者转为 `0`。事件到达后，调用者另取 pre 决定或 I/O 结果。

## 每层留下什么

允许改参的 pre 修改 IOPB 后须调用 [`FltSetCallbackDataDirty`][dirty]（宿主 `19020`），置 CBD `Flags` 的 bit 31（`0x80000000`）；只改 `IoStatus` 不需要。`FltClearCallbackDataDirty`（`1A400`）、`FltIsCallbackDataDirty`（`12B10`）分别清除、测试该位。

两版 PDB 中，`_COMPLETION_NODE` 长 `0x80` 字节，含 `InstanceLink`（`+0x10`）、`InstanceTrackingList`（`+0x20`）、`Context`（`+0x28`）、`DataSnapshot`（`+0x30`）和 `Flags`（`+0x78`）。

**普通路径（宿主静态）**：各层 pre 共用同一份 `Data`（`B3C5/B689`）。节点的 `DataSnapshot` 保存入层 IOPB 的浅拷贝（`B478/B5A7`，`0x48` 字节）。`B7C1–B823`、`1330D–133BB` 处理 Dirty 和目标更新，pre 路径在 `B81A` 清公开的 Dirty 位。

回卷时 `6AD8` 将 `Data->Iopb` 指向节点副本，`6B64–6B8C` 构造关联对象。`6CF1` 取本层 `Context` 作第三参 `CompletionContext`，`6CF5` 传同一 `Data`，`6CFC` 置第四参为 `0`，`6CFF` 调用普通 post。`IoStatus` 随 CBD 向上传递，post 不逐层清 Dirty。

**改参怎样影响排空（静态）**：节点 `Flags` 的 `0x8` 置位会阻止直接清理。它与 `_IRP_CTRL.Flags` 的 `0x8` 分属不同字段。以缓冲指针比较为例：

1. 装载时 `FltpBuildParameterOffsetTable`（`85364 | 8D3C0`）调用 `FltpGetParameterOffsets`（`854A4 | 8D500`，两版前 480 字节相同）生成参数偏移表。磁盘上的零填充不能当作运行时表项。
2. `FltpProcessDirtyData`（`13130 | 1A210`）在有完成节点且两侧参数均解析成功时，比较入层与当前缓冲指针。宿主 `132DA` 判为不等时在 `13432` 将节点 `Flags` 的 `0x8` 置位（客体置位点 `1A512`）。主码不变时，CREATE 比较 `EaBuffer`，SET_INFORMATION 比较 `InfoBuffer`，两者均在 IOPB `+0x38`（`fltKernel.h:323,415`）。原地改写缓冲区内容本身不触发该地址判定。READ/WRITE 另有 MDL 分支。

**推断示例**：SET_INFORMATION 进入高层时目标 FO 和 `InfoBuffer` 为 A、P。若高层合法改为 B、Q 并标脏，下层 pre 和 post 见 B、Q，高层 post 仍见 A、P。若在 P 中原地改名，恢复指针不能恢复旧名；需要旧名须另存内容。

`CompletionContext` 只连接**本次操作、本实例**的 pre 和 post。CBD 的 `FilterContext[4]` 与排队字段共用存储，限本过滤器处理或合法挂起期间使用。不可跨层存值或凭已交还的 CBD 地址识别轮次。跨 I/O 状态应按对象选上下文。

## 同一文件的两次打开，何时撤掉上下文

**公开约定**：同一实例的 `STREAMHANDLE` 跟随文件对象（FO）。复制句柄仍指向同一 FO；重开同一流可得另一 FO。`STREAM` 跟随流，可跨 FO；`FILE` 跟随文件，可跨流。各类上下文均受文件系统支持范围限制。

**静态**：`FltSupportsStreamContexts` 与 `FltSupportsStreamHandleContexts` [共用入口](../Development/Reviews/108-StreamSupport.md) `12C30`，两个关联的寿命仍然不同。两版 `FltGetStreamContext`（`8830 | 7A30`）经 `FltpGetStreamListCtrl`（`8B90 | 7D90`，`Create=0`）从实例的 `Volume` 取得 `OwnerId`，按 `FO->FsContext` 查已有的 FsRtl 槽，再按实例取 STREAM。删除 FO 时不能依赖其卷参数块（VPB）定位流。

| 时点 | 对这次打开的意义 |
|---|---|
| [`IRP_MJ_CLEANUP`][cleanup]（`0x12`） | 该 FO 的最后一个句柄已关，仍可有内核引用。这里不能假定 FltMgr 已自动摘除 STREAMHANDLE 或该流已消失。 |
| [`IRP_MJ_CLOSE`][close]（`0x02`） | 最后一个 FO 引用消失，文件对象进入最终关闭。若要在关闭时取得流句柄上下文，应在 pre-close 查询，不能等到 post-close。 |
| 流拆除 | 文件系统通过 [`FsRtlTeardownPerStreamContexts`][fsrtl] 清理流头上的每流关联，调用登记的释放例程。多个 FO 可共用流头，不能由某一个 FO 的 CLOSE 确定此时点。 |

**静态，普通仅 pre 的 CLEANUP/CLOSE**：CBD `Flags=1`（IRP），沿用原线程、模式和 `IoStatus`；IOPB 传 IRP 标志、栈标志、主次码，参数区为零。交给 pre 的 `CompletionContext` 初值为 `NULL`。按 [pre 约定][pre]，两种操作都可以 PENDING，也可用成功状态 COMPLETE；过滤器不得使它们失败。

**CLOSE 的清理位置**：正常路径在本帧 pre 结束、向下发送前检查清理（`BB15/BC49`）；提前 COMPLETE（`BC13`）和挂起后交还（`D703/D8A8`）也有相应路径。沿下列内部符号可查同一 FO 上各实例的流句柄关联怎样被摘除：

`FltpCleanupStreamListCtrlForFileObjectCloseWithStreamListCtrl`（`13550`） → `FltpRemoveAllStreamHandleContextsForFileObject`（`56DC0`） → `FltpDeleteContextList`（`56DF0`）。

**摘除与释放**：[删除关联][delete]后，新的 Get 不再命中旧值；已有引用仍须逐份 `FltReleaseContext`（`3920`）。末引用才触发清理，高 IRQL 下可转工作线程（`3D52/3C0F`）。FsRtl 释放通知、CLOSE 或 TeardownComplete 均不能证明客户的 `ContextCleanupCallback` 已执行。

**样例**：Microsoft Corporation 的 WDK Ctx 在 `CtxInit.c:137–188` 登记操作。`operations.c:123,143,230,315` 的 post-create 依次查名、处理 STREAM、STREAMHANDLE、FILE，`406–645` 是 CLEANUP、CLOSE 的 pre。这些是源码调用点。

## 实例拆卸时，哪些 post 只做清理

**手动拆卸先询问过滤器**。卸载、撤卷等强制拆卸跳过这一询问（`fltKernel.h:1708–1727`）。两条手动路径传给公共函数的第五参不同：

* 宿主控制请求：`FltpCommonDeviceControl` 在 `57FE6` 调 `FltpDetachVolume`（`51238`），`51373` 置第五参 `0`，`51378` 调 `FltpCommonDetachVolume`（`6C830`）。
* 内核调用：宿主 `FltDetachVolume`（`6C810`）在 `6C814` 传 `1`，`6C819` 调同一函数。客体内核入口 `6C220` 的 20 B 与宿主相同，公共函数在 `6C240`。

**宿主静态**：`6C84B` 按过滤器、卷和可选实例名取实例引用，`6C885` 调 `FltpDoInstanceDetachNotification`（`4D69C`）。`_FLT_FILTER.InstanceQueryTeardown`（`+0x118`）为空则返回 `STATUS_FLT_DO_NOT_DETACH`，否则在 `4D6F2` 以 `Flags=0` 调用。负值时归还引用，本次不拆。

`6C890` 按第五参分流。内核路径准备成功后在 `6C8DB` 以队列号 `1` 提交 `FltpCommonDetachVolumeWorker`（`49580`），由它在 `49592` 调 `FltpFreeInstance(I, 1)`。调用方不等工作项，不能推定谁先返回。控制路径在 `6C8EA` 直接调 `FltpFreeInstance(I, 1)`。该函数的第二参 `1` 表示手动拆卸，`708C3–708FF` 以原子操作争取拆卸权。

**工作项限流**：两版 PDB 中，`_GLOBALS.ThrottledWorkCtrl` 位于 `+0x1260`。`DriverEntry` 先将三行上限设为 10，再将前两行改为 30（`8476A/847A5/847B2 | 8C76A/8C7A5/8C7B2`）。
宿主 `FltpQueueThrottledWorkItem`（`15700`）仅在计数低于上限时加一，解锁后调 `ExQueueWorkItem`；否则将工作项挂入私有 `PendingList`。拆卸工作例程末尾在 `495B2` 调 `FltpDequeueThrottledWorkItem`（`196D0`）：有待处理项就移交名额，否则计数减一。

**两版静态**：`FltpFreeInstance`（`70840 | 64C10`）按以下顺序退役实例。两次通知各自要求对应回调非空且原因不为 `0xFFFFFFFF`。

1. 标记回调删除（`70949 | 64CE2`），通知 TeardownStart（`70978 | 64D10`）。据 WDK `fltKernel.h:1777–1792`，此时仍可有操作回调在执行，过滤器可恢复挂起操作。
2. **仅当 `TrackCompletionNodes`（实例 `+0x128`）非空时**，才依次调用 `FltpDrainActiveCompletions`（`709BF | 64D40`）、等待在途操作结束（`OperationRundownRef`，实例 `+0x38`，`709CA | 64D4B`）、释放实例对跟踪结构的引用。
3. 已有回调结束后通知 TeardownComplete（`70A4F | 64DB4`），再由 `FltObjectDereference` 归还实例引用，`70A92 | 64DDF` 调 `FltpObjectRundownWait`。宿主该函数（`664B0`）在 `664D1/664D7` 等 `_FLT_OBJECT.RundownRef`（`+0x8`），与上一步的操作保护分开。随后清剩余关联（`71150/71186/712D3`）和实例上下文（`7135D–71362`）。

两版 PDB 中，`_COMPLETION_NODE_TRACKING_LIST` 有 `Lock`、`ActiveList`、`WaitingList` 和 `TrackCtrl`（`+0x28`）；`_TRACK_COMPLETION_NODES.DrainingRefCount` 在 `+0x4`。

**两个入口（宿主静态）**：`FltpLinkCompletionNodeToInstance`（`DDE0`）检查实例 `Flags`（`+0x50`）的 `0x2`。未标删时可入 `ActiveList`。拆卸须同时考虑正要挂链和已挂链的节点。

两处直接清理的前提是 CBD `Flags` 的 `0x2` 和 `FltpOperationFlags` 表项的 `0x1` 均为零。表索引取 `Major+0x16` 的低字节。两版中 CREATE、SET_INFORMATION、CLOSE、CLEANUP 的表值依次为 `0x42`、`0`、`5`、`4`，CLOSE 因此被排除。对满足这两项的普通 IRP，再看节点 `Flags`：

| 入口 | `0x8` 为零：可调用 `DrainCompletionNode`（`14F8`） | `0x8` 置位 |
|---|---|---|
| 已标记删除，新节点正要挂链 | `E044` | `DF93–DFC9` 入 `WaitingList`，节点置位 `0x4`，写原 IRP 的 `Cancel` |
| `FltpDrainActiveCompletions` 排空已挂节点 | `17167` | `1703B–170F6` 转入 `WaitingList`，再置位 `0x20` |

**已挂节点转入等待链后**，先取取消锁，放跟踪队列锁后调用 `FltpCancelIrp`（`1700`）。它置 `Cancel` 并原子取走取消例程，有则调用，否则释放取消锁。普通回卷在 `6A24–6A58` 也可能通过取消锁同步。进入等待链不保证调用取消例程或取消成功。

**直接清理只通知一次**：`DrainCompletionNode` 持跟踪队列锁，先在原节点 `Flags` 中置位 `0x10`，再复制节点和本层 IOPB。FO 非空且主码非 CLOSE 时另取 FO 引用。增加 `DrainingRefCount` 后才放锁（`15DF`），调用 post（`16AA`），再归还所取的 FO 引用和一份操作保护。普通回卷（`69AF–69DC`）在同一锁下查到 `0x10` 就归还跟踪引用，不再调用客户 post。释放实例不意味着立即释放跟踪存储。

清理副本的 CBD `Flags=0xC0000`（仅 `DRAINING_IO` 和 `POST_OPERATION`），`IoStatus` 为 `STATUS_FLT_POST_OPERATION_CLEANUP / 0`，`Thread=NULL`，无原 IRP，IOPB 独立。第三参仍是本层 `CompletionContext`，第四参为 `1`（`FLTFL_POST_OPERATION_DRAINING`）。**清理可先于下层完成**（WDK `ntstatus.h:15013–15019`），也不表示 IRP 已取消。此时只清理本层状态并返回 `FLT_POSTOP_FINISHED_PROCESSING`。

## 查名、生成 I/O 与提供者缓冲

**先决定能否查询**：[`FltGetFileNameInformation`][name]（`#112/2390`）使用当前 CBD；`FltGetFileNameInformationUnsafe`（`#113/5C8D0`）接受显式 FO，调用方要自行检查时机。OPENED 保留打开时的拼法，NORMALIZED 请求规范名。pre-create 即使查到了名字，最终打开仍可能因缺少该叶而失败。

[查询方法][options]与格式分开选择。DEFAULT 在可安全查询文件系统时先查缓存；FILESYSTEM_ONLY 直接查文件系统；CACHE_ONLY 不下发；ALWAYS_ALLOW_CACHE_LOOKUP 允许在不宜下发时仍查缓存。分页 I/O、清理完成、非空顶层 IRP 或所有 APC 禁用都须考虑重入风险。

**宿主静态**：`FltGetFileNameInformation` 在 `23B2/23FF/2408` 可早退，`2412–245B`、`2623–263E` 区分查缓存和下发资格。`2449/2578` 测 POST 位（`0x80000`），`2584–259B` 检查成功状态和 `STATUS_REPARSE`；入口未要求整份 `Flags` 等于固定值。拒绝时不一定返回 `STATUS_FLT_NAME_CACHE_MISS`。

* **查询上下文**：一条成功路径在 `24E4` 分配名称生成上下文，`2511` 调 `FltpGetFileNameInformation`（`2980`），`2547–254F` 交出名字对象引用。`2555` 释放临时上下文后该引用仍有效。
* **实例与缓存**：`29E5/29F3` 按实例取回调节点，`2A15/2A2F` 继续查找。未命中时 `2EB6/2EBD` 检查能否继续，允许时可在 `2ED0` 构名。`3029/313F` 插入缓存另有条件，查询成功不保证已缓存。
* **按需规范化**：`FltpGetNormalizedFileName`（`5BB60`）可在 `5BB80` 或 `5BCDE` 调 `FltpCallOpenedFileNameHandler`（`71E20`）。无对应提供者时，`71FC5` 转到 `FltpGetOpenedFileName`（`5CA80`）。若 FO 的 `FsContext`（`+0x18`）非空，`5CA98` 转入 `FltpGetFileName`（`5CCA0 | 5DF40`）。

**何时改查类 9（两版静态）**：普通非卷打开时，若名称格式的低字节为 `1`，首选 `FileNormalizedNameInformation`（类 48）。宿主在 `5CD74/5CDFF` 调 `FltpQueryInformationFile`，遇 `STATUS_BUFFER_OVERFLOW` 可扩容并循环重查。

* 宿主的类 48 成功路径在 `5D0E2` 置 `0x1000`。回到 `FltpGetNormalizedFileName`，按需解析流名（`5BC56`）；`5BC6A` 见该位已置就跳过 `5BC79` 的 `FltpExpandShortNames`。
* `STATUS_NOT_IMPLEMENTED` 直接转为 `STATUS_FLT_INVALID_NAME_REQUEST`（`5CECD/5D0ED | 5E146/5E632`）。
* 类 48 返回 `STATUS_INVALID_PARAMETER`、`STATUS_NOT_SUPPORTED` 或 `STATUS_INVALID_INFO_CLASS` 时，须再区分以下路径（`5CE11–5CEC8 | 5E11E–5E145、5E555–5E59F、5E5FF`）：
  * FAT 上，FO 带 `FO_STREAM_FILE` 且名称为空时有拒绝分支。操作属性含 `0x2` 的 post 遇到空名 FO，另有返回空结果的分支。
  * 普通分支先在内部标志（`+0x28`）中置 `0x2000`，再检查 `0x4000`：已置位则拒绝，否则改查 `FileNameInformation`（类 9）。

**解析与归还**：`FltParseFileNameInformation`（`54EB0`）只切分现有 `Name`，不产生规范名。普通带叶的本地路径在 `54FFC–55031` 以已有卷、共享前缀为起点，`ParentDir` 含叶前的 `\`。切片借用同一缓冲，长度按字节计；用完 `FltReleaseFileNameInformation`（`555D0`）。根和短名的实际输出须另测。

从实例发起的[同步 I/O][send] 从它下方开始，较低实例仍可能收到回调。对照宿主两条查询路径：

1. `FltQueryInformationFile`（`#201/602D0`）另配 CBD，`60351` 调 `FltPerformSynchronousIo`（`A5E0`）。以 `FileStandardInformation`（类 5）的普通路径为例，`A5FD` 由 `Data - 0xE8` 定位 `_IRP_CTRL`，`A659` 从 `+0x48` 取 `InitiatingInstance`，`A65D/A661` 取得其 `_FLT_OBJECT.RundownRef`（`+0x8`）。

   `A6E4` 记当前线程，`A710` 调 `FltpGetNextCallbackNodeForInstance`（`9D40`）。**`A71A` 读已有 IRP，缺失才在 `A730` 分配。** `C240` 按 `KernelMode`、线程、IOPB 主次码和操作标志、FO、缓冲、长度、类别填包。完成结果在生成的 CBD 中。`A8B9/A8BD` 归还实例保护；拆卸到 TeardownComplete 之后才等这份保护。

2. 私有 `FltpQueryInformationFile`（`637B0`）可直接构造查询 IRP。查 `FileNormalizedNameInformation`（类 48）时，`638B9–638D0` 可核 `Flags=4`（`IRP_SYNCHRONOUS_API`）、主码 5、原 FO 和 `SystemBuffer`，`638DD–638ED` 设置完成例程与 `Control=0xE0`，`638F1` 下发。`63953` 有调用 `FltpCancellableWaitForIo` 的可取消等待分支。不能据此认定查名必经公开的 `#201` 或每次都发 IRP。

**分配与复用（两版静态）**：`FltAllocateCallbackDataEx`（`#11/13710`）可[预分配 IRP](../Development/Reviews/114-CallbackDataEx.md)，成功时将 IRP 存入 `IRP_CTRL+0x30`（`13795 | 176D5`）。`FltReuseCallbackData` 保留已有 IRP（`18AFE | 3DEE`），按条件调用 `IoReuseIrp`，将 CBD `Flags` 重置为 `0x10001`。生成者须等已提交的请求完成才可复用或释放（`FltFreeCallbackData`，`7720`）；回调借来的 CBD 不可自行复用或释放。

**读取取消状态（两版静态）**：`FltIsIoCanceled`（`#165`，`198A0 | 1D9C0`）对非 IRP 返回 `FALSE`；对 IRP 读取查询当时的 `Irp->Cancel`，不取挂起时的快照，也不发起取消。仅凭 `IRP_OPERATION` 不能认定无 IRP 的闲置 CBD 可安全查询。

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

这八条记录可核普通回调的顺序、标志和 cookie；未记 CBD、IOPB 地址，未测排空或并发拆卸。

已有文件读回 47 字节，缺叶未获句柄。观察限于公开回调，未记录文件系统驱动入口、完成例程和用户 `IO_STATUS_BLOCK`。回调间隔不足以确定下层怎样完成，post 读数也不能代填用户结果。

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
