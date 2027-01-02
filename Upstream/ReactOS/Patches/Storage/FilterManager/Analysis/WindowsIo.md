# Windows Filter Manager：一次文件 I/O 怎样经过各层实例

同一帧内，FltMgr 按实例高度从高到低调用操作前回调（pre），各层放行后才下发。约定的操作后回调（post）逆序执行。**在下述静态样本中，普通 post 见本层入参的浅副本和当前结果；未下发也可通知上层。**

注册与查询见 [KernelReference.md](KernelReference.md)。同目录改名先问两件事：**原 SET 有没有发到下层，谁交回了什么结果？** 先沿[单层同步改名的下接设备](#同步改名何时选定下接设备)走一遍，再看[取消位与等待](#取消位会阻止改名下发吗)、[首挂后的答复](#首挂改名由谁续办)、[同值标脏与原址改字](#同步改名只标-dirty-或原址改字)和[成功后另发的查名请求](#改名后谁另发查名请求)。下文改名取宿主静态样本；[客体 FAT16 记录](#windows-客体实际记录了什么)只实测了 CREATE，没有跟踪 SET 或原版 Ctx。

**项目对照**见 [FastFatIo.md](FastFatIo.md)。正式 115 拒绝活动操作表。Native FAT 默认 OFF。配套开启后，Dev102 开放[单独普通 CREATE](FastFatIo.md#dev102-从初始化到实例发布)，其后补[关闭记录](FastFatIo.md#哪些打开能留下关闭记录)和[结束 pre、定长上下文](FastFatIo.md#dev106-和-dev107-怎样登记两张表)。到累计 Dev126，含 SET 的原版 Ctx 仍被整表拒绝，生产 SET 透传。私有改名入口没有生产调用方，`Unsent`、`Stopped`、`Worker` 均缺实际接手者。

[项目的单开例](FastFatIo.md#单开时怎样核对-ctx-的记录)、[实际下发的两种结果](FastFatIo.md#dev117-的一次成功和一次重名)、[带取消位的路径](FastFatIo.md#dev120-真实完成后在原线程查名)和 [Dev121 的预约归还](FastFatIo.md#预约归还与原包消费)均为私有源码推演，未实测 ReactOS SET。Dev126 沿用同步重名的实际终值。只在原包已消费、临退层绑定相符、退层后仅安装副本失配、预约实还且末验通过时，原方才可省去一次无包交接，直接释放请求外块。版本范围见[开发版证据](FastFatIo.md#开发版证据)。

## 怎样复核证据

* **公开约定**：WDK `10.0.26100.0` 的 `km/fltKernel.h` 及文中 Microsoft Learn 链接。样例只说明用法。
* **静态样本**：AMD64 `fltMgr.sys`。宿主 Windows 11 Enterprise `26300.9974`，PE `10.0.26100.9974`（SHA-256 `5afe3647c4903af4f5d49cad57ee89bb136ab8f44d10db81fa95f85600e85dd8`），见[映像清单](KernelReference.md#which-binaries)；客体磁盘件 `10.0.26100.9278` 见文末。RVA 为十六进制，默认宿主，并列为 `宿主 | 客体`；`#` 后为十进制导出序号。
* **符号**：宿主 `fltMgr.pdb` SHA-256 `2a906f8291210a2c19a055b484ede7dbd508ec9f7fbb2b75dc9f0232445535db`。两版 CodeView GUID 依次为 `3155AEBA-9797-B598-0D52-4AB5CF3FA01E`、`CADCB3C2-69E9-8E12-29AE-C5BCC52FC858`，均匹配各自 PDB；RSDS、DBI Age 均为 `1`，PDB 信息流 Age 为 `4`。
* **定位**：按 `dumpbin /exports`、`/imports` 和 PDB `S_PUB32` 的节号、节内偏移核 RVA；宿主部分指令另经 IDA 与磁盘件互核。私名仅供定位，原型以 WDK 为准。调用链据静态材料推演，复核需另备 PE、PDB。FAT16 实测与 KD 核模块分属两轮，均未跟踪内部调用。
* **导出槽的差异**：宿主 IDA 在导出地址表 `810E8`、`812B8` 两槽都读到零。序号和入口 RVA 以磁盘 PE 导出目录为准，再核入口字节和 PDB 符号：`#49 FltCompletePendedPreOperation` 在 `D1A0`，`#165 FltIsIoCanceled` 在 `198A0`。不据零值推断运行时绑定。

## 实例怎样收到 IRP

1. 客户驱动的 `DriverEntry` 向 `FltRegisterFilter`（`73700`）提交 `FLT_REGISTRATION`。按主码列 pre、post、跳过条件，以 `IRP_MJ_OPERATION_END` 结束。发布、遍历和取回调见 `74351–7435F/5A85E/1C420–1C4C9`。
2. `FltStartFiltering`（`50D30`）经 `FltpDoVolumeNotificationForNewFilter`（`50D70`）检查已有卷，新卷另行通知。自动或手动附加成功才有实例，Setup 可拒绝。Start 返回前须能接回调，成功时也可有零实例。
3. 同一 [frame][frames] 按卷、主码和跳过条件选择。`B2FE–B354/6F145–6F1AD` 的分页、缓存筛选限读写等适用操作。

**没有上下文类型时（宿主静态）**：`FltRegisterFilter` 在 `73BA9` 读 `FLT_REGISTRATION.ContextRegistration`（`+0x8`）。指针为 `NULL` 时，`73BB0` 直接跳过上下文处理。若表中只有 `FLT_CONTEXT_END`，`73BB5` 仍调 `FltpProcessContextRegistration`（`483E0`）；首项 `ContextType=0xFFFF`，`483FF` 跳到 `485C8` 返回 `STATUS_SUCCESS`。两路在 `73BE1` 会合，检查 `OperationRegistration`（`+0x10`），有表就继续处理（`73BF6/73C04`）。这一步成功不保证整个注册成功。

**与项目的区别。** 宿主在 `737B5–737EB` 已先数操作行；上下文处理后另复制操作表，到 `744E9` 才交付过滤器。空上下文表和没有操作回调是两个独立选择。Dev102 的限制来自项目自身：管理器先完成 `DriverEntry` 的初始化并发布，客户再注册、启动。活动注册先核捕获副本，再核过滤器自有副本，只收普通 CREATE 和完整操作 END；该活动表的客户上下文只收 NULL 或首项 `FLT_CONTEXT_END`。注册时可以没有卷，Start 成功也可以没有实例。后续还须既有卷已发布、实例已附加且本次首轮解析合格。不能把这些筛选条件推给 Windows。

宿主 `FltpPassThroughInternal`（`AD40`）接收请求。`FltpMoveIrpToCallbackData`（`EC60`）根据 IRP 和当前栈位置填写下表前两项，每层另收 `FltObjects`。

| 回调所见 | 来源 |
|---|---|
| [FLT_CALLBACK_DATA][cbd]（CBD） | `EC74/EC7E/ECC0/ECC8`：当时的 `IoStatus.Status`、指针宽的 `Information`、发起线程 `Thread` 和 `RequestorMode`。 |
| [FLT_IO_PARAMETER_BLOCK][iopb]（IOPB） | `Data->Iopb` 指向当前参数。`IrpFlags` 来自 IRP，主次码和 `OperationFlags` 来自栈位置。CREATE 看选项、共享和访问上下文；SET_INFORMATION 看类别、长度和 `InfoBuffer`。 |
| `FLT_RELATED_OBJECTS` | 本层过滤器、卷、实例和文件对象（FO）等。下行还填 IOPB 的 `TargetInstance`、`TargetFileObject`（`B3C5–B3E3`）。 |

普通 CREATE 即使无 EA 也置 `SYSTEM_BUFFER`，CBD `Flags` 从 `0x9` 变为 post 的 `0x80009`（`ED4B–ED57/68BF`）。`IrpFlags` 与 post 第四参另计。

`FltGetRequestorProcess`（`106F0`）对 IRP 调 [`IoGetRequestorProcess`][request]，须考虑线程附着。`FltGetRequestorProcessId`（`106A0`）据此取 PID。失败各返 `NULL`、`0`。`10713` 仅对非 IRP 取当前进程，不能用工作线程 PID 补缺。

## 谁继续请求，谁收到完成

`FltpPerformPreCallbacksWorker`（`B190`）逐层调用 pre，`FltpHandlePreCallbackReturnStatus`（`D8D0`）解释其决定。下表是[公开 pre 约定][pre]，返回值省去 `FLT_PREOP_` 前缀。

| 决定 | 后续动作 |
|---|---|
| `SUCCESS_NO_CALLBACK`（NO） | 继续向下，本层不收 post，输出 `CompletionContext=NULL`。 |
| `SUCCESS_WITH_CALLBACK`（WITH） | 继续向下，记下本层 post 和可空的 `CompletionContext`。 |
| `SYNCHRONIZE`（SYNC） | 可传完成上下文。对正常非排空的 IRP，保证本层 post 在 pre 的线程上下文中、至多 `APC_LEVEL` 执行。 |
| `COMPLETE` | pre 填终态 `Data->IoStatus`，停止下行，跳过本层 post；仍通知此前要求 post 的上层。 |
| `PENDING` | 暂停 IRP 下行。只登记 pre 也可稍后决定。Fast I/O 不能这样挂起。 |

WITH 和 SYNCHRONIZE 均须登记 post。若仅登记 post，下行经过该层也记下它，回调时 `CompletionContext=NULL`。

挂起后，持有者对原 CBD 调一次 [`FltCompletePendedPreOperation`][pendpre]（`#49/D1A0`），交回两种 `SUCCESS_*`（至多 APC）或 `COMPLETE`（至多 DISPATCH）。仅 WITH 可带完成上下文；不能补交 SYNCHRONIZE 或再交 PENDING。

**高 pre → 低 pre → 下层 I/O → 低 post → 高 post** 是两层放行并要求 post 的次序。下层返回 `STATUS_PENDING` 时已下发。终态经 `FltpProcessIoCompletion`（`6500`）到 `FltpPerformPostCallbacksWorker`（`6800`）。

[普通 post][post] 可换线程，最高 `DISPATCH_LEVEL`。`FLT_POSTOP_FINISHED_PROCESSING` 继续向上；允许持有的 IRP 可返 `FLT_POSTOP_MORE_PROCESSING_REQUIRED`，再用 [`FltCompletePendedPostOperation`][pendpost]（`#48/12740`）恢复。

**同步性**：`FltIsOperationSynchronous`（`165B0`）对 IRP 调 `IoIsOperationSynchronous`，非 IRP 返真。同步 FO 不能决定下层是否内联完成、是否要求同步 post 或是否等待后续 pre。

* 普通 CREATE 已同步，非排空的 post-create 在发起线程、`PASSIVE_LEVEL` 执行，用 WITH 即可。[同步说明][sync]提醒异步读写不要请求 SYNCHRONIZE。`6B22–6B37` 另判失败和 `STATUS_REPARSE`（`0x104`）；收到 post 不保证打开成功。
* [I/O 管理器把 SET_INFORMATION 视为同步请求][syncio]，异步打开也一样。客户要让正常 post 回到本层 pre 的线程，仍可直接要求 SYNCHRONIZE。放行时查下层栈复制（`BE86`）、通知事件并截住下层完成的例程（`13100`）、等待（`BEE0/C1A0`）、原线程 post（`BF25`）、清位与恢复（`BF3C`、`6298–62CD`）。另见[未要求同步的改名](#没有-post-的改名为何也会返回-status_pending)。

**挂起时谁继续**：直接 SYNCHRONIZE 且有完成节点时，`D979–D9C4` 可置 `_IRP_CTRL.Flags`（`+0x4`）的 `0x8`。后续 pre 返回 PENDING 时检查调用前保存的值，交还时检查当前值。

| `0x8` | 返回 PENDING（`B774`） | `FltCompletePendedPreOperation`（`D23B`） |
|---|---|---|
| 置位 | `B786` 进入可取消等待 | `D2E7–D303` 保存决定并唤醒等待线程 |
| 未置位 | `BB9C` 返回 `STATUS_PENDING` | `D271` 调 `FltpInternalCompletePendedPreOperation`（`D3E0`）续办 |

`B786` 等的是挂起的 pre 交还决定。下层收到请求后另有一次可能的[可取消等待](#取消位会阻止改名下发吗)。两处都可用 `FltpCancellableWaitForIo`，唤醒后各自读取决定或完成结果。

例如高层 H 直接 SYNC，中层 M 先 PENDING 再交 `WITH(Y)`，低层 L 只有 post。假定均获准、下层正常交还。H 的承诺使原线程等 M；M 的 Y 随本层节点保留。**H.pre → M.pre → M 交还 → 下层 I/O → L.post(NULL) → M.post(Y) → H.post**。若 M 改交 `COMPLETE / NULL`，则不经过 L 和下层，只还 H。对照[项目受限续发后的回卷](FastFatIo.md#挂答以后按哪条链回卷)。

### 延迟 I/O 工作项入队后，谁交还请求

**仍由客户交还。** 若上例 M.pre 可以把决定交给系统工作线程，投递成功后返回 `FLT_PREOP_PENDING`，客户对原 CBD 调一次 `FltCompletePendedPreOperation`。换作可挂起的普通 post，返回 `FLT_POSTOP_MORE_PROCESSING_REQUIRED`，客户调一次 `FltCompletePendedPostOperation`。[排空中的 post](#哪些完成节点可以直接清理) 不能挂起。交还后不再用借来的 CBD。

**两版头文件。** WDK `10.0.22621.0`、`10.0.26100.0` 的 `km/fltKernel.h`（`4698–4755`、`4720–4777`）对下列三项的声明一致，均为 `FLTAPI`，至多 `DISPATCH_LEVEL`。序号和 RVA 只取宿主 AMD64 `fltMgr.sys 10.0.26100.9974`。

| 入口 | 参数次序 | 返回 |
|---|---|---|
| `FltAllocateDeferredIoWorkItem`（`#13/1A410`） | 无 | `PFLT_DEFERRED_IO_WORKITEM`，可为 `NULL` |
| `FltFreeDeferredIoWorkItem`（`#93/1A090`） | 工作项 | `VOID` |
| [`FltQueueDeferredIoWorkItem`](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltqueuedeferredioworkitem)（`#206/19E40`） | 工作项、`PFLT_CALLBACK_DATA Data`、`WorkerRoutine`、`WORK_QUEUE_TYPE QueueType`、`_In_ PVOID Context` | `NTSTATUS` |

**客户约定。** 分配和投递都须查返回值。队列可选 `CriticalWorkQueue` 或 `DelayedWorkQueue`，`HyperCriticalWorkQueue` 保留。系统工作线程在 `PASSIVE_LEVEL` 调 `WorkerRoutine`。回调类型 `PFLT_DEFERRED_IO_WORKITEM_ROUTINE` 返回 `VOID`，末参 `Context` 标 `_In_opt_`。

工作项和 `Context` 的寿命由客户管理。投递失败没有这次回调，项可归还或留待再用。项在队期间不可释放或重投。不能假定 `#206` 返回后回调才开始。

**宿主静态路径。** `#13/#93` 从同一非分页 lookaside 取还工作项（`1A41B/1A0B2`）。`#206` 从 `RCX/RDX/R8/R9D` 和栈依次取五参，`EAX` 返状态。按下列顺序检查，失败均未入队：

1. 非 IRP 操作返 `STATUS_INVALID_PARAMETER_2`（`C00000F0`，`19E59 → 19FCC`）。
2. 分页 I/O 或当前 `IoGetTopLevelIrp()` 非空，返 `STATUS_FLT_NOT_SAFE_TO_POST_OPERATION`（`C01C0006`，`19E75 → 19FD7`）。
3. `19ECC/19EF4` 取 IRP 的 `ActivityId` 和 I/O 优先级。`19F0F` 对 `Data->Iopb->TargetInstance` 调 `FltObjectReference`，失败在 `19FD3` 原样返回。`19F30` 的 `STATUS_FLT_DELETING_OBJECT`（`C01C000B`）是 `FltpDbgStatus` 的预期值。

取到引用才保存实例和回调参数。`19F6A` 起，pre 给 IRP 标挂，post 跳过这一步。`19F9D` 按传入的 `QueueType` 调 `ExQueueWorkItem`，`#206` 返 `STATUS_SUCCESS`。

私有 `FltpProcessDeferredIoWorkItem`（`6A130`）先记住实例，尝试给工作线程设置 I/O 优先级和 `ActivityId`。`6A29A` 调普通客户例程，依次传原项、原 `Data`、原 `Context`。返回后清 `ActivityId`，按应用结果恢复优先级，`6A22A` 调 `FltObjectDereference` 还先前那份实例引用，无需再读项或 CBD。未见另取 CBD 引用或代客户完成 I/O。

**何时还项？** `6A1BD` 比较回调地址，等于 `#93` 才在 `6A1DB` 直调，普通回调后不自动还项。据此静态推断，已出队进入回调且确认无人再用时，可在回调内还项。若保留该项，须旧调用不再用它且新投递也符合条件才可复投。每次成功各持一份实例引用；新旧回调可能重叠，不能重复交还同一 I/O。未实测回调、复投并发或排空时序。

### 安全回调何时换线程，谁交还请求

**这里只看允许挂起的普通 IRP post。** 回卷经 `FltpProcessIoCompletion`（`6500`）、`FltpPerformPostCallbacksWorker`（`6800`）到客户的 post。由这个 post 决定是否调 [`FltDoCompletionProcessingWhenSafe`](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltdocompletionprocessingwhensafe)（`#74/15550`）。

**调用约定。** 依次传本次的 `Data`、`FltObjects`、可空的 `CompletionContext`、`Flags`，再传 `SafePostCallback` 和必填的输出指针 `RetPostOperationStatus`。原 post 须先检查返回的 `BOOLEAN`。`TRUE` 表示已调用或安排安全回调，原 post 返回第六参给出的 `FLT_POSTOP_CALLBACK_STATUS`；`FALSE` 时，原 post 自行收尾并返回 FINISHED。下文只看 FINISHED（`0`）和 MORE（`1`）。

按 [post 约定](https://learn.microsoft.com/en-us/windows-hardware/drivers/ifs/writing-postoperation-callback-routines)，普通非排空的 post-CREATE 已在发起线程、`PASSIVE_LEVEL`，通常无需调 `#74`。第四参 `Flags` 含 `FLTFL_POST_OPERATION_DRAINING` 时只做必要清理，返回 FINISHED，不能调 `#74` 或再挂起。此位与 `Data->Flags` 分开看。

**宿主静态路径。** 本节序号、私名和 RVA 只取 Windows AMD64 `fltMgr.sys 10.0.26100.9974`。`15580` 起按当前 IRQL 分流，未见按 CREATE 或排空位特判。三个出口各写一次输出：

| 入口所见 | `BOOLEAN` | 输出及处理 |
|---|---|---|
| 至多 `APC_LEVEL` | `TRUE` | 不先查挂起位。`155AE` 在当前 post 线程以原四参直调安全回调，`155B3` 原样写回其返回值。即使安全回调返 MORE，`#74` 也不代为投递工作。 |
| `DISPATCH_LEVEL`，有关联的非分页 IRP，以下两项至少满足一项：`Irp->PendingReturned` 非零，当前栈 `Control` 有 `SL_PENDING_RETURNED` | `TRUE` | 管理器接手，`1565B` 写 MORE。 |
| `DISPATCH_LEVEL`，无关联 IRP、属分页 I/O 或两处挂起标志均无 | `FALSE` | 不调安全回调，不投递。本样本在 `155F3` 也写 FINISHED。 |

**满额仍可接手。** `1564F` 以队列参数 `0` 调 `FltpQueueThrottledWorkItem`（`15700`）。[`ThrottledWorkCtrl` 的三行上限](#实例拆卸时哪些-post-只做清理)为 30、30、10。有名额在 `15816` 调 `ExQueueWorkItem`，满额先入 `PendingList`。不能假定原 post 返回后工作线程才开始。

系统工作线程按约定在 `PASSIVE_LEVEL` 执行。`FltpSafeCompletionWorker`（`67690`）调 `FltpGetBoundTransaction`（`676D4 → 10610`），在本次栈上重建 `FLT_RELATED_OBJECTS`。`6772B` 调安全回调，传原 `Data`、局部 `FltObjects`、原 `CompletionContext` 指针值和 `Flags=0`。客户须维持上下文有效，不能跨线程沿用原 `FltObjects` 地址。输出指针不传给工作线程。

**谁调 `FltCompletePendedPostOperation`（`#48/12740`）？** 安全回调返 FINISHED，直调时原 post 返回 FINISHED，无须 `#48`；换线程时由管理器在 `6773C` 对原 `Data` 调一次 `#48`。**安全回调自己返 MORE，直调和换线程都由客户另行安排一次 `#48`。** 工作线程收到 MORE 就跳过 `6773C`。

工作线程收到上述任一回值，均在 `67743` 调 `FltpDequeueThrottledWorkItem`（`196D0`）。有等待项就移交名额，否则减活动计数。交还请求后客户不再用借来的 `Data`。

**例（静态推演）。** 普通非分页 IRP 的 post 在 `DISPATCH_LEVEL`，`Flags=0`，`Irp->PendingReturned=0`，只有当前栈置了 `SL_PENDING_RETURNED`。`155FA → 15690` 仍放行，原 post 见 `TRUE / MORE` 就返 MORE。若安全回调返 FINISHED，只有工作线程调一次 `#48`，原 post 不另交还。

对照[延迟 I/O 工作项](#延迟-io-工作项入队后谁交还请求)：客户用 `#13` 分配，给 `#206` 指定队列、查 `NTSTATUS`，用 `#93` 归还。其工作例程为三参 `VOID`，挂起的 I/O 由客户交还。`#74` 的安全回调收四个 post 参数，只有需要投递时才用管理器的工作项。未见 `#74` 调用这三个入口或另查 `IoGetTopLevelIrp`。这里的“换线程”指交给系统工作线程，未实测线程标识和先后次序。

### 怎样申请操作状态通知，通知报告哪个值

**分三处看。** pre 调 [`FltRequestOperationStatusCallback`](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltrequestoperationstatuscallback)（宿主 `#225/1A5D0`），先查返回的 `NTSTATUS`。`STATUS_SUCCESS` 表示登记成功，申请失败就没有这笔通知。若这笔登记保留到实际下发，通知的 `OperationStatus` 报下层的直接返回值。I/O 终值看最后写回的 `IoStatus.Status` 和 `IoStatus.Information`；普通 post 看到的是传到本层时的结果。

**申请条件。** 只在 IRP 操作的 pre 中申请，排除 `IRP_MJ_CLOSE`。依次传必填的 `PFLT_CALLBACK_DATA Data`、`CallbackRoutine` 和可空的 `PVOID RequesterContext`。oplock 是常见用途，WDK 还举了目录变更通知，两者都可能关心 `STATUS_PENDING`；申请不限于这两类。

Learn 申请页的 Requirements 列出 IRQL 上限 `APC_LEVEL`。WDK `10.0.22621.0`、`10.0.26100.0` 的 `km/fltKernel.h`（`2587–2595`、`2593–2601`）对申请例程的 SAL 标注均为至多 `DISPATCH_LEVEL`。实际调用按较严的上限，至多 `APC_LEVEL`。

**通知例程** [`PFLT_GET_OPERATION_STATUS_CALLBACK`](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nc-fltkernel-pflt_get_operation_status_callback) 返回 `VOID`，按 `FLTAPI` 调用，由原线程在不高于 `APC_LEVEL` 时执行。四参依次是 `PCFLT_RELATED_OBJECTS FltObjects`、`PFLT_IO_PARAMETER_BLOCK IopbSnapshot`、`NTSTATUS OperationStatus` 和原 `PVOID RequesterContext`。客户须让上下文有效到通知返回，它与交给 post 的 `CompletionContext` 分开管理。

**申请失败。** 公开错误码见 [Learn 的返回值说明](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltrequestoperationstatuscallback#return-value)。下表按宿主 AMD64 `fltMgr.sys 10.0.26100.9974` 的检查顺序列出实际分支，均未登记。

| 宿主检查（起始 RVA） | 申请返回值 |
|---|---|
| `1A5DF`：非 IRP、已是 post 或主码为 CLOSE | `STATUS_INVALID_PARAMETER`（`C000000D`） |
| `1A60A`：没有有效的当前 pre 分派上下文，或未通过 `IoWithinStackLimits` 检查 | `STATUS_FLT_INTERNAL_ERROR`（`C01C000A`） |
| `1A633`：非分页记录分配失败 | `STATUS_INSUFFICIENT_RESOURCES`（`C000009A`） |
| `1A689`：未取得目标实例的 rundown 保护，退还记录 | `STATUS_FLT_DELETING_OBJECT`（`C01C000B`） |

**快照取申请时的值。** `1A657` 起按值复制整个 IOPB（本机 72 字节）。例如 SET 申请时 `InfoBuffer` 指向 P，随后[合法换成 Q 并标脏][modify]，快照里仍是 P。没有另存 P 指向的字节。对照[为 post 预留的副本](#每层留下什么)，后者在调用本层 pre 前就已取值。

**同一批逆序通知，每笔成功申请只通知一次。** `1A689` 起持有 `TargetInstance` 的保护，`TargetFileObject` 非空就取引用，保存例程和上下文，把记录插在表头。私有 `FltpProcessOperationStatusCallbacks`（`18EC0`）从表头逐项摘取，组装对象集，在 `18F6A` 调原例程。对象集和快照仅供当次借用。回调返回就放掉该项的文件引用和实例保护，归还记录。顺序只指同一分派的同一批。

| 本轮走向 | 还有登记时，怎样取 `OperationStatus` |
|---|---|
| 实际下发 | `FltpLegacyProcessingAfterPreCallbacksCompleted`（`BC70`）在 `BDD1` 调 `IofCallDriver`，`BDE2` 保存直接返回值，`C1DD` 用它通知。下层返 `STATUS_PENDING`（`0x103`）就报挂起，完成时不补报。不能从[本帧向上返回的挂起](#没有-post-的改名为何也会返回-status_pending)反推下层返回值。 |
| pre 首挂，向外返回挂起 | `BB9C` 返回 `0x103`，`FltpPassThroughInternal`（`AD40`）在 `AEC4` 内联通知 `0x103` 并清空本批。`FltCompletePendedPreOperation`（`#49`）续办时若又挂起，`D2E0` 只向新登记的一批报 `0x103`。 |
| pre 挂起，原线程同步等答 | `B786` 等 `#49` 在 `D2E7` 起交还决定并唤醒。仅凭客户返回 `FLT_PREOP_PENDING` 不发通知，恢复后按实际走向取值。 |
| 上层已申请，低层 pre 提前结束 | 低层填拒绝状态，返回 `FLT_PREOP_COMPLETE`，本帧不下发。`BF62` 先存 `Data->IoStatus.Status`，`BF89` 进入完成处理，回来后 `C20A` 用预存的拒绝状态通知，即使 post 已改报。枚举 `4` 和内部值 `0x001C0001` 只控制流程。 |

**普通 CREATE 例（宿主静态推演）。** 在已有目录中用 `FILE_OPEN` 打开缺失的文件，无重解析、排空或 pre 挂起。`FltpCreate`（`6EC00`）在 `6F27E` 起选同步处理，`6F2E5` 进入 `AD40`。高、低两层都已注册 post，先后在 pre（调用点 `B70E`）各申请一次，各得 `STATUS_SUCCESS`，都返回 WITH。

`6F2FB` 进入 `BC70`。设 `BDD1` 直接返 `STATUS_PENDING`，原包稍后以 `STATUS_OBJECT_NAME_NOT_FOUND / 0` 完成，两层都不改报。则 `C1DD` **先通知低层，再通知高层，两次都报挂起**。随后 `BEE0` 判断需等下层完成，走 `C1A0` 的等待路径。`BF25` 处理完成，低层、高层 post 依次看到缺名错误和计数 0。

普通非同步完成可在下层返回前经 `CF20 → CF40 → 6500 → 6800` 调到 post，不能据 post 已结束就释放仍待通知的上下文。[客体缺叶记录](#windows-客体实际记录了什么)只用于选取本例的 post 数值。宿主下层实际返回什么、通知次数、线程和 IRQL、等待是否阻塞及重入时序均待实测。

### 回调前怎样检查内核余栈

**宿主静态路径。** `fltMgr!DriverEntry` 在 `8419B` 把 `3B980` 处的阈值置为 `0x3000`。`FltpReadDriverParameters` 查询 `CallbackStackSwapThreshold`（`2A970`），成功才用读出的 32 位数值覆盖（`84CAE–84CF4`）。

下列四处调 `IoGetStackLimits`，用接收 `HighLimit` 的局部变量地址减去 `LowLimit` 估算余栈。达到阈值就直接调相应 Worker；低于阈值才调 `KeExpandKernelStackAndCalloutEx`（下表称 Ex），依次传相应 Callout、参数块地址、`0x6000`、`FALSE`、`NULL`。`0x6000` 是本次请求的大小。

| 入口 | 低于阈值时跳转 | 调 Ex | 失败回跳（普通路径） |
|---|---|---|---|
| `FltpPerformPreCallbacks` | `ACB7 → ACD2` | `ACF6` | `AD1B → ACB9` |
| `FltpPerformPostCallbacks` | `6477 → 6492` | `64B6` | `64DB → 6479` |
| `FltpPassThroughInternal`（pre） | `ADF2 → B0EE` | `B112` | `B137 → ADF8` |
| `FltpProcessIoCompletion`（post） | `6540 → 66C5` | `66E9` | `670E → 6546` |

`FltpPerformPreCallbacksCallout`（`1A800`）和 `FltpPerformPostCallbacksCallout`（`19E10`）分别调 pre、post Worker（`B190`、`6800`），将返回值写入参数块 `+0x8`。在 `FltpDbgStatus`（`8B30`）原样返回 Ex 状态的普通路径上，**Ex 成功才取该结果，失败则在当前线程直接调相应 Worker**。未实测生效阈值、余栈或所走分支。

**Dev90 私有路径（静审）**：以[同目录改名](FastFatIo.md#同目录改名同步-post-的结果从哪里来)为例。即使只有一层、无改参或挂起，pre 直接返回 `SYNCHRONIZE` 后仍有两处独立检查，均要求余栈至少 `0x2000`：

* **发送前**（`DiskLifecycle.c:2477`）：不足则未发，`SetJoinUnsent` 交 `Unsent`，仍欠同步 post。
* **已发、正常 post 前**（`DiskLifecycle.c:2844–2848`）：不足则 `RenamePostsBroken → SetJoinConflict`，交 `Stopped`，客户尚未收到 post，不能正常恢复完成。

两种[停点](FastFatIo.md#停在哪里谁还持有请求)都缺实际接手者。项目 i386、AMD64 普通内核栈总量分别为 `0x3000`、`0x6000`（`xdk/x86/ke.h:22,218–220`、`xdk/amd64/ke.h:23,184–186`），上游调用已占去一部分。

两端均未见上述扩栈接口（含非 Ex 版）的实现或有效导出（`ntoskrnl.spec:590` 为注释）。`MmGrowKernelStack` 依赖已有预留，工作者槽供另一线程使用。缺少从首个 pre 前到各检查点的栈消耗上界，只测一次余栈无法保证两处都通过。[累计 Dev125](FastFatIo.md#dev125-同步改名何时少一层调用) 只在特定入口改变调用 post 时仍在执行的函数数目。Dev126 同一重名例在发送、客户 post 和恢复前仍为 `6 / 3 / 4` 层，不能换算成余栈字节。[Dev120 的独立改动](FastFatIo.md#原线程调用-post-时还在执行哪些函数)另有自己的起点。

### 同步改名何时选定下接设备

**附加时记住下接关系，pre 前记住本层设备，临到下发才读它的下接指针。** 这是宿主 AMD64 映像的静态路径。取已经到达本帧的外来原 IRP：同步非警醒普通文件、非分页 SET、同目录类 10、不覆盖。当前栈、分派和卷记录指向同一本层设备。唯一 pre 直接答 `SYNCHRONIZE / NULL`，不标脏、不改参。取卷名称缓存关闭、无名称提供者、无特殊 FO 起点，分配和余栈充足，无挂答、取消、拆卸或重发。下文偏移和 RVA 均为十六进制。

1. **附加时。** `FltpFsControlMountVolume`（`6D4F0`）在 `6D544–6D55A` 取挂载栈的 `Vpb->RealDevice`。挂载成功后，`6D7CF → FltpGetFsDeviceObjectAfterMount`（`19CE0`）在 VPB 锁内引用当时的 `Disk->Vpb->DeviceObject`，作附加目标 T。`6D8CE → FltpAttachDeviceObject`（`67060`）在 `670DA–670F8` 调 `IoAttachDeviceToDeviceStackSafe(D, T, &E->AttachedToDeviceObject)`。D 是本层卷设备，E 是它的扩展。成功时输出槽 `E+8` 指向 D **正下方**的设备 Lower，不能凭 T 断定 Lower 就是 T。`6D939` 归还 T 的临时引用。枚举已有卷也可经 `4996C/499CC` 附加；写槽的内核实现未核。
2. **收到原 SET。** `FltpDispatch`（`C690`）经 `D+40 → E+50` 取卷 V，将 V 和原包交给栈上的 `_IRP_CALL_CTRL`（`C6CC–C6F4`）。`CAA4 → FltpAllocateIrpCtrlInternal`（`8F10`）先把 `V->DeviceObject` 存入 `_IRP_CTRL`（记作 K）的 `+68`（`942A/943A`）。外来 IRP 走 `9482 → 954B`，在 `9558` 存原包于 `K+30`。`955C → FltpMoveIrpToCallbackData`（`EC60`）取当前栈位置 S（`EC82`），`ECCB–ECD7` 用 `S+30` 的源 FO 填 `K+70`，用 `S+28` 的本层设备**覆盖 `K+68`**。另有 `S+18` 的目标父目录对象，对应 `ParentOfTarget`，本例为 NULL。
3. **pre 放行后。** `B70E` 得 SYNC，`B7C8 → B7ED` 跳过改参处理，`B815 → D98F–D9C7` 保存 NULL、置同步位 `8`。遍历结束，`C753 → FltpLegacyProcessingAfterPreCallbacksCompleted`（`BC70`）。`BCAD → 7070` 本例在 `708D–70A3` 早退。类 10 仍在 `C0C4` 调 `FltpInvalidateNameCachingAllFrames`（`71FE0`），卷标志 `0x20` 未置，成功返回（`7200F–72016`）。`C0AE` 留下的是设备字段的**地址**，`C0E5 → BD5C` 才从该处取 D。`BE81–BEDB` 复制当前栈位置的前 `0x38` 字节并装同步完成例程。真正的调用参数见下表。

| 指令位置 | 下发前的取值 |
|---|---|
| `BDC6` | `RCX = [RSI+40]`，由 D 取 E |
| `BDCA` | `RDX = RBP`，仍是这次改名的原 IRP |
| `BDCD` | `RCX = [RCX+8]`，取 Lower |
| `BDD1` | `IofCallDriver(Lower, Irp)`，导入槽 `44518`，本例一次 |

因此，不能用复制到下一栈位置的 `DeviceObject` 代替第一参。这里未见 pre 前按包另存并引用 Lower，也未见放行后从 FO、目标名或当前挂载重新选栈。改目标实例另有写 `K+68` 的路径（`FltpProcessDirtyData`，`13130` 内 `1352E–1353D`）；[置 Dirty](#同步改名只标-dirty-或原址改字)本身不能证明换过目标。

#### 哪一份保护跨过了下发

* **卷与实例的关系。** `FltpCreateVolumeDeviceObject`（`66850`）和 `FltpInitVolume`（`66A20`）把同一帧写到 `E+10`、`V+68`，`E+50` 指 V，`V+40` 指 D；`V+48` 另存并引用非空磁盘设备（`668E7–6695D/66B35–66B45/66E7D–66E8B`）。`67155 → FltpLinkVolume`（`67260`）将卷接入帧。`FltpInitInstance`（`5A5B0`）成功时，实例 I 引用卷和过滤器，存于 `I+40/+48`（`5A9E2–5AA3C`，对象保护见 `5E0F/5E19`）。
* **操作的两份保护。** `FltpPerformPreCallbacksWorker`（`B190`）从该卷回调链取 I（`B201/B24D/B2C0`）。共享锁内在 `B378–B3B9` 对 `I+38` 的 `OperationRundownRef` 一次取两份，放锁后才调客户。预留的完成节点存回调节点和本层 `0x48` 字节的 IOPB 浅副本（`B50E/B55E–B5E5`）。`BA08 → FltpLinkCompletionNodeToInstance`（`DDE0`）见未标删，挂入 `ActiveList`（`DE89/DEBA/DF24–DF47`）。取后继时还一份（`BA69/BA74 → BB32–BB39`），另一份随节点跨过下发。
* **正常完成。** `FltpSynchronizedOperationCompletion`（`13100`）通知并截停；仅下层派发返 `103` 才在 `C1A0` [等完成](#取消位会阻止改名下发吗)。`BF25 → FltpPassThroughCompletionWorker`（`CF40`）取原包实交的状态和全宽计数（`CF6C–CF79`）。`FltpPerformPostCallbacksWorker`（`6800`）确认未排空、摘链放锁（`69AF–6AB9`），再由保存的回调节点取 I，恢复本层副本和 FO，**这时**才由 `I->Volume->DeviceObject` 重写 `K+68`（`6AC8–6AEE`）。假设下层交 `0 / 0` 或重名 `C0000035 / 0`，两例都在 pre 线程调一次 post，同一 Data、本层对象、NULL、标志 0（`6B64–6B88/6CE8–6CFF`）。直接 FINISHED 后在 `6E0E → 6E28–6E41` 还第二份并退节点；若不改报，`655D–6580` 写回原结果，`6298/62C1/62CD` 恢复完成一次并返该状态。计数 0 取作例值，最后的清零条件见[本帧完成](#同步改名在本帧完成)。文件系统如何裁决、用户最终读到什么，仍须各自取证。

**保护的界限。** 还完操作保护后，`629F → FltpFreeIrpCtrl`（`72C0`）仍经设备扩展取帧（`72CE–72F3`）。实例初始化时另有 `5ACD1 → FltpIsVolumeDetached`（`18A50`），`18A69–18AC8` 比较本层设备的栈底与磁盘当前 VPB 所指设备。在上述 pre 到下发之间未见逐包核 `Disk->Vpb == FileObject->Vpb`。未证每包另持帧引用、挂载被冻结或换 VPB 后原下接仍可用。[实例排空](#哪些完成节点可以直接清理)可先通知独立副本；[设备脱离](#卷设备脱离时谁拆实例)也另有时序。不能据这条正常路径替[项目中已答 SYNC 却未发的原包](FastFatIo.md#dev123-答应同步后仍未发出的改名)指定去向或终值。

### 同步改名在本帧完成

**仅据宿主静态推演**：同帧普通外来 SET（`0x06`）、`FileRenameInformation`（类 10）。假定主码和类不变，节点就绪，无先前异步移交、拆卸、重发或取消竞争。原线程指执行高层 H.pre 的分派线程，不能从 `Data->Thread` 或同步 FO 推定。

1. **H.pre 直接 SYNCHRONIZE**。`EE5B–EE7B` 从系统缓冲取 `InfoBuffer`。先存 H 入参，`D98F–D9C7` 留上下文并置同步位。
2. **低层 L 拒绝**。L.pre 填 `STATUS_ACCESS_DENIED / 0` 并 COMPLETE；也可先 PENDING，再由持有者填同一 CBD、调 `#49` 交还 `COMPLETE, NULL`。挂起时 `B774` 见 L.pre 前同步位已置，原线程等答。交还时 `D23B` 见该位仍在，答复者保存决定和上下文、通知事件，原线程在 `B78B–B79C` 接回。两路汇于 `B7C1`。若 L 预留了节点，`D9CC–D9ED` 只退该节点。L 无 post，更低层不进 pre。
3. **零下发**。`D9CF` 选的 `STATUS_FLT_IO_COMPLETE`（`0x001C0001`）令 pre 工作函数停止下行，实际错误仍在 CBD。`BD43/BD46 → BF51` 绕过 `BDD1` 的 `IofCallDriver` 和下层完成例程；`BF5B` 置私有位 `0x80`，`BF89 → CF40` 在 `CF68` 防止 IRP 旧值覆盖 CBD。
4. **H.post → 本帧一次完成**。`6500 → 6800` 逆序回卷。H 在原线程收到本层入参、上下文、当前结果和第四参 `0`，返回 FINISHED。`655D–6580` 写回最终状态、全宽计数。完成工作函数可返 `0`。分派返回 `6298` 保存的状态，H 不改即 `0xC0000022`。`BE76/C117` 两次清原栈 `Control` 中的 `SL_PENDING_RETURNED`，不清 `Irp->PendingReturned`。`C120 → 6280 → 62C1` 调一次 `IofCompleteRequest`。

**最后一次写回**：`62A9–62B3/6356–6369` 仅当最终状态为 `NT_ERROR` 且当时 **IRP** 带 `IRP_INPUT_OPERATION`（`0x40`）才在 `6361` 清整个 `Information`。警告不触发。未证普通改名带该位，结论止于交回 I/O 管理器。项目的[本地拒绝](FastFatIo.md#低层拒绝改名)另有准入和用户结果规则。

H.post 若返回 MORE，原线程在 `C214/C21C` 等 `#48` 退节点并唤醒，再从 `C224` 继续剩余 post，不重调 H。无同步承诺时，L 直接 COMPLETE 仍可本帧完成，[L.pre 先挂起](#首挂改名由谁续办)则原分派返 `STATUS_PENDING`，由答复者续办。未下发也可处理名称缓存，对照[改名下发前的处理](#没有-post-的改名为何也会返回-status_pending)。

### 成功截停改名与 Verifier

上例中的 `STATUS_FLT_IO_COMPLETE` 控制管理器停止下行，客户给出的终态是拒绝。若客户改填成功，**`COMPLETE` 只说明本层停止下行，不能证明底层已完成改名**。上层仍可能编辑结果。

以类 10 为例，`SUCCESS_NO_CALLBACK`、`SUCCESS_WITH_CALLBACK`、`SYNCHRONIZE` 都只决定后续处理。直接或挂起后交 `COMPLETE`，完成层须给终态，不能填 `STATUS_PENDING` 或 `STATUS_FLT_DISALLOW_FAST_IO`，完成上下文须空；原请求不再下发。即使上层收到 `STATUS_SUCCESS / 0`，也须另核同一文件的前后名称。`Information` 是与请求有关的指针宽计数，不能据此要求每次改名成功都为零。上层 post [改报失败][failpost]也不会自动撤销已经发生的改名。

宿主 `10.0.26100.9974` 的 `FltpvVerifyPreOperationStatus`（RVA `7BED6–7BF79`，检查见 `7BF02–7BF5C`）按文件信息类减 10 取位。掩码 `0x4080000000000003` 的置位索引是 `0、1、55、62`，对应十进制类 **10、11、65、72**。非名称提供者成功截停这些类时，Verifier 可报告 `0x3C`。这是宿主静态分支；未观测实际触发，不能推出零售版必改返回码，也不能推出任意成功值都获准。

对照项目的[两种本地成功](FastFatIo.md#本地完成能证明改名吗)：Dev110 直接答复可有上层 post；Dev111 至 Dev117 首次挂起答复成功要求待调链为空。[累计 Dev118](FastFatIo.md#dev118-首挂成功后哪些层收到-post) 允许首挂 `COMPLETE / NULL`、`STATUS_SUCCESS / 0` 后由工作者还普通上层 post，仍是零下发。另有[原 Dev111 的独立旁支](FastFatIo.md#首挂成功还欠上层-post)。下节的缓存次序只取 Windows 放行路径。

### 没有 post 的改名为何也会返回 STATUS_PENDING

**`SUCCESS_NO_CALLBACK` 只免去本层 post。** 即使各层都不收 post，FltMgr 也可能为恢复名称缓存而安装 IRP 完成例程。

仅据宿主静态推演：单帧普通外来 SET（非生成 IRP，`FileRenameInformation`，类 10）。pre 逐层放行到底，无改参、同步承诺、先行挂起或重发。同步 FO 不能代替[同步承诺](#谁继续请求谁收到完成)。

`AD63` 在 pre 前置原栈 `Control` 的 `SL_PENDING_RETURNED`。放行后 `C753 → BC70`，下发前在 `C0C4` 调 `FltpInvalidateNameCachingAllFrames`：

* 帧 0 附加时，`IoGetDeviceAttachmentBaseRef` 返回的设备与 `AttachedToDeviceObject` 相同，`67409` 可置卷 `Flags` 的 `0x20`，启用名称缓存。
* 卷未启用，或启用后取流控制块遇 `STATUS_NOT_SUPPORTED`，失效例程均可直接成功，不新置 `_IRP_CTRL.Flags` 的 `0x10`。通常按需查标准信息，暂停文件流或卷的名称缓存，在 `6A9F3` 置该位。缓存处理失败可转[本帧完成](#同步改名在本帧完成)。

| 正常下发（`BDD1`） | 本帧怎样处理 | 分派返回 |
|---|---|---|
| 有普通 post（WITH 或仅 post） | `BD75` 复制到下一栈位，安装完成例程 | `STATUS_PENDING`（`0x103`） |
| 无 post，`_IRP_CTRL.Flags & 0x1000518` 非零（仅 `0x10` 就够） | `BE34 → BD75`，同样安装 | `STATUS_PENDING` |
| 无 post，上式为零 | `BE4C–BE65` 清原栈标记、跳栈、释放控制块 | 原样传回下层返回值 |

前两路即使下层内联完成，也经 `BDF7/BDFA → BE6F` 返回挂起。不能据此判断改名成败。

`D14B–D172` 见私有位 `0x10`，在 `D17A` 回卷前按 IRP 完成状态恢复缓存。正常取回文件流控制块后，只有 `NT_SUCCESS` 才调 `PurgeStreamNameCache`（`64D26`）；成功和失败均恢复该流的名称缓存（`64D44`）、清私有位（`64D99`）。

### 取消位会阻止改名下发吗

**在这条普通路径上，固定 pre 的直接答复后，`Irp->Cancel` 为 0 和为 1 的两组独立输入都在 `BDD1` 下发各自的原 IRP，每组一次。** 这是 AMD64 `fltMgr.sys 10.0.26100.9974` 的静态分支比较。固定一个已进入并直接返回的 pre，原始 UserMode、同步普通文件、非生成非分页 SET、类 10。客户不是名称提供者，目标、IOPB、缓冲、Dirty 和 IOSB 不变，上下文 NULL。无先前挂起、取消例程、拆卸、重发或其他客户义务。先取名称缓存关闭、无额外完成任务，比较至交给下层前只有取消字节不同的两种输入。

| pre 交还 | `Cancel=0` | `Cancel=1` | 本帧在下发前后做什么 |
|---|---|---|---|
| `SYNCHRONIZE`（SYNC），已登记 post | `BDD1`，位 0 | `BDD1`，位 1 | `BE81` 起装成功、失败、取消都通知的完成例程。截住完成，由 pre 线程调一次正常 post，按最终结果恢复完成 |
| `SUCCESS_NO_CALLBACK`（NO） | `BDD1`，位 0 | `BDD1`，位 1 | `BE4C` 起清原栈挂起标记、跳栈，原样返回下层派发值，无本层 post |

**取消位只反映读取时的电平。** `FltIsIoCanceled`（`#165`）在 `198AD` 读原 IRP `+0x44` 的一字节。分开看 `CancelRoutine`（`+0x68`）、`PendingReturned`（`+0x41`）和 `IoStatus.Status / Information`（`+0x30 / +0x38`）。清栈位里的挂起标记、递增 `CurrentLocation`（`+0x43`）或安装下一栈的完成例程，都不会清掉该取消位。主动请求取消另有 `FltCancelIo → IoCancelIrp`（`2104`）。仅凭位值无法判断谁请求过取消、是否调用了例程或下层如何处理。

**若进入本帧时已经是 1 呢？** 另取已经投递、实例在链、分配正常、无特殊 FO 起点上下文的普通路径。`CAA4 → 954B–955C` 绑定原包，`EC6A–ECD7/EE5B–EE7B` 取栈和缓冲，未把 Cancel 复制到 IOPB。`ADFB → B190` 选层，`B5F4` 预置 NULL，仍可到 `B70E` 调 pre。若客户照上表直接放行且位未变，仍可带 1 发送。这个比较不保证更上游一定投递，也不能由交还时的 1 断定是在 pre 内置位。

**何时等，等什么。** `BC9F` 取原包，`C0C4` 处理名称缓存，两路均在 `BDD1` 调下接设备。只有本例的 SYNC 会因下层返回 `STATUS_PENDING` 走 `C1A0`。这时原 SET 已提交，与 `B786` 等 pre 答复的时点不同。NO 即使交回 `0x103` 也不在这里等。

1. `FltpCancellableWaitForIo`（`DD50`）在 `DD6A` 把事件、空超时和原包交给 `FsRtlCancellableWaitForSingleObject`。从 `Cancel=1` 推不出这次等待的返回值。
2. 等待返回 `STATUS_CANCELLED` 或 `STATUS_THREAD_IS_TERMINATING` 才在 `DD9C` 尝试 `IoCancelIrp`。不据其布尔返回值结案；`DDBC` 再以 KernelMode、非警醒、无超时等事件。取消尝试不保证事件会来。助手将取消转成 0，线程终止值原样带出；这里 `C1A5` 汇入 `BEFD`，两者都不代写 IOSB。
3. 下层完成时，`FltpSynchronizedOperationCompletion`（`13100`）在 `1310D` 通知事件并返回 `STATUS_MORE_PROCESSING_REQUIRED` 截留原包。通知可早于派发返回。非挂起返回跳过上述等待，两路都由原 pre 线程在 `BF25` 处理完成，`CF68` 后取原 IRP 的实际结果。若 post 直接 FINISHED 且不改报，`62C1` 恢复完成一次。下层可以交回成功，也可以交回 `STATUS_CANCELLED`；位仍为 1 不会自动把前者改成后者。

**名称缓存另有三种影响。** 有[缓存恢复任务](#没有-post-的改名为何也会返回-status_pending)时，NO 也会装完成钩并固定返挂起。失效处理失败（`C0EB → BF51`）可在发前截停原 SET，SYNC 仍须回卷；若标准信息辅助查询返回取消，错误可来自另一个请求。名称提供者还有一条不同路径：`B8C4` 把 `0xC0000120` 当作缓存恢复参数，那里没有给原 SET 写取消终态。

**同是 `C0000120`，先查来源。** `FltClearCancelCompletion` 换出空指针时可返回此值（`2169/2172`）；发前[标准链接查询](#标准链接查询何时改查类-5)若交回此错，不在转查类 5 的集合内，可使原 SET 尚未发就报错；原 SET 也可由下层真正完成为此错。反过来，原 SET 带 1 而成功时，正常 post 仍有机会[另查改后名称](#改名后谁另发查名请求)。这些都是分支条件，未测实际卷、取消竞争、例程执行或等待进展。

**对照 ReactOS 私有入口。** Dev117 仍按[严格条件](FastFatIo.md#同步改名遇到取消)复核原包（Dev117 `DiskLifecycle.c:2397–2406,2544–2552,2612–2622,4361`）。[累计 Dev119](FastFatIo.md#dev119-原包带取消位怎样下发) 要求首检与临调均干净，才可能在单层直接答复后带 1 发送。SYNC 已承诺 post，遍历末见 1、提交前清回 0 仍拒发；Windows 上述分支未见这种历史检查。[准备前交还](FastFatIo.md#第一次准备前就见到取消)和[直接答复后带位下发](FastFatIo.md#直接答复后带取消位下发)的旧旁支各有自己的父本。[累计 Dev122](FastFatIo.md#dev122-第一次准备前谁还能下发) 在首次准备前见 `1 / NULL`，实还预约、复验原输入、退清后可由原调用方透传，不调 pre。这里的 Windows 样本仍可在 `B70E` 调 pre。

### 首挂改名由谁续办

**没有在先的同步承诺，早答和晚答都由调用 `FltCompletePendedPreOperation` 的线程续办。原 `FltpDispatch` 返回 `STATUS_PENDING`（`0x103`）。** 这里只据宿主 AMD64 静态推演。取已投递的外来 SET，类 10，UserMode、普通同步非警醒文件。同帧只有一个有效 pre，返回 `PENDING / NULL`，合法移交后用原 CBD 答一次。分配正常、余栈足，卷未开名称缓存。排除特殊 FO 起点、Dirty、改参、其他 post、取消例程、操作状态通知、名称提供者、事务、拆卸、重发及跟踪或 Verifier 干预。固定答复，分别取交还时原包 `Cancel=0`、`1`，至本帧交出前无其他写入。

1. **标挂早于 pre。** `FltpPassThroughInternal` 在 `AD54–AD63` 给当前栈位的 `Control` 置 `SL_PENDING_RETURNED`。不能由此推定 `Irp->PendingReturned` 或 `Irp->Cancel` 已置。类 10 绕过 `AF9A/AFB2` 的自动同步，FO 同步和 UserMode 本身不置 `_IRP_CTRL.Flags` 的 `0x8`。
2. **原分派看调用前的值。** `FltpPerformPreCallbacksWorker` 在 `B5ED/B5F0` 保存 Flags 和 `PendingCallbackNode`，`B70E` 调 pre。返回 `2` 后，`B774` 检查先存的 Flags 中的 `0x8`，位清就到 `BB9C` 取 `103`。通知链空，`AE02–AE12` 绕过 `AF1B`，原栈上的 `_IRP_CALL_CTRL` 没有 `ICCFL_DO_LEGACY_PROCESSING`。`C745 → C7A3 → C858 → C76F` 保留 `103`，不在 `C753` 再办一次。早答在原分派退出前，可早于 `B774`，甚至原分派返回前就完成；晚答在原分派退出后。这里不要求同线程重入，交还后客户不能再用 CBD。
3. **答复线程看当前值。** `#49` 在 `D1CA` 由 `Data−0xE8` 找回 `_IRP_CTRL`，另建栈上的 `_IRP_CALL_CTRL`。`D237–D23D` 见同步位仍清，`D271` 调 `FltpInternalCompletePendedPreOperation`（`D3E0`），从挂起节点接手，`D484` 解释决定。两种答复都经 `D287/D290` 调 `FltpLegacyProcessingAfterPreCallbacksCompleted`（`BC70`），第三参为 1。直接答复由原分派在 `C749/C753` 传 0。

| 决定 | 取消字节为 0 或 1 时，谁处理原包 | 栈位和返回 |
|---|---|---|
| 挂起后答 `NO / NULL`，不改 IOSB | 答复线程带原位在 `BDD1` 发一次，无本帧完成钩 | 保留本栈标记，复制到下一栈位；下层内联完成也在 `BE6F` 内部返 `103` |
| 挂起后答 `COMPLETE / NULL`，先填 `STATUS_ACCESS_DENIED / 0` | 答复线程零下发，在 `BFE7` 以 `C0000022 / 0` 完成一次，无 post | `BFC0` 绕过 `BFC7` 清标记的指令，内部可返拒绝 |
| 对照：直接答 `NO / NULL` | 原分派线程带原位在 `BDD1` 发一次，无本帧完成钩 | `BE4C–BE58` 清本栈标记、跳栈，原样传回下层派发值 |

**同是 NO，为什么这次要复制栈位？** 挂答 NO 时 `D588` 置 `ICCFL_SKIP_STARTING_NODE`，`D5A1 → B253–B25B` 从后继继续，不重调本层。两条 NO 都经过 `C0C4`，缓存处理成功，无节点且 `_IRP_CTRL.Flags & 0x1000518` 为零。此时 `BE41/BE46` 才由第三参分路。非零转 `C1AA`，把当前栈位前 `0x38` 字节复制到低 `0x48` 的下一栈位，`C1D2` 清下一栈位的 `Control`。两路都在 `BE65` 释放控制块，保留外来 IRP。挂答时 `BDF7/BDFA → BE6F` 的返回值只在内部使用；`#49` 是 `VOID`。

**拒绝如何保留原错？** `D9CF` 的 `STATUS_FLT_IO_COMPLETE` 只令下行停止。`BD46 → BF51` 跳过缓存失效和下发，`BF5B` 置私有位 `0x80`，`FltpPassThroughCompletionWorker` 在 `CF68/CF6A` 跳过旧 IRP 结果。`FltpProcessIoCompletion` 在 `655D–6580` 写回客户的整对结果，`BFE7` 调 `IofCompleteRequest`。上述两种挂答都不因取消位改写决定，均不走 `B786` 等答或 `C1A0` 等下层完成。`IofCallDriver` 本身仍可耗时；这里不能推定下层结果、I/O 管理器是否等待或用户所见终值。

**另例：同帧先有上层 H 直接 `SYNC / NULL`。** H 已登记 post 且有节点，`D98F–D9C7` 置同步位。低层 L 才挂起。`Cancel` 为 0 或 1 时，无论放行还是拒绝，`#49` 都不走 `D271`，只在 `D2E7/D2F7` 存 `PendingStatus`（NO 为 1、COMPLETE 为 4）和空 `PendingCallbackContext`，`D303` 通知 `_IRP_CTRL.SyncEvent`（`+0x18`）。原 pre 线程走 `B786` 等决定，早通知可保留，未必阻塞；晚答指进入等待后才答，此时原分派仍在。`B78B–B79C` 取答，`C753` 传 0 续办，`BE76` 清原栈标记。

* **L 答 NO**：原线程装 `FltpSynchronizedOperationCompletion`，发一次，`1310D` 通知并截停。下层派发返 `103` 才另走 `C1A0`，否则 `BEF1` 清事件。`BF25/CF6C` 取真实完成结果。
* **L 拒绝**：零下发，只等答复，保留 CBD 的拒绝。

两路都由原线程调 H.post。设它直接 FINISHED 且不改报，`FltpSynchronizeIoCleanup` 在 `6298` 保存终态，`62C1` 完成一次，原分派返回终态，拒绝时为 `C0000022`。

两处等待都用 [FltpCancellableWaitForIo](#取消位会阻止改名下发吗)。只有等待返回取消或线程终止才尝试 `IoCancelIrp`，随后仍等相应事件。位值本身不能证明等过、等到或取消成功，`B78B/C1A5` 也不用等待返回值改 IOSB。项目的[首挂工作者与停点](FastFatIo.md#预约归还与原包消费)另有检查。

### 标准链接查询何时改查类 5

**宿主静态路径。** 改名前，`6A936` 按需调 `FltpSetStreamListStandardInformationFlags`。取得实例引用时走 `QueryStandardLinkInformationFromInstance`（`615FB → 61780`），找不到可用实例时可走 `QueryStandardLinkInformation`（`6143B → 61650`）。

两路都看卷 `Flags`（`+0x38`）的 `VOLFL_STANDARD_LINK_NOT_SUPPORTED`（`0x80`）。已置位就直接查 `FileStandardInformation`（类 5，24 B）；否则先查 `FileStandardLinkInformation`（类 54，12 B，`617EB/616B6`）。

类 54 仅遇 `STATUS_NOT_IMPLEMENTED`（`C0000002`）、`STATUS_INVALID_INFO_CLASS`（`C0000003`）、`STATUS_INVALID_PARAMETER`（`C000000D`）、`STATUS_INVALID_DEVICE_REQUEST`（`C0000010`）、`STATUS_NOT_SUPPORTED`（`C00000BB`）或 `STATUS_INTERNAL_ERROR`（`C00000E5`）才置卷位（`61831/616F4`），转查类 5。另在 `6A89A`，`STATUS_NOT_SUPPORTED` 来自取流控制块，失效例程直接返回成功。

类 5 分别用自有 CBD 同步查询（`6184D–618BC`）或调 `FltpQueryInformationFile`（`6171E`）。成功后用 `NumberOfLinks` 同填 `NumberOfAccessibleLinks` 和 `TotalNumberOfLinks`，带回 `DeletePending`、`Directory`。项目正式 115 的原生 FAT 配置下，公开 `FltQueryInformationFile` 只接类 5（`InstanceContext.c:1083–1099`）。

## 每层留下什么

**公开约定。** [合法改参数][modify]须用 [`FltSetCallbackDataDirty`][dirty] 通知管理器。只改 [`IoStatus`][cbd] 无需标脏，但写入时机受限：pre 仅在即将返回 COMPLETE 时可改，正常 post 仅在即将返回 `FLT_POSTOP_FINISHED_PROCESSING` 时可改。**返回 NO、WITH、SYNC 或 PENDING 的 pre 都不能改 `Status` 或 `Information`。**

**标志和内容分开看。** 宿主 Set（`19020`）置 CBD `Flags` 的 bit 31；[`FltClearCallbackDataDirty`][clear]（`1A400`）清位，[`FltIsCallbackDataDirty`][isdirty]（`12B10`）读当前位。仅置位也能读到真；清位不会恢复参数、缓冲内容或状态。下列副本布局和清位时点是版本观察。项目从 [Dev113](FastFatIo.md#dev112-至-dev117-的六步改动) 起只为单层直接 NO 增加了同值标脏的放行条件。另见 [Dev123 同步放行](FastFatIo.md#dev123-只标脏再直接要求同步)和 [Dev124 客户直接拒绝](FastFatIo.md#dev124-标脏后直接拒绝改名)，两者对结果来源的要求不同。

两版 `_COMPLETION_NODE` 长 `0x80`，含 `InstanceLink +0x10`、`InstanceTrackingList +0x20`、`Context +0x28`、`DataSnapshot +0x30` 和 `Flags +0x78`。

* **下行**：各层共用 `Data`（`B3C5/B689`）。预留了完成节点时，pre 前浅拷贝入层 IOPB 到 `DataSnapshot`（`B478/B5A7`，`0x48` 字节）。`B7C1–B823`、`1330D–133BB` 处理 Dirty 和目标更新，`B81A` 清公开 Dirty 位。
* **回卷**：`6AD8` 令 `Data->Iopb` 指向本层副本，`6B64–6B8C` 构造关联对象。`6CF1–6CFF` 传同一 `Data`、本层对象和上下文、第四参 `0`。`IoStatus` 随 CBD 上传，post 不逐层清 Dirty。

**改参影响排空**：节点 `Flags` 的 `0x8` 阻止直接清理，与控制块同步位分开。装载时建参数偏移表（`85364 | 8D3C0`、`854A4 | 8D500`），不能按磁盘零值解释。`FltpProcessDirtyData`（`13130 | 1A210`）有节点且两侧解析成功才比缓冲地址，判异时置节点位（`13432 | 1A512`）。主码不变时 CREATE 比 `EaBuffer`，SET 比 `InfoBuffer`，均在 IOPB `+0x38`。读写另有 MDL 分支。

例：SET 的 FO、缓冲在高层从 A、P 合法改为 B、Q 并标脏，下层 pre/post 可见 B、Q，高层 post 仍见 A、P。完成时可恢复指针（`70EC–70EE/71A3–71B0`），无法还原整个栈或 P 内被改的字节。

`CompletionContext` 只连接本次、本实例的 pre/post。`FilterContext[4]` 与排队字段共用存储，只在本过滤器处理或合法挂起期间使用。跨 I/O 状态按对象选上下文。

### 只标 Dirty 就返回 NO，会怎样

**仅调用 Set 会触发同值写回，本身不拦截改名、不增加客户 post，也不强制挂起。** 以下只据 AMD64 `fltMgr.sys 10.0.26100.9974` 静态推演。取单帧、同步普通文件的外来 SET IRP（类 10）。只有一个非名称提供者的 pre，直接返回 `SUCCESS_NO_CALLBACK, NULL`。固定 FO、实例、IOPB、原缓冲内容和 `IoStatus`，入口 Dirty 为零，无先前挂起、同步承诺或已缓存节点，除名称缓存外无其他完成任务。分两组比较：只登记 pre 且未预留节点，或另登记 post 且已预留节点（`B50E–B5E5`）。

| 观察点 | 从未标脏 | 仅 Set | 同次 Set → Clear |
|---|---|---|---|
| 回调内读 Dirty；交还时 `CBD.Flags` | `0`；`0x9` | `0 → 1`；`0x80000009` | `0 → 1 → 0`；`0x9` |
| `B7C1` 检查，无预留节点 | 跳过脏数据处理 | 跳过缓冲比较，仍比 FO 和实例 | 同未标 |
| 有预留节点，仍交 NO | 暂存节点，遍历末退槽 | 比缓冲地址，处理 NO 时立即退槽 | 同未标 |
| 下发前 `BCAD → 7070` | 早退 | 重写当前栈参数、目标、IRP 标志和系统缓冲指针 | 早退 |

`FltpProcessDirtyData`（`B7E1 → 13130`）先清 `_IRP_CTRL.Flags` 中初始置位的 `0x4`（`95C0/1316A`），再看节点。有节点且两侧解析成功才比 `InfoBuffer` 地址，不比文件名字节（`1317B,132CB–132DA,1330D–13348`）。`FltpHandlePreCallbackReturnStatus` 在 `D940` 仍看得到公开位：已预留时，未标和同次清位走 `D948–D95C → BAD7–BAE3`，仅 Set 走 `D95E–D961 → D9F6`。`B81A` 清公开位，不恢复私有 `0x4`。遍历结束三路均无待调 post。

`FltpMoveCallbackDataToIrp`（`7070`）下行见 `0x4` 就返回；清位后即使值相同也写回，未复制缓冲内容（`708D–70A3,70E0–713E,71AC`）。若装了完成例程，`6596` 再调它时三路都先合并 IRP 标志，仅 Set 再写系统缓冲指针（`70AF–70C5,71A3–71AC`）。

**分派看[名称缓存恢复](#没有-post-的改名为何也会返回-status_pending)。** 只看上述私有位和缓存位，`BE34` 重读 `_IRP_CTRL.Flags`，掩码 `0x1000518` 不含 `0x4`。若 `6A9F3` 置 `0x10`，三列分别为 `0x14 / 0x10 / 0x14`，都装 `FltpPassThroughCompletion`（`CF20`），下层内联返回 0 也报 `STATUS_PENDING`（`0x103`）。若失效成功且无恢复任务，三列为 `0x4 / 0 / 0x4`，都跳栈，原样传回下层返回值（如 0 或 `0x103`）。缓存失效处理失败则可在本帧完成，目标 SET 不下发。SET 参数表项（`3C870`）据 `FltpBuildParameterOffsetTable`（`85364`）的初始化逻辑推得；未采样运行时表，也未观察实际卷走哪一支。

### 同步改名只标 Dirty 或原址改字

**仅 Set，值没变，也会写回。** 改用单层直接 `SYNCHRONIZE / NULL`，已登记 post。以下只据宿主 AMD64 静态推演。取单帧、外来的类 10 原 IRP、普通同步文件、同目录、无目标父 FO 和根句柄。无名称提供者、先前挂答、取消、事务或其他客户，目标 FO、地址、长度和 IOSB 不动。先取缓存处理成功、下层不换缓冲也不改其内容、正常 post 直接 FINISHED。

**两份 `ReplaceIfExists` 从哪里来。** `EE5B–EE7B` 将当前栈 `+0x08` 起的 32 B 参数搬到工作 IOPB `+0x18`。栈 `+0x20` 的覆盖字节落在 IOPB `+0x30`。另从 IRP `+0x18` 取 `SystemBuffer` 地址 P，填 IOPB `+0x38` 的 `InfoBuffer`。P 的首字节也是覆盖位。`B50E–B5E5` 在 pre 前存本层 IOPB，节点 `+0x60` 存入层覆盖位，`+0x68` 存 P。没有随指针再存一份名字。

设入口两位都为 0，目标叶 `n=NEW0001`。每行从原输入另起；改叶只在 P 内把最后一个 WCHAR 改成 `2`，得 `m=NEW0002`。下表依次读 **栈或 IOPB 的覆盖位 / P 首字节 / P 中的目标叶**。下层看 `BDD1` 交出的下一栈和原包，本层 post 看 `6AD8` 恢复的浅副本和 P 当时的字节。

| 本次 pre 只做这一项 | 未标 Dirty 时下层见 | 交还时 Dirty 为 1，下层见 | 两种情况下本层 post 均见 |
|---|---|---|---|
| 不改任何值 | `0/0/n` | `0/0/n` | `0/0/n` |
| 原址改叶 | `0/0/m` | `0/0/m` | `0/0/m` |
| 只把 P 首字节改 1 | `0/1/n` | `0/1/n` | `0/1/n` |
| 只把工作 IOPB 覆盖位改 1 | `0/0/n` | `1/0/n` | `0/0/n` |
| 两处覆盖位都改 1 | `0/1/n` | `1/1/n` | `0/1/n` |

1. **pre 交还。** 仅 Set 时 CBD `Flags=0x80000009`。`B7C1 → B7E1 → 1316A` 清控制块的 `0x4`。`132CB–132E9` 比较两槽中的指针，均为 P，不因原址改字置节点 `0x8`。`D98F–D9C7` 另置控制块 `0x8` 记同步承诺，`B81A` 清公开 Dirty。未标时保留 `0x4`，同步承诺照记。
2. **下行。** `BCAD → 7070` 见 `0x4` 就早退，否则 `70F0–713E,71A3–71AC` 把工作参数写回栈、把 P 写回原包。随后 `BE81–BEDB` 复制到下槽并装钩。只标脏和未标脏的第一行，差别在于是否实际写了一遍。未见从 P 首字节校正栈覆盖位，也没有重取用户输入。
3. **上行。** `13100` 截住原包，`BF25` 回到 pre 线程。`68BF,6AD8,6CE8–6CFF` 交同一 CBD、本层对象、NULL 和 0，普通 `Flags=0x80009`。post 见原覆盖位，仍可沿 P 读到新字节。若下层改过 P 内的内容，表末列也须跟着变。`6596 → 7070` 上行合并 IRP 标志，私位 `0x4` 已清时还写回 P，跳过整栈参数复制。不能由 post 读到旧值推出已还原原栈。

**[WDK 义务][modify]。** 合法改 IOPB 须标脏。未标一列用来分辨字节来源，不能据此省掉通知或推定任意原址编辑都获准。只改 `IoStatus` 的例外不适用于返回 SYNC 的 pre。微软 Ctx 本身不做表中编辑。

**谁决定能否覆盖。** Windows 这里追到下接设备，未核具体文件系统。另看 ReactOS Dev117：IOP 初始把 P 首字节抄到栈；FastFAT 同目录分支从栈读覆盖位，从 P 取叶名。只把 P 首字节从 0 改 1 不能取得替换许可，反向只从 1 改 0 也不能禁止替换；栈为 1 还须核只读、目录、打开及 oplock 等条件（`iofunc.c:3477–3488`、`fastfat/fileinfo.c:2935–2944,3106–3133,3354–3442`）。这是给文件系统相应输入时的判断。Dev117 [私有 SYNC](FastFatIo.md#dev112-至-dev117-的六步改动)只在第一行未标的一格可继续复核，其余九格都在发前停下，已承诺的 post 仍欠着。[Dev123](FastFatIo.md#dev123-只标脏再直接要求同步) 在声明恰到名字末尾等条件下，也可发送第一行只标脏的一格。仍不做 `BCAD → 7070` 的同值写回，其余八格仍拒发。

### 登记以后怎样选尺寸

**仅据宿主 AMD64 `fltMgr.sys 10.0.26100.9974` 静态推演。** 以下私名和 RVA 用于定位这一版。以 [微软 Ctx 的四行](FastFatIo.md#查到名字后谁拥有哪一份状态)为例，按 `CtxInit.c:162–189` 和 AMD64 默认对齐，每行步长 `0x38`，在 `+0xE0` 遇到类型 `0xFFFF`。INSTANCE、FILE、STREAM、STREAMHANDLE 净长依次为 32、16、40、24 B，Flags 均为 0，按各自尺寸申请会精确匹配。这里核的是登记和选择条件，没有运行客户。

1. **谁持有登记。** `FltpProcessContextRegistration`（`483E0`）先按 `GetCtxIdx`（`12FE0`）和 `ContextTypeInfo`（`27940`）分七类，无对应槽的行不计入。默认定长每行计 `0x140`，四行合计 `0x500`，由过滤器持有一整块（`48459/48465`）。`InsertContextEntry`（`49CB8`）保存类型、所有者和清理函数等，接入本类链。以后分配不依赖原数组；客户回调代码仍须有效。
2. **哪些行冲突。** 同类按 `RegInfoCompare`（`6CD20`）以无符号尺寸升序排，至多三种不同默认定长，可另有一个变长排末；成对提供自定义分配和释放回调的行独占该类型。同类重复尺寸、无分配回调却标签为零、第 4 种定长分别从 `4850E/4852D/4853D` 到 `48585`，报 `STATUS_FLT_INVALID_CONTEXT_REGISTRATION`（`C01C0017`）。换标签或清理函数不能消除重复；另一类型可用相同尺寸。
3. **逐行匹配。** `FltAllocateContext`（`0A0A0`）取同类首个等长项，或首个带 `FLTFL_CONTEXT_REGISTRATION_NO_EXACT_SIZE_MATCH` 且比请求大的项（`49D11`、`0A114–0A11A,0A366,0A370,0A50E`）。例如输入 64、16、32 B，只有 32 放宽：请求 16 命中 16，24 命中 32，33 跳过精确的 64。没有变长后备时，已知类型无匹配清输出并报 `STATUS_FLT_CONTEXT_ALLOCATION_NOT_FOUND`（`C01C0016`，`0A350/0A35C`）。选中后内存不足则报 `STATUS_INSUFFICIENT_RESOURCES`（`C000009A`），不换下一行。
4. **尺寸边界。** `0xFFFF` 作 Size 仍是定长，变长哨兵为 `(SIZE_T)-1`。请求超过 `0xFFFF` 在 `0A0B4/0A29E` 提前返回 `STATUS_INVALID_BUFFER_SIZE`（`C0000206`），未见写输出；不能倒推登记时也有同一上限。
5. **谁负责最后清理。** 成功分配后初始引用 1，记录所选行并持过滤器 rundown。`FltReleaseContext`（`03920`）减到零后才按该行调非空清理函数（`03933/03938,03999/039A2/03D52`），再还内存和保护，可延后执行。登记失败在 `485BC/74542` 清表，无客户载荷要清理；正常[注销](#正常卸载强制卸载与注销)先等保护（`5104D`），再清登记（`510E8`）。

## 查名、生成 I/O 与提供者缓冲

[`FltGetFileNameInformation`][name]（`#112/2390`）用当前 CBD；`FltGetFileNameInformationUnsafe`（`#113/5C8D0`）收显式 FO，由调用方检查时机。OPENED 请求打开时的名称，NORMALIZED 请求规范名。pre-create 查到名字仍可能因缺叶打开失败。

[查询方法][options]与名称格式分别指定。DEFAULT 在安全时先查缓存；FILESYSTEM_ONLY 直查文件系统；CACHE_ONLY 不下发；ALWAYS_ALLOW_CACHE_LOOKUP 在不宜下发时仍可查缓存。分页 I/O、清理完成、非空顶层 IRP 或所有 APC 禁用时须防重入。

* **准入**：`2412–245B/2623–263E` 分判缓存和下发资格。`2449/2578` 测 POST 位，`2584–259B` 查成功及 `STATUS_REPARSE`，不要求整个 `Flags` 等于常量。拒绝未必是 `STATUS_FLT_NAME_CACHE_MISS`。
* **查找**：`#112/#113` 分别在 `2511/5C96A` 调 `FltpGetFileNameInformation`（`2980`）。走缓存时按实例查，未命中且允许下发才在 `2ED0` 构名；插入另有条件（`3029/313F`）。
* **规范化**：`FltpGetNormalizedFileName`（`5BB60`）可调 `FltpCallOpenedFileNameHandler`（`71E20`）。无提供者则转 `FltpGetOpenedFileName`（`5CA80`）。FO 的 `FsContext` 非空时转 `FltpGetFileName`（`5CCA0 | 5DF40`）。

**打开已有文件后，先查哪一类？** 只据宿主 AMD64 `fltMgr.sys 10.0.26100.9974` 静态推演。取本地 FAT 已有普通文件，非卷打开，无流、无名称提供者，`FsContext` 非空，允许下发。`#112` 在本层成功 post-CREATE 用 `Data->Iopb` 的 `TargetFileObject` 和 `TargetInstance`。`IoStatus.Information = FILE_OPENED` 是打开结果，名称格式另选。`#113` 由调用方传仍打开的 FO 和有效实例，不带 CBD。

选 `FILESYSTEM_ONLY`（方法 `0x0300`）时，两入口都在 `2A57–2A6B` 直转 `CreateTemporaryFileNameInformation`（`5E590`），不查也不插名称缓存。分别请求两种格式，`FltpGetFileName` 按低字节选类（`5CCC0–5CCE2`）。先看直调路径：

* `OPENED | FILESYSTEM_ONLY`（`0x0302`）：`5E8AC` 直接调 `FltpCallOpenedFileNameHandler`，查 `FileNameInformation`（类 9），不展开短名。
* `NORMALIZED | FILESYSTEM_ONLY`（`0x0301`）：`5E880` 调 `FltpGetNormalizedFileName`，它在 `5BB80` 调同一处理例程时仍带格式 `1`，首查类 48。

扩栈成功时取 `FltpCreateFileNameInformationWorker`（`5B800`）的返回状态（`5E9B2`）。其中 OPENED 仍调 `FltpCallOpenedFileNameHandler`，失败同样跳过结果分配（`5BA9D`）。

**首查与扩容。** `FltpQueryInformationFile`（`637B0`）对同一 FO 另发 `IRP_MJ_QUERY_INFORMATION`（主码 `05`）。两类工作缓冲起始容量 254 B，首查 252 B，扣去 4 B 的 `FileNameLength` 可放 248 B 名称（`5E681/5CD74`）。

设卷设备名长 V，带前导 `\` 的卷内名全长 N，均按 UTF-16 字节计。遇 `STATUS_BUFFER_OVERFLOW`，从 `FileNameLength` 取 N，`FltpReallocNameControl`（`5C320`）扩到 `max(1024, V + N + 512)` B。扩容成功用整个新容量重查同一类，仍溢出可再扩（`5CD9D–5CE0B`）。

`5CF16–5D049` 在下层给的卷内名前拼卷设备名，`Name` 长 `V + N`，至多 65534 B。若 `V + N > 工作容量 − 2`，另为拼接申请 `V + N + 514` B，不再查询。OPENED 不从 `FO->FileName` 重拼原来的相对名。

直调路径在 `5E8BE` 调 `FltpAllocateFileNameInformation`（`538E0`）。成功时 `#112/#113` 分别在 `2547–2555/5C994–5C99E` 交出一份 `FLT_FILE_NAME_INFORMATION` 引用，再还临时上下文。`Format` 只含格式低字节，`NamesParsed` 为 0，`Volume` 借用 `Name` 的前 V 字节。

**待删时还能查打开名吗？** `0x0302` 不要求先查 `FileStandardInformation`（类 5）。未见凭本 FO 的 `DeletePending`、`FO_DELETE_ON_CLOSE` 拒绝，`#112` 也未据 `Create.Options` 中的 `FILE_DELETE_ON_CLOSE` 拒绝。另一 FO 置待删或先前类 5 报待删，都不能推出本次查名必败。类 9 和构名都成功就返 `STATUS_SUCCESS`。

* **查名报待删**：`638F1` 下发，若返 `STATUS_PENDING` 则等完成，再取查询包的 `IoStatus.Status`（`63953 → 63904`）。首查或重查最终为 `STATUS_DELETE_PENDING`（`C0000056`）时，两入口原样返回，不再查，不写调用方的结果指针，不交引用。`0x0301` 的类 48 遇此错也不改查类 9（`5CE11/5CECD`）。`5CEF3` 的 `C0000123` 只作诊断参数。
* **CREATE 失败**：若 `C0000056` 来自原 CREATE，`#112` 在 post 检查就返 `STATUS_FLT_INVALID_NAME_REQUEST`（`C01C0005`，`2578 → 25A1`），不发类 9。
* **清理完成**：保留非空 `FsContext`，`FO_CLEANUP_COMPLETE` 使 `#112` 对方法 `0x0300` 同样拒绝（`2432 → 2623 → 25A1`）。`#113` 未见同一检查；`FsContext` 为空另在 `5C8F9 → 5C9E0` 返 `C01C0005`。不能据此在清理后调 Unsafe。

未核 Windows FAT 下层，未实测这两种查询。不能据此确定下层何时置待删、返回什么状态或采用哪种长短名拼法。

**何时改查类 9（两版静态）**：普通非卷打开、名称格式低字节为 `1` 时首选 `FileNormalizedNameInformation`（类 48）。宿主 `5CD74/5CDFF` 调 `FltpQueryInformationFile`，遇 `STATUS_BUFFER_OVERFLOW` 可扩容重查。

* 宿主类 48 成功在 `5D0E2` 置 `0x1000`。按需解析流名（`5BC56`），`5BC6A` 见该位就跳过 `FltpExpandShortNames`。
* `STATUS_NOT_IMPLEMENTED` 直接转 `STATUS_FLT_INVALID_NAME_REQUEST`（`5CECD/5D0ED | 5E146/5E632`）。
* `STATUS_INVALID_PARAMETER`、`STATUS_NOT_SUPPORTED` 或 `STATUS_INVALID_INFO_CLASS`（`5CE11–5CEC8 | 5E11E–5E145、5E555–5E59F、5E5FF`）：FAT 上 `FO_STREAM_FILE` 加空名有拒绝分支；操作属性含 `0x2` 的 post 遇空名另可返回空结果。普通分支先在内部标志 `+0x28` 置 `0x2000`，再查 `0x4000`：已置则拒绝，否则改查 `FileNameInformation`（类 9）。

`FltParseFileNameInformation`（`54EB0`）只切分已有 `Name`，不增引。普通本地路径的 `ParentDir` 含叶前的 `\`（`54FFC–55031`）。切片借用同一缓冲，按字节计长。每次成功取得或调 `FltReferenceFileNameInformation`（`#211/5EA80`）增引，各配一次 `FltReleaseFileNameInformation`（`#218/555D0`）。根和短名另测。

**名称提供者**：`GenerateFileName` 收管理器的 `PFLT_NAME_CONTROL`（`fltKernel.h:2045–2072,2081–2089`，`5B84B–5B914`）。公开 `Name` 占私有 `_NAME_CONTROL` 前 `0x10` B，不可自行构造。起始长度零、容量 254 B。

调 [`FltCheckAndGrowNameControl`][grow]（`#34/5C2D0`）传**总字节数**，另留一个 WCHAR。`0xFFFF` 返 `STATUS_NAME_TOO_LONG`。`5C320` 扩到 `max(0x400, NewSize+0x202)`，按 `Length` 复制，公开容量封顶 `0xFFFE`。成功重读 `Name.Buffer`；回收归管理器（`5E530`）。

### 改名后谁另发查名请求

**同一文件对象，分开跟踪原 SET 和查名 QUERY。** 两次各从已打开的 `\d\a.txt` 出发，类 10、目标叶 `b.txt`，不替换。按 [CtxPreSetInfo](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L649-L703) 取单层直接 `SYNC / NULL`，无编辑，发前缓存处理成功。假定原 SET 均带 `Cancel=1` 在 `BDD1` 交给下层。下表给定两种完成结果，`Information=0` 只作例值；未跟踪 Windows 文件系统如何裁决目标。

`13100` 截住原 SET。下层派发若返 `103`，先[等这次完成](#取消位会阻止改名下发吗)。`CF6C–CF79` 取实际结果，若有[普通流的缓存恢复任务](#没有-post-的改名为何也会返回-status_pending)，`D14B–D172` 在 `D17A` 回卷之前处理。原 pre 线程在 `6AD8` 恢复本层入参，`6CE8–6CFF` 用同一 CBD、NULL 上下文和标志 0 调 [CtxPostSetInfo](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L757-L813)。

| 下层给原 SET 的结果 | 正常重取流后 | 按 `CtxPostSetInfo` 源码推演 |
|---|---|---|
| 目标不存在，改名成功 `0 / 0` | `64D26` 清流名缓存，`64D44` 重新启用 | `operations.c:757 → 773`，取到 INSTANCE 才在第 800 行用同一 CBD 查规范名 |
| 已有另一文件，重名 `C0000035 / 0` | 跳过成功清名，仍重新启用 | 也收一次 post，第 757 行即转出口，无这次查询 |

若发前失效失败，`C0EB` 只写 CBD 的状态，`BF51/BF5B` 保留本地结果，仍还同步 post。没有这一次 SET 下发，也不能给 `Information` 补零。另一个容易混淆的时点是下发前为缓存查类 54 或 5；下面查的是**成功后的名字**。

1. **客户调用。** 样例用 `NT_SUCCESS` 和实例上下文决定是否询问 `NORMALIZED | QUERY_DEFAULT`，未先调 `FltIsIoCanceled`。`FltGetInstanceContext` 未命中可在 `E7D4–E805` 报 `STATUS_NOT_FOUND`。即使目标叶写在原缓冲里，也不能据它填写流名。
2. **能否查询。** 假定 PASSIVE、APC 可用、无顶层 IRP、非分页、普通打开仍有效。`2390` 从本层 IOPB 取实例和 FO，`23E4/27ADC` 取 SET 属性，`2449/25B1` 的 POST 检查可过。沿这条放行路径，原 SET 入场已见 1、pre 后才见 1、带 1 下发后清回 0 或完成时才见 1，均未见仅因该位或其历史否决查名。这里比较的是给定时点的值，未据此认定谁置位或清位。另看拒绝路径：若顶层 IRP 非空、与原包不同且不满足例外，`241D → 2600/260C → 2623–2635` 可使 DEFAULT 在普通缓存查找前就得到 `STATUS_FLT_INVALID_NAME_REQUEST`。
3. **命中还是另造包。** `2511 → 2980`。卷未开名称缓存时可造临时结果；开了也须匹配 FO、实例、大小写和改名时间。`2E4D` 命中直接交引用。未命中则退锁，有查询许可才在 `2ED0` 生成，成功后是否插入还要复核。若有下方名称提供者，`71E41–71E8A` 可转 `GenerateFileName`。只有一层 SET 回调不能排除这种提供者。
4. **无提供者、活动 FO。** `53493 → 5BB80 → 71FC5 → 5CA98 → 5CCA0`，不直接用 `FO->FileName`。`5CD19–5CD74` 从卷取得下接设备，对同一 FO 优先查类 48。`FltpQueryInformationFile`（`637B0`）另建事件，`63812` 调 `IoAllocateIrpEx` 分配新 IRP，填 KernelMode、主码 05、独立缓冲、类和长度，`638F1` 直发。`FltpFsControlCompletion` 在 `168CC` 通知该事件并截住查询包；挂起时 `63953` 交给 `FltpCancellableWaitForIo` 的是**新包**，`63904–63914` 取它的结果和长度并释放。原 SET 的取消位没有当作这次查询的取消参数。扩容及类 9 回退条件见[上文](#查名生成-io-与提供者缓冲)。

名称交给客户还须验长度、拼卷前缀并取得引用（`5CF16–5D049,539F8,53A6A–53A6E,2547–2555`）。若 QUERY 被取消或查名最终失败，样例跳过更新，[返回 FINISHED](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L1029-L1078)，不把查询错误写入 SET。查名成功也要分别核[共享流和两次打开](#同一文件的两次打开何时撤掉上下文)。两例都在 post 交还后才由 `655D–6580` 写回原 SET 终对，`BF45 → 62C1` 恢复原包一次。

**比较查名条件。** 宿主这条路径未通过普通 `IoQueryFileInformation` 再入，也未见仅凭原 SET 取消位或其历史禁止查名。单凭 `fltMgr.sys` 无法确定 Windows IOP 当时的锁、用户 IOSB 或目录结果。项目 [Dev117 的专用查询](FastFatIo.md#同步-post-怎样取得新名)和 [Dev120 的五种采样](FastFatIo.md#dev120-真实完成后在原线程查名)均只发类 48；后者还须验证同包截留、实际交还和原线程的本轮 post。四个采样时点属于项目，不能据此推定 Windows 也逐点采样。

### 客户持有的同步查询

[同步 I/O][send] 从发起实例下方开始，较低实例仍可收回调。以下两版静核限原实例、同一有效打开、普通非分页查询、无下层回调及换缓冲。**客户独占自分配的 CBD；借来的 CBD 不可复用或释放。**

`FltQueryInformationFile`（`#201`，`602D0 | 6F890`）普通分配、填参、同步、读结果再释放（`602FC/60351/6036D | 6F8BC/6F911/6F92D`）。六参卷查询用 Ex(0)。两者均调单指针 `FltPerformSynchronousIo`（`#189`，`A5E0 | AAD0`）。

客户可在至多 APC_LEVEL 调 `FltAllocateCallbackData`（`#10`，`7680 | 64C0`）或 `FltAllocateCallbackDataEx`（`#11`，`13710 | 17650`），传实例和 FO。Ex 另收标志，从 Win7 起声明。两者返回 `NTSTATUS`，失败时输出指针置空。分配或复用后只填原 `Data->Iopb` 的四项（`fltKernel.h:388–396,444–452,1199–1290,3001–3047,3440–3451`）：

| `MajorFunction` | `Parameters` 成员 | 要填的字段 |
|---|---|---|
| `0x05` | `QueryFileInformation` | `Length`、`FileInformationClass`、`InfoBuffer`，如类 5 用 24 B |
| `0x0A` | `QueryVolumeInformation` | `Length`、`FsInformationClass`、`VolumeBuffer`，如类 3 用 24 B |

次码、`OperationFlags`、`IrpFlags`、`Reserved` 留零，其余保留初值。保持实例、打开和独立、足长、对齐、可写的内核缓冲有效。两版 `C2AC–C2C8` 优先用 `TargetFileObject`，空则用私存 FO；从私存实例的下方发往私存设备。两个 Target 可留空，显式填同一 FO 也可得到相同目标，未证可跨对象重定向。构包沿用传入长度，不能套用项目的[九类长度限制](FastFatIo.md#客户持有的同步查询)。

1. **分配**：CBD `Flags=0x10001`，`Thread=NULL`、`KernelMode`，IOPB 与 `IoStatus` 清零。普通和 Ex(0) 尚无 IRP；Ex(1) 可[预分配 IRP](../Development/Reviews/114-CallbackDataEx.md)，存入控制块 `+0x30`（`13795 | 176D5`）并置所有权位 `0x01000000`，不保证下层无需分配。
2. **执行**：普通查询在 PASSIVE 调用。由 `Data−0xE8` 找控制块，从 `+0x48` 取实例。`A661 | AB61` 取保护，`A6E4 | ABE7` 记线程。`A71A | AD3D` 查已有 IRP，缺失才在 `A730 | AD56` 分配并保留。
3. **下发**：`A771 | AD97` 调 `FltpBuildRequest`。文件、卷查询在 `C345/C3A8` 把输出地址交给 IRP 的 `SystemBuffer`；CBD 加 `SYSTEM_BUFFER`，不强设 `IRP_BUFFERED_IO`。经 `FltpPassThroughInternal`（`AD40 | 93D0`）和旧式处理路径下发（`BDD1 | B451`），挂起则等完成。`13100 | 1A1E0` 通知事件、返 `STATUS_MORE_PROCESSING_REQUIRED`。
4. **回卷**：`CF73/CF79 | 41E8/41EE` 取完整结果。`68BF | 5145` 加 POST 早于零节点判断（`6986 | 51DE`）；`6E7C | 571A` 恢复内嵌 IOPB，`6280 | 16B40` 的生成分支保留 CBD 和 IRP，`A8BD | AEF6` 还保护。据此推得 **`0x10001 → 0x10009 → 0x90009`**，未实测。换缓冲还可能涉及 `NEW_SYSTEM_BUFFER`。

**同步入口返回 `VOID`**。读同一 CBD 的 `IoStatus.Status` 和 `ULONG_PTR Information`。两包装器的可选 `PULONG LengthReturned` 才取低 32 位。下表前两项未下发，`Flags` 仍为 `0x10001`。初始零值、标志和等待成功均不能判定 I/O 成功。

| 停在哪一步 | 状态和计数 | `Thread` |
|---|---|---|
| 未取到实例保护 | `STATUS_FLT_DELETING_OBJECT / 0` | 空 |
| 临时分配 IRP 失败 | `STATUS_INSUFFICIENT_RESOURCES / 0` | 已写 |
| 构包失败，未提交 | 归还保护，保留原错，计数零 | 已写 |
| 下层真实完成 | 即使失败也取完成计数；不能假定缓冲有效或未改 | 普通路径未见还原 |

**读完再复用或释放**：`FltReuseCallbackData`（`#231`，`18AF0 | 3DE0`，至多 APC）清 MDL 链，有包才调 `IoReuseIrp`（`18B0C | 3DFC`）。保留 IRP、所有权及私存的实例和 FO；清 CBD、IOPB 和两个 Target，恢复指针和 `0x10001`，下轮重填。`FltFreeCallbackData`（`#92`，`7720 | 6560`，至多 DISPATCH）后不得再用，客户缓冲另管。

`FltIsIoCanceled`（`#165`，`198A0 | 1D9C0`）对非 IRP 返 `FALSE`，对 IRP 只读 `Irp->Cancel`。不能凭 `IRP_OPERATION` 认定闲置 CBD 有包，或凭 `Thread` 取得线程引用。请求者、同步性及位数查询也可能用到 IRP。会话查询在线程为空时失败。

**查名另有路径**：宿主 `FltpQueryInformationFile`（`637B0`）可直接建 IRP。类 48 在 `638B9–638ED` 写 `IRP_SYNCHRONOUS_API`、主码 5、原 FO、系统缓冲、完成例程和 `Control=0xE0`，`638F1` 下发，`63953` 可取消等待。查名不一定经过 `#201` 或发包。

## 打开卷和查询卷信息

`FltGetVolumeName`（`#152`，`624C0 | 71CD0`，项目预测 `@17`）在至多 APC_LEVEL 收卷及可选名称、所需字节数。所需量 L 取 `DeviceName.Length`，不含 NUL。探长或不足返 `STATUS_BUFFER_TOO_SMALL`，短缓冲 `Length` 清零；成功也向非空第三参写 L。Ctx `CtxInit.c:775,793–794,811` 先探长，再按 L 分配、取计数名。

下列均为 `PASSIVE_LEVEL` 的 `NTSTATUS FLTAPI` 入口（`fltKernel.h:3242–3254,4394–4404,3567–3578`），两版静核：

* **三参 `FltOpenVolume`**（`#177`，`66700 | 628A0`）：实例、必填 `PHANDLE`、可选 `PFILE_OBJECT *`。卷 `Flags & 1` 非零返 `STATUS_INVALID_PARAMETER`。以 `DeviceName` 为对象名，属性 `0x240`（内核柄、忽略大小写），访问 `0x100180`（同步、读写属性），共享 `7`，`FILE_OPEN`，选项 `0x20`（同步非警醒）。宿主调私有 `FltpCreateFile`（`564E0`），另传内部值 `0x900`。
* **五参 `FltQueryVolumeInformation`**（`#204`，`66680 | 62770`）：实例、`PIO_STATUS_BLOCK`、缓冲、`ULONG` 长度及 `FS_INFORMATION_CLASS`。先调 `FltOpenVolume(Instance, &Handle, NULL)`，失败直返；成功把柄和原后四参交给 `ZwQueryVolumeInformationFile`，存查询状态，调一次 `ZwClose`，返回所存状态。
* **六参 `FltQueryVolumeInformationFile`**（`#205`，`13670 | 175B0`）：实例、已有 FO、缓冲、`ULONG` 长度、`FS_INFORMATION_CLASS` 及可选 `PULONG LengthReturned`。`13691 | 175D1` 用原实例、FO 调 Ex(0)，失败不写长度。`136AB | 175EB` 起填主码 `0x0A` 及类别、长度、缓冲，`136C9 | 17609` 同步执行。保存状态，按需写计数低 32 位，`136E5 | 17625` 释放 CBD，返回所存状态。

两版 `#152` 各 113 B、`#205` 各 141 B，同名函数仅相对位移有别。项目的[卷查询](FastFatIo.md#已有文件或目录上的六参查询)另限 FO 和类别。在项目 Dev102，较低实例即使只登记 CREATE 的 post，也能使上层被动实例的三参开卷和五参查询失败，见[开卷的下层检查](FastFatIo.md#dev102-下层实例为何挡住开卷)。这是项目设备提示路径的限制。

## 普通文件刷新

`FltFlushBuffers(Instance, FileObject)` 是 `PASSIVE_LEVEL` 的两参 `NTSTATUS FLTAPI` 入口（`fltKernel.h:3604–3631`）。两版 `#90`（`67040 | 76DD0`）原样传实例与 FO，在 `6704A | 76DDA` 以 `FlushType=0`、源 CBD 为 `NULL` 调 `FltFlushBuffers2`（`#91`，`165F0 | 1B460`）。扩展入口从 Windows 10 19H1 起声明。

1. 按设备栈深调 `IoAllocateIrpEx`（`1662B | 1B49B`），失败返 `STATUS_INSUFFICIENT_RESOURCES`。再调私有 `FltpAllocateIrpCtrlInternal`（`16655 | 1B4C5`），失败在 `1673B | 1B5AB` 还 IRP，保留分配错误。
2. 控制块 `+0x30` 持 IRP，`+0x4` 置所有权位 `0x01000000`，`+0x48/+0x70` 记实例和 FO，CBD `Flags=0x10001`。写 `IRP_MJ_FLUSH_BUFFERS`（`0x09`，`166A7 | 1B517`）、次码 `0`（`166C8 | 1B538`），不填查询缓冲、长度和公开目标，不要求 `SYSTEM_BUFFER`。
3. `166CF | 1B53F` 调 `FltPerformSynchronousIo`（`#189`，返回 `VOID`）。取保护失败为 `STATUS_FLT_DELETING_OBJECT`。用已有 IRP 构包，成功则调 `FltpPassThroughInternal`（调用点 `A89E | AED7`）。构包失败也还保护。
4. `166D4 | 1B544` 保存 CBD 的 `IoStatus.Status`，`166DA | 1B54A` 调 `FltFreeCallbackData` 后原样返回，无字节数判据。自有 IRP 在宿主经 `FltpFreeIrpCtrl` 释放，客体在 `67FD` 调 `IoFreeIrp`。

扩展入口按 `1/2/4/8` 优先次序选次码 `1/2/3/4`（刷新并清缓存、仅文件数据、不做设备同步、仅数据同步）。有源 CBD 才调 `FltPropagateIrpExtension`，失败释放新 CBD。两版包装与扩展函数分别长 21、348 B，分别屏蔽 1、9 处外部相对位移后相同。宿主另核 IDA 与磁盘三段共 94 B；客体据磁盘 PE/PDB。不能据此推定辅助函数布局相同或设备已持久化。

## 同一文件的两次打开，何时撤掉上下文

同一实例的 `STREAMHANDLE` 跟随 FO。复制句柄仍指向同一 FO；重开可得另一 FO。`STREAM` 随流，可跨 FO；`FILE` 随文件，可跨流。均受文件系统支持范围限制。

两版 `FltSupportsStreamContexts`（`#259`）和 `FltSupportsStreamHandleContexts`（`#260`）[共用入口](../Development/Reviews/108-StreamSupport.md) `12C30 | 199D0`。查 `FO->FsContext` 所指流头的 `Flags2 & 0x02`（`FSRTL_FLAG2_SUPPORTS_FILTER_CONTEXTS`；WDK `ntifs.h:21812,24539–24549`）。支持不保证已关联、存取成功或两类寿命相同。

`FltGetStreamContext`（`8830 | 7A30`）经 `FltpGetStreamListCtrl`（`8B90 | 7D90`，`Create=0`）从实例的 `Volume` 取 `OwnerId`，按 `FO->FsContext` 查已有 FsRtl 槽，再按实例取 STREAM。删除 FO 时不能依赖其卷参数块（VPB）定位流。

| 时点 | 对这次打开的意义 |
|---|---|
| [`IRP_MJ_CLEANUP`][cleanup]（`0x12`） | 本 FO 的末柄已关，仍可有内核引用；不能假定 STREAMHANDLE 已摘或流已消失。 |
| [`IRP_MJ_CLOSE`][close]（`0x02`） | FO 末引用消失，进入最终关闭。要取流句柄上下文应在 pre-close 查，不能等 post-close。 |
| 流拆除 | 文件系统经 [`FsRtlTeardownPerStreamContexts`][fsrtl] 清流头关联，调登记的释放例程。多个 FO 可共用流头，单个 CLOSE 不能确定此时点。 |

**普通仅 pre 的 CLEANUP/CLOSE**：CBD `Flags=1`，沿用原线程、模式和 `IoStatus`。IOPB 传 IRP 标志、栈标志和主次码，参数清零。`CompletionContext` 初值 `NULL`。两者均可 PENDING 或以成功状态 COMPLETE，过滤器不得使其失败。

**pre-CLOSE 仍可查已有的 STREAMHANDLE（宿主静态）**：`FltGetStreamHandleContext`（`#138/8520`）在 `854E` 以 `Create=0` 调 `FltpGetStreamListCtrl`（`8B90`）。查指定实例时，`85D7` 先比 FO（节点 `+0x20`），`864B` 再比实例（`+0x28`）。命中后 `8676` 增加引用，`86B1` 向调用方写回上下文指针。

**CLOSE 摘槽**：在本帧 pre 结束、下发前检查（`BB15/BC49`），提前 COMPLETE（`BC13`）和挂起交还（`D703/D8A8`）也有清理路径。同一 FO 的各实例柄槽见：

`FltpCleanupStreamListCtrlForFileObjectCloseWithStreamListCtrl`（`13550`）→`FltpRemoveAllStreamHandleContextsForFileObject`（`56DC0`）→`FltpDeleteContextList`（`56DF0`）。

宿主 `FltpPerformPreCallbacksWorker` 在 pre 结束后，放行（`BB15`）和提前完成（`BC13`）两处都调 `13550`，再由 `1356E` 调 `56DC0`。这里的“全部”只指本帧同一 FO 的各实例，不涉及同流另开的 FO 或其他文件。

[ReactOS Dev90 的关闭窗口](FastFatIo.md#清理和关闭句柄文件对象和流何时结束)另述 `FltGetStreamContext`（STREAM）的调用条件，不能据此推定同样支持上述 STREAMHANDLE 查询。项目 Dev99 才在原 FO 的 [pre-CLOSE 窗口](FastFatIo.md#没有客户柄槽怎样证明是这次打开)增加查已有柄槽的代码；Dev102 仍未开放 CLOSE 行注册。Dev106 能订阅 CLOSE 时活动上下文仍为空；Dev107 开放定长登记后还须单独建立关联。

[删除关联][delete]后新的 Get 不再命中旧值；已有引用逐份 `FltReleaseContext`（`3920`）。末引用才触发清理，高 IRQL 可转工作线程（`3D52/3C0F`）。FsRtl 通知、CLOSE 或 TeardownComplete 均不能证明 `ContextCleanupCallback` 已执行。

**样例源码。** Microsoft Corporation 的 Ctx（`CtxInit.c:137–188`）在 post-create 依次查名、处理 STREAM、STREAMHANDLE、FILE（`operations.c:123,143,230,315`）。CLEANUP、CLOSE 的 pre 只找已有 STREAM，命中才分别加数，最后都回 NO（`406–645`）。它用 `FltSetStreamHandleContext` 的旧值输出，未直接调用 `FltGetStreamHandleContext`。四个 C 单元合计 [39 处直接调用、15 个 FltMgr 名字](FastFatIo.md#跨组件兼容性)，包括 `FltGetVolumeName`。统一出口的释放次序见[首次打开的引用数](FastFatIo.md#首次打开有几份上下文引用)。

**同流两次独立打开 A、B。** 假定都成功且每步关联和查询都成功。A 做类 10 改名时，`CtxPreSetInfo` 直接回 SYNCHRONIZE，正常 post 先看 `IoStatus.Status`。成功才取实例、查规范名、更新共享 STREAM、替换 A 的柄槽；只查询 FILE，B 的柄槽也保留旧名。样例没有调用上述三个 Dirty 接口，辅助操作失败也不改写 I/O 结果（`operations.c:649–705,757–824,872–995,1029–1078`）。这条路径说明了原版 Ctx 为何需要 SET 的同步 post。文末的客体观察只跟踪 CREATE。

## 实例拆卸时，哪些 post 只做清理

**手动拆卸先询问**。强制卸载、撤卷等跳过询问（`fltKernel.h:1708–1727`）。宿主 `FltpCommonDetachVolume`（`6C830`）按过滤器、卷和可选实例名取引用。`InstanceQueryTeardown` 为空返 `STATUS_FLT_DO_NOT_DETACH`，否则 `4D6F2` 以 `Flags=0` 调用。负值时还引用，本次不拆。

获准后 `6C890` 按第五参分流。控制请求传 `0`，`6C8EA` 直接调 `FltpFreeInstance(I, 1)`。内核 `FltDetachVolume`（`6C810 | 6C220`）传 `1`，宿主 `6C8DB` 提交工作项，由 `49592` 调同一函数，调用方不等工作项。第二参 `1` 表示手动拆卸，`708C3–708FF` 原子争取拆卸权。

两版 `ThrottledWorkCtrl` 三行上限为 30、30、10。宿主 `15700` 有名额时加计数，解锁后排工作，否则入 `PendingList`。`196D0` 有待处理项就移交名额，否则减计数。

**两版静态**：`FltpFreeInstance`（`70840 | 64C10`）按下列顺序退役。两次通知各要求对应回调非空且原因不为 `0xFFFFFFFF`。

1. 标记回调删除（`70949 | 64CE2`），通知 TeardownStart（`70978 | 64D10`）。此时操作回调仍可执行，过滤器可恢复挂起操作（`fltKernel.h:1777–1792`）。
2. **仅当 `TrackCompletionNodes`（实例 `+0x128`）非空时**，依次调 `FltpDrainActiveCompletions`（`709BF | 64D40`）、等待[跨下发的操作保护](#哪一份保护跨过了下发) `OperationRundownRef`（实例 `+0x38`，`709CA | 64D4B`）、还实例对跟踪结构的引用。
3. 已有回调结束后通知 TeardownComplete（`70A4F | 64DB4`），归还实例引用，`70A92 | 64DDF` 调 `FltpObjectRundownWait`。宿主 `664D1/664D7` 等 `_FLT_OBJECT.RundownRef`（`+0x8`），与操作保护分开。随后清剩余关联（`71150/71186/712D3`）和实例上下文（`7135D–71362`）。

### 哪些完成节点可以直接清理

宿主 `FltpLinkCompletionNodeToInstance`（`DDE0`）查实例 `Flags` 的 `0x2`，未标删可入 `ActiveList`。直接清理要求 CBD `Flags` 的 `0x2` 和 `FltpOperationFlags` 表项的 `0x1` 都为零。索引取 `Major+0x16` 的低字节。两版 CREATE、SET_INFORMATION、CLOSE、CLEANUP 表值为 `0x42`、`0`、`5`、`4`，因此排除 CLOSE。再看节点 `Flags`：

| 入口 | `0x8` 为零：可调用 `DrainCompletionNode`（`14F8`） | `0x8` 置位 |
|---|---|---|
| 已标记删除，新节点正要挂链 | `E044` | `DF93–DFC9` 入 `WaitingList`，节点置位 `0x4`，写原 IRP 的 `Cancel` |
| `FltpDrainActiveCompletions` 排空已挂节点 | `17167` | `1703B–170F6` 转入 `WaitingList`，再置位 `0x20` |

**转入等待链的已挂节点**：取取消锁、放队列锁后调 `FltpCancelIrp`（`1700`）。它置 `Cancel`，原子取走取消例程，有则调用，否则放取消锁。普通回卷也可能经取消锁同步。入链不保证取消成功。

**只通知一次**：`DrainCompletionNode` 持队列锁，置原节点位 `0x10`，复制节点和本层 IOPB。FO 非空且非 CLOSE 时另取 FO 引用。增加 `DrainingRefCount` 后放锁（`15DF`），调 post（`16AA`），还 FO 引用和一份操作保护。普通回卷（`69AF–69DC`）见 `0x10` 只还跟踪引用。

清理副本 CBD `Flags=0xC0000`，`STATUS_FLT_POST_OPERATION_CLEANUP / 0`，`Thread=NULL`，无原 IRP，IOPB 独立。第三参保留，第四参为 `1`（`FLTFL_POST_OPERATION_DRAINING`）。**清理可早于下层完成**（WDK `ntstatus.h:15013–15019`），不能据此判定 IRP 已取消。只清本层状态，返回 `FLT_POSTOP_FINISHED_PROCESSING`。

### 卷设备脱离时，谁拆实例

**卷柄发出显式卸卷，会立即拆实例吗？** 保留普通文件 A 的打开，另用同卷的文件系统卷柄发 `FSCTL_DISMOUNT_VOLUME`（`0x90020`）。在宿主 AMD64 静态样本中，卷请求与 A 的改名各有自己的 FO 和 IRP。先看卷请求：`DriverEntry` 在 `84565/8456C` 将主码 `0D` 的派发槽改为 `FltpFsControl`（`70320`）。次码 `00` 越过挂载、加载两支（`7038D–703A9`）。以下取卷设备扩展 E、非空卷 V 和帧 F，排除裸盘直开。

* **直接转发。** 若卷 `+38` 的 `0x40` 位清或帧 `+C0` 计数为零，`7047C–7049A` 转 `707B7`，本码经 `70820 → 703E2` 下发。两项都过时，`704A0` 比的是 `0x90448`，本码到 `706D4 → FltpPassThrough`。主码回调链（索引 `0x23`）为空时也未命中特殊码，经 `CD1F → 7078E/707A4` 下发。两路都跳过本槽，调 `IofCallDriver([E+8], 原包)`，不装本帧完成例程，原样返回下层派发值。
* **有合格回调。** 取卷 FO 的 `+50` 含 `0x400000`，`C8CD/B336` 都越过跳过位 `8` 的检查。起点正常，分配和余栈充足。`EDA6/EDAA` 将控制码从栈位置 `+18` 复制到 IOPB `+28`，低两位为零，按系统缓冲处理（`604D8–604E5`）。`AD63` 标挂，`B70E` 调 pre。设直接放行、不改参、不标脏，无其他完成任务、排空或重发。本码也不走 `70719` 的复制卸载能力查询，`70750 → BC70` 继续；`C039` 算得 `0x20 > 0x0C`，越过位图，`BD1F` 置 `R14B=1`，`BDD1` 调下接设备。

| 放行后，post 若有则直接结束且不改报 | 本帧如何返回 |
|---|---|
| 无同步位、无完成节点，控制块 `+4` 与 `0x1000518` 相与为零 | `BE34–BE65` 清挂位、清 `R14B`，跳栈并释放控制块，返下层派发值 |
| 有普通 post 节点，无同步位 | `BD7C/BDAF` 装 `FltpPassThroughCompletion`，`BE6F` 返 `STATUS_PENDING`（`103`），即使下层内联完成也一样 |
| 答 `SYNCHRONIZE`，有节点且同步位置位 | `BE86/BEC0` 装同步完成例程，`1310D/13119` 通知并截停。仅下层返 `103` 才在 `C1A0` 等。`BF25` 回卷，`BF45 → 6280` 恢复完成并返终态 |

**卷请求成功能说明什么？** 后两路在 `CF40` 从本包取 `Status / Information`，经 `D17A → 6500` 处理 post 并写回（`6CFF,6576/6580`）。`6E35` 还的是操作保护。未见按 `0x90020` 或其成功完成专门清名或拆实例。`CB82/B660/C0C4` 的名称失效调用先筛主码 `06` 和信息类；回卷虽到 `D146`，`129D7` 只放行主码 `12`。`D172` 恢复缓存另需控制块位 `0x10`。A 的类 10 改名另经 `C690`，放行后可到 `C0C4`，卷未启用名称缓存时仍会早退。不能从卷请求推出 A 的结果、下层缓存行为或后续通知。

`FltpIsVolumeDetached` 在 VPB 锁内比较栈底和当前 VPB 所指设备（`18A69–18AC0`），可用于实例初始化和卷信息查询（`5ACD1/77848`）。文件系统注册通知另走 `4B498 → FltpFsNotificationActual`，取名成功且文件系统不再活动时可到 `5E4E7`。两者都不能把卷柄的成功返回与下述设备脱离排成先后。

**设备脱离另有入口。** 宿主 `84602/84609` 另填 Fast I/O 表 `+68`。`FltpFastIoDetachDevice`（`68D60`）在 `68D70` 分配工作项。成功时 `68DB1` 调 `FltpQueueThrottledWorkItem`，由 `FltpFastIoDetachDeviceWorker`（`696B0`）在 `696C0` 调 `FltpCleanupDeviceObject`（`48AB0`）；分配失败时 `68DC5` 直接调用同一清理函数。两路都传原因 `8`。

1. `48B7A` 起比对设备扩展首字段与 `0xF107`。命中卷扩展后，`48B8B` 从扩展 `+0x50` 取卷指针，`48BC3` 调 `FltpFreeVolume`（`75770`）。
2. `757C5` 原子争置卷 `Base.Flags` 的 `FLT_OBFL_DRAINING`（`0x1`）。若卷已在排空，`757FD` 调 `FltObjectDereference` 还引用后退出 `FltpFreeVolume`，本次不再遍历实例或等卷排空。
3. 取得排空权的一方逐个取实例引用，解锁后在 `75919` 以原因 `8` 调 `FltpFreeInstance`（`70840`），再回表重查。每个实例仍须自行争取拆卸权；仅在 `TrackCompletionNodes` 非空时排空在途完成节点并等操作保护。遍历结束后，`75A0E` 调 `FltpWaitForRundownProtectionReleaseInternal`（`17800`）等卷自身的 `RundownRef`（`+0x8`）。
4. 回到 `FltpCleanupDeviceObject`，[附加时记录的下接指针](#同步改名何时选定下接设备)（扩展 `+0x8`）非空才在 `48BD1` 调 `IoDetachDevice`，随后 `48BE0` 调 `IoDeleteDevice` 删除本层设备。

**ReactOS 正式 115 源码对照**：FastFAT 根流的 `FreeRootWatch` 调 `FltpLeaveWatchedVolume`（`VolumeDetach.c:175–202,292–294`）。首次置 `Base.Detaching` 的调用者在 `PASSIVE_LEVEL` 直接调 `ReleaseEdge`，否则交 `EdgeThread`。`ReleaseEdge` 先调 `IoDetachDevice`，再排 `RetireFrame` 并置 `Detached`。调用者只等 `Detached`；`IoDeleteDevice` 在 `RetireFrame` 中执行（`108–141`）。[开发版退卷](FastFatIo.md#换了-vpb旧卷何时才删)还区分物理解附、实例清理及末引用。按 Dev125，A 仍占旧卷打开数就能挡住删根，却不妨碍另一个合格卷柄显式卸卷。A 的普通请求到旧卷和私有 SET 在帧内未发，须分别判断。

## 正常卸载、强制卸载与注销

**仅据宿主 AMD64 `10.0.26100.9974` 静态推演。** `FltpDoUnloadFilter`（`4E520`）在 `4E580` 取过滤器的 `FilterUnload`（`+0x108`）。

* **正常卸载**：`FltpUnloadFilterWorker` 在 `4EA49` 传 `0`。无回调时返回 `STATUS_FLT_DO_NOT_DETACH`；回调可返回负值拒绝卸载。
* **强制卸载**：`FltpMiniFilterDriverUnload` 在 `4E9BF` 传 `1`（`FLTFL_FILTER_UNLOAD_MANDATORY`）。`4E5A9` 先在过滤器 `Flags`（`+0x60`）置 `FLTFL_MANDATORY_UNLOAD_IN_PROGRESS`（`0x1`），回调不能否决。

调用前还要查过滤器 `Base.Flags`（`4E612`）。已在排空则走 `STATUS_FLT_DELETING_OBJECT`；否则有回调才在 `4E631` 传原 Flags，`4E638–4E63F` 判返回值与强制位。

**谁发起注销？** Ctx 样例的 `CtxUnload` 忽略 Flags，在回调内调 `FltUnregisterFilter`，返回后清空 `Globals.Filter`，再报成功。`DriverEntry` 遇 `FltStartFiltering` 失败也直接注销（`CtxInit.c:202,286–291,520–553`）。

宿主 `FltUnregisterFilter`（`#266/50E20`）的次序：

1. **过滤器开始排空**。`50E7E` 调 `FltpStartingToDrainObject`（`66420`），原子置过滤器 `Base.Flags` 的 `FLT_OBFL_DRAINING`（`0x1`）。已置则还引用退出。
2. **一次取一个实例**。跳过已在排空、仍在初始化或取引用失败的实例。取到引用后解锁，`50FB3–50FC3` 按过滤器 `Flags & 1` 为零或非零，分别以原因 `2`（`FLTFL_INSTANCE_TEARDOWN_FILTER_UNLOAD`）或 `4`（`FLTFL_INSTANCE_TEARDOWN_MANDATORY_FILTER_UNLOAD`）直接调 `FltpFreeInstance`，不问 `InstanceQueryTeardown`。返回后 `50FC8` 回表重查。
3. **实例单独争取拆卸权**。`708BD–7090B` 检查并争置实例 `Base.Flags` 的 `FLT_OBFL_DRAINING`，未取得则还引用返回。取得后 `70949` 调 `FltpMarkAllCallbacksForDeletion`，在 `18C96` 给实例 `Flags`（`+0x50`）置 `INSFL_DELETING`（`0x2`）。依上节条件通知 Start，仅在 `TrackCompletionNodes` 非空时排空完成节点并等操作保护，再通知 Complete，最后在 `70A92` 调 `FltpObjectRundownWait` 等实例对象保护。
4. **遍历结束**。`50FEF` 调 `FltpRemoveVolumeContextsForFilter`，`51045` 还过滤器引用，`5104D` 调 `FltpObjectRundownWait` 等过滤器自身，`510E8` 再调 `FltpCleanupContextRegistration`。

`FltpLinkCompletionNodeToInstance` 在 `DEE8` 读的是实例 `Flags`。仅凭过滤器强制位，不能判定已开始注销、实例已标删、发生过等待或客体也走这条路径。

**项目正式 115（源码）**：`NotifyUnload` 遇正常回调成功却未开始注销时返回 `STATUS_FLT_DO_NOT_DETACH`；强制时若仍未开始注销则补调注销（`Unload.c:213–230`）。`DrainFilter` 在锁内给剩余实例逐一标删、摘链，锁外先走完整批 Start，再逐个等持有者、走 Complete（`DiskLifecycle.c:184–249,355–362,646–694`）。[Dev102 的 CREATE 注销](FastFatIo.md#dev102-注销时谁在等)也按批处理；普通 post 准入丢失时，要到已有终态、等过本实例 Start 后才发清理副本。

## Windows 客体实际记录了什么

**既有的同步 CREATE 实测记录**：Hyper-V，Windows 11 Enterprise 26H2 x64 `26300.9457`。客体磁盘 `fltMgr.sys` 为 `10.0.26100.9278`（SHA-256 `33fe4804a039e5d52c53a3a656ebf6aa1ea767e955ca7ff1643e8ac55c2c7a09`），`ntoskrnl.exe` 为 `10.0.26100.9457`，`fastfat.sys` 为 `10.0.26100.9444`。记录取自有界遥测版观察器；未加遥测的对照版没有采到回调行。

**当时的复测条件**：在独立 FAT16 卷手动附加三个只观察 CREATE 的实例（frame 0）：高 `370198.63` 仅 pre，中 `370198.62` pre/post，低 `370198.61` 仅 post。两进程分别对已有文件、同目录缺叶调 `NtOpenFile`，传 `OpenOptions=0x60`（同步非警醒、非目录）。记客户端 PID/TID，两层 pre 核名，中层 pre 用 `CompletionContext` 传各例独有的 cookie，post 核指针。

按客体性能计数器（QPC）排序，两例均为 **高 pre → 中 pre → 低 post-only → 中 post**。

| 目标 | 客户端 PID/TID | 两次 pre：Status / Information | 两次 post：Status / Information | 低层 cookie | 中层 cookie |
|---|---|---|---|---|---|
| 已有 | `4444/5524` | `00000000 / 0` | `00000000 / 1`（`FILE_OPENED`） | `NULL` | 精确匹配 1 |
| 缺叶 | `5980/5284` | `00000000 / 0` | `C0000034 / 0`（`STATUS_OBJECT_NAME_NOT_FOUND`） | `NULL` | 精确匹配 2 |

* 八条记录的 `FltGetRequestorProcessId(Data)`、`PsGetThreadId(Data->Thread)` 均匹配客户端。`PsGetCurrentThreadId()` 恰等于原 TID，无法检验跨线程归属。均为 `RequestorMode=UserMode`、IRQL 0（PASSIVE）。
* `NtOpenFile` 无处置参数。选项 `1` 表示 `FILE_DIRECTORY_FILE`；`Create.Options=0x01000060` 的高字节 `1` 才是 `FILE_OPEN`（`ntifs.h:7722–7729`、`wdm.h:7460–7478`）。关联对象匹配，主次码、`OperationFlags` 和 post 第四参均为 0。共享 `7`，访问 `0x00100081`，`IrpFlags=0x00000884`，CBD `Flags` 从 pre `0x00000009` 到 post `0x00080009`。
* 高、中、低层原有 `2/4/4` 条。低层 post 不读名；两客户端各一条在名称与 cookie 界定的区间外，均剔除。见 `Kernel-R2/REPORT.md` 和 `132-kernel-verdict.json` 的 `Observed`、`TraceSources`（JSON SHA-256 `bb124fc7a05d1dd38a661a4d616049c212c371ec7f501ff06db943ba348a9a0f`）。

已有文件读回 47 字节，缺叶未获句柄。八条记录只核公开回调，未记 CBD、IOPB 地址、文件系统入口、完成例程或用户 `IO_STATUS_BLOCK`。不能从间隔推断下层完成方式，也不能用 post 读数代填用户结果。对读[项目的单层打开](FastFatIo.md#dev102-普通打开的四种走法)时，可比较放行次序和具体状态；这两次 Windows 打开没有测试拒绝、注销或项目驱动。

**另一次 KD 只核模块身份**：原模块列表两次未列 FltMgr。执行 `.reload /s fltmgr.sys;lm t m fltmgr;g` 后，AMD64 客体显示映射大小 `0x9A000`，可复现构建标记 `54AD72BC`（`evidence.json`，SHA-256 `79ca94e6d70e771352a007b2b1078b7a922c4a2e33f48c4d3ea695980193823a`）。两项与 `10.0.26100.9278` 参考磁盘件吻合；未列出不能判为未加载，标记不表示日期，也不足以证明整像相同。未观测函数执行。

**尚待实测**：改参前后的 IOPB 和缓冲、直接或挂起拒绝改名、首挂早晚答与 post 的线程、栈位标记、取消位、例程、两处等待是否阻塞及其结果、下发和完成次数、内核与用户结果；同流双开、拆卸、排空和末次释放；查名切片及下层请求。这次 FAT16 观察没有覆盖自有 CBD 同步查询、卷操作或刷新。结论不外推至其他文件系统、NT 5.2 或 i386。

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
[syncio]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltisoperationsynchronous
[failpost]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ifs/failing-an-i-o-operation-in-a-postoperation-callback-routine
[modify]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ifs/modifying-parameters
[clear]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltclearcallbackdatadirty
[isdirty]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltiscallbackdatadirty
