# Windows Filter Manager：一次文件 I/O 怎样经过各层实例

同一帧内，FltMgr 在卷设备栈接到请求，按实例高度从高到低调用操作前回调（pre）。各层放行才下发；完成时按相反次序调用约定的操作后回调（post）。**普通 post 看到本层入参的浅副本和当前结果。**

注册与查询见 [KernelReference.md](KernelReference.md)，Kundows 的实现和限制见 [FastFatIo.md](FastFatIo.md)。

## 怎样复核证据

* **公开约定**：WDK `10.0.26100.0` 的 `km/fltKernel.h` 及文中 Microsoft Learn 链接。样例只说明用法。
* **静态样本**：AMD64 `fltMgr.sys`。宿主 Windows 11 Enterprise `26300.9974`，PE 固定版本 `10.0.26100.9974`，哈希见[映像清单](KernelReference.md#which-binaries)；客体磁盘件 `10.0.26100.9278` 见文末。十六进制 RVA 默认指宿主，并列为 `宿主 | 客体`；`#` 后为十进制导出序号。
* **符号**：宿主 `fltMgr.pdb` SHA-256 `2a906f8291210a2c19a055b484ede7dbd508ec9f7fbb2b75dc9f0232445535db`。两版 CodeView GUID 依次为 `3155AEBA-9797-B598-0D52-4AB5CF3FA01E`、`CADCB3C2-69E9-8E12-29AE-C5BCC52FC858`，均匹配各自 PDB；RSDS、DBI Age 均为 `1`，PDB 信息流 Age 为 `4`。
* **定位**：用 `dumpbin /exports`、`/imports` 核导出和依赖，按 PDB `S_PUB32` 的节号和节内偏移换算 RVA。宿主用 IDA 反汇编、交叉引用与原 PE 指令互核。`Fltp…` 等私名仅供定位，原型以 WDK 为准。
* **范围**：静核须另备 PE、PDB。库外 `WindowsReference/REPORT.md` 和历史 Dev53 `Changes.zip`（SHA-256 `ecef9cc8aa9819caa7f08e6476073505e7617f7def53b4e52a0d7473a1c3a1c3`，按 `series` 查说明）供对照。FAT16 实测与 KD 模块核对分属两轮，均未跟踪内部调用。

## 实例怎样收到 IRP

1. **注册**：`DriverEntry` 向 `FltRegisterFilter`（`73700`）提交 `FLT_REGISTRATION`。操作表按主码列 pre、post 和跳过条件，以 `IRP_MJ_OPERATION_END` 结束。可核注册发布（`74351–7435F`）、遍历操作表（`5A85E`）、按主码取回调（`1C420–1C4C9`）。
2. **开始与附加**：`FltStartFiltering`（`50D30`）经 `FltpDoVolumeNotificationForNewFilter`（`50D70`）检查已有卷，新卷另行通知。自动或手动附加成功才有实例，`InstanceSetupCallback` 可返回 `STATUS_FLT_DO_NOT_ATTACH`。Start 返回前须能接回调，成功时也可有零个实例。
3. **分派**：同一 [frame][frames] 中按卷、主码和跳过条件选实例。`B2FE–B354`、`6F145–6F1AD` 的分页、缓存筛选限读写等适用操作。

宿主从 `FltpPassThroughInternal`（`AD40`）进入，`FltpMoveIrpToCallbackData`（`EC60`）按 IRP 和当前 `IO_STACK_LOCATION` 填前两项。每层另收 `FltObjects`。

| 回调看到什么 | 来自哪里、怎样使用 |
|---|---|
| [FLT_CALLBACK_DATA][cbd]（CBD） | `EC74/EC7E/ECC0/ECC8` 可核 `IoStatus.Status`、指针宽的 `Information`、发起线程 `Thread` 和 `RequestorMode`。pre 读到当时的状态。 |
| [FLT_IO_PARAMETER_BLOCK][iopb]（IOPB） | `Data->Iopb` 指向当前参数。`IrpFlags` 来自 IRP，主次码和 `OperationFlags` 来自栈位置。CREATE 看选项、共享和访问上下文；SET_INFORMATION 看类别、长度和 `InfoBuffer`。 |
| `FLT_RELATED_OBJECTS` | 给出本层过滤器、卷、实例和文件对象（FO）等。下行还按当前目标填 IOPB 的 `TargetInstance` 和 `TargetFileObject`（`B3C5–B3E3`）。 |

**普通 CREATE**：即使没有 EA，`ED4B–ED57` 也置 `SYSTEM_BUFFER`，CBD `Flags=0x9`；`68BF` 加 `POST_OPERATION` 后为 `0x80009`。IOPB 的 `IrpFlags` 和 post 第四参另计。

**请求者**：`FltGetRequestorProcess`（`106F0`）对 IRP 调 [`IoGetRequestorProcess`][request]，须考虑请求线程的附着状态。`FltGetRequestorProcessId`（`106A0`）从该进程取 PID。失败分别返 `NULL`、`0`。`10713` 仅对非 IRP 取当前进程，不可用工作线程 PID 补缺。

## 谁继续请求，谁收到完成

`FltpPerformPreCallbacksWorker`（`B190`）逐层调用 pre，`FltpHandlePreCallbackReturnStatus`（`D8D0`）解释其决定。下表是[公开 pre 约定][pre]，返回值省去 `FLT_PREOP_` 前缀。

| 决定 | 后续动作 |
|---|---|
| `SUCCESS_NO_CALLBACK` | 继续向下，本层不收 post。 |
| `SUCCESS_WITH_CALLBACK` | 继续向下，记下本层 post 和可空的 `CompletionContext`。 |
| `SYNCHRONIZE` | 可传完成上下文。对适用的 IRP，保证本层 post 在 pre 的线程上下文中、至多 `APC_LEVEL` 执行。 |
| `COMPLETE` | pre 填终态 `Data->IoStatus`，停止下行，跳过本层 post；仍通知此前要求 post 的上层。 |
| `PENDING` | 暂停 IRP 下行。只登记 pre 也可稍后决定。Fast I/O 不能这样挂起。 |

WITH 和 SYNCHRONIZE 均须登记 post。若仅登记 post，下行经过该层也记下它，回调时 `CompletionContext=NULL`。

**挂起后交还**：持有者对原 CBD 调一次 [`FltCompletePendedPreOperation`][pendpre]（`#49/D1A0`），可交回两种 `SUCCESS_*`（至多 `APC_LEVEL`）或 `COMPLETE`（至多 `DISPATCH_LEVEL`）。仅 WITH 可带完成上下文；不能补交 SYNCHRONIZE 或再交 PENDING。

**下发和完成**：两层都要求 post 且放行时，**高 pre → 低 pre → 下层 I/O → 低 post → 高 post**。下层返回 `STATUS_PENDING` 时 IRP 已下发。终态从 `FltpProcessIoCompletion`（`6500`）追到 `FltpPerformPostCallbacksWorker`（`6800`）。

[普通 post][post] 可在别的线程、最高 `DISPATCH_LEVEL` 执行。返回 `FLT_POSTOP_FINISHED_PROCESSING` 后继续向上；允许保留的 IRP 可返回 `FLT_POSTOP_MORE_PROCESSING_REQUIRED`，再用 [`FltCompletePendedPostOperation`][pendpost]（`#48/12740`）恢复。

**同步操作与同步 post**：`FltIsOperationSynchronous`（`165B0`）对 IRP 调 `IoIsOperationSynchronous`，非 IRP 返回真。同步 FO 不能决定下层是否内联完成、本层是否要求同步 post 或后续 pre 挂起时是否等待。

* 普通 CREATE 已同步，非排空的 post-create 在发起线程、`PASSIVE_LEVEL` 执行，用 WITH 即可。[同步说明][sync]提醒异步读写不要请求 SYNCHRONIZE。`6B22–6B37` 另判失败和 `STATUS_REPARSE`（`0x104`）；收到 post 不保证打开成功。
* SET_INFORMATION 等可由 pre 直接要求同步。宿主可查下层栈复制（`BE86`）、完成分支（`13100`）、等待（`BEE0/C1A0`）、原线程 post（`BF25`）、清位与恢复（`BF3C`、`6298–62CD`）。

**挂起时谁继续**：pre 直接返回 SYNCHRONIZE 且有完成节点时，`D979–D9C4` 可置 `_IRP_CTRL.Flags`（`+0x4`）的 `0x8`。后续 pre 挂起与交还各查一次：

| `0x8` | 返回 PENDING（`B774`） | `FltCompletePendedPreOperation`（`D23B`） |
|---|---|---|
| 置位 | `B786` 进入可取消等待 | `D2E7–D303` 保存决定并唤醒等待线程 |
| 未置位 | `BB9C` 返回 `STATUS_PENDING` | `D271` 调 `FltpInternalCompletePendedPreOperation`（`D3E0`）续办 |

**可取消等待**：`FltpCancellableWaitForIo`（`DD50`）调 `FsRtlCancellableWaitForSingleObject`。若返回 `STATUS_THREAD_IS_TERMINATING` 或 `STATUS_CANCELLED`，`DD9C` 调 `IoCancelIrp`，`DDBC` 再以 `KernelMode` 非警醒等待。前者原样传回，后者转 `0`。事件到达后另取 pre 决定或 I/O 结果。

## 每层留下什么

允许改参的 pre 修改 IOPB 后须调 [`FltSetCallbackDataDirty`][dirty]（`19020`），置 CBD `Flags` 的 bit 31（`0x80000000`）；只改 `IoStatus` 无需标脏。`FltClearCallbackDataDirty`（`1A400`）、`FltIsCallbackDataDirty`（`12B10`）分别清除、测试该位。

两版 PDB 的 `_COMPLETION_NODE` 长 `0x80` 字节，含 `InstanceLink`（`+0x10`）、`InstanceTrackingList`（`+0x20`）、`Context`（`+0x28`）、`DataSnapshot`（`+0x30`）和 `Flags`（`+0x78`）。

* **下行**：各层 pre 共用 `Data`（`B3C5/B689`）。`DataSnapshot` 浅拷贝入层 IOPB（`B478/B5A7`，`0x48` 字节）。`B7C1–B823`、`1330D–133BB` 处理 Dirty 和目标更新，`B81A` 清公开 Dirty 位。
* **回卷**：`6AD8` 令 `Data->Iopb` 指向节点副本，`6B64–6B8C` 构造关联对象。`6CF1` 取本层 `Context` 作第三参，`6CF5` 传同一 `Data`，`6CFC` 置第四参为 `0`，`6CFF` 调普通 post。`IoStatus` 随 CBD 上传，post 不逐层清 Dirty。

**改参怎样影响排空**：节点 `Flags` 的 `0x8` 阻止直接清理，与 `_IRP_CTRL.Flags` 的 `0x8` 分属不同字段。以缓冲指针为例：

1. 装载时 `FltpBuildParameterOffsetTable`（`85364 | 8D3C0`）调 `FltpGetParameterOffsets`（`854A4 | 8D500`，两版前 480 字节相同）生成参数偏移表。磁盘零填充不能代替运行时表项。
2. `FltpProcessDirtyData`（`13130 | 1A210`）有节点且两侧参数解析成功才比较入层与当前缓冲指针。宿主 `132DA` 判为不等时在 `13432` 置节点位 `0x8`（客体 `1A512`）。主码不变时，CREATE 比较 `EaBuffer`，SET_INFORMATION 比较 `InfoBuffer`，均在 IOPB `+0x38`（`fltKernel.h:323,415`）。READ/WRITE 另有 MDL 分支。

**推断示例**：SET_INFORMATION 的目标 FO、`InfoBuffer` 进高层时为 A、P。高层合法改为 B、Q 并标脏，下层 pre/post 见 B、Q，高层 post 仍见 A、P。只在 P 内改名不触发地址差异，恢复指针也无法恢复旧名，须另存内容。

`CompletionContext` 只连接本次操作、本实例的 pre/post。`FilterContext[4]` 与排队字段共用存储，限本过滤器处理或合法挂起期间使用。不可跨层存值或凭已交还的 CBD 地址识别轮次。跨 I/O 状态按对象选上下文。

## 查名、生成 I/O 与提供者缓冲

[`FltGetFileNameInformation`][name]（`#112/2390`）用当前 CBD；`FltGetFileNameInformationUnsafe`（`#113/5C8D0`）收显式 FO，由调用方检查时机。OPENED 保留打开时的拼法，NORMALIZED 请求规范名。pre-create 即使查到名字，仍可能因缺叶而打开失败。

[查询方法][options]与格式分开。DEFAULT 在可安全查询文件系统时先查缓存；FILESYSTEM_ONLY 直接查文件系统；CACHE_ONLY 不下发；ALWAYS_ALLOW_CACHE_LOOKUP 在不宜下发时仍可查缓存。分页 I/O、清理完成、非空顶层 IRP 或所有 APC 禁用时须防重入。

* **入口**：`23B2/23FF/2408` 可早退，`2412–245B`、`2623–263E` 区分查缓存和下发资格。`2449/2578` 测 POST 位（`0x80000`），`2584–259B` 查成功状态和 `STATUS_REPARSE`，未要求整个 `Flags` 等于固定值。拒绝不一定返 `STATUS_FLT_NAME_CACHE_MISS`。
* **引用**：`24E4` 分配名称生成上下文，`2511` 调 `FltpGetFileNameInformation`（`2980`），`2547–254F` 交出名字对象引用。`2555` 释放临时上下文后该引用仍有效。
* **缓存**：`29E5/29F3` 按实例取回调节点，`2A15/2A2F` 继续查找。未命中时 `2EB6/2EBD` 判能否继续，允许时在 `2ED0` 构名。`3029/313F` 插入缓存另有条件。
* **按需规范化**：`FltpGetNormalizedFileName`（`5BB60`）可在 `5BB80` 或 `5BCDE` 调 `FltpCallOpenedFileNameHandler`（`71E20`）。无对应提供者时，`71FC5` 转到 `FltpGetOpenedFileName`（`5CA80`）。若 FO 的 `FsContext`（`+0x18`）非空，`5CA98` 转入 `FltpGetFileName`（`5CCA0 | 5DF40`）。

**何时改查类 9（两版静态）**：普通非卷打开时，若名称格式的低字节为 `1`，首选 `FileNormalizedNameInformation`（类 48）。宿主在 `5CD74/5CDFF` 调 `FltpQueryInformationFile`，遇 `STATUS_BUFFER_OVERFLOW` 可扩容并循环重查。

* 宿主的类 48 成功路径在 `5D0E2` 置 `0x1000`。回到 `FltpGetNormalizedFileName`，按需解析流名（`5BC56`）；`5BC6A` 见该位已置就跳过 `5BC79` 的 `FltpExpandShortNames`。
* `STATUS_NOT_IMPLEMENTED` 直接转为 `STATUS_FLT_INVALID_NAME_REQUEST`（`5CECD/5D0ED | 5E146/5E632`）。
* 类 48 返回 `STATUS_INVALID_PARAMETER`、`STATUS_NOT_SUPPORTED` 或 `STATUS_INVALID_INFO_CLASS` 时，须再区分以下路径（`5CE11–5CEC8 | 5E11E–5E145、5E555–5E59F、5E5FF`）：
  * FAT 上，FO 带 `FO_STREAM_FILE` 且名称为空时有拒绝分支。操作属性含 `0x2` 的 post 遇到空名 FO，另有返回空结果的分支。
  * 普通分支先在内部标志（`+0x28`）中置 `0x2000`，再检查 `0x4000`：已置位则拒绝，否则改查 `FileNameInformation`（类 9）。

**解析与归还**：`FltParseFileNameInformation`（`54EB0`）只切分已有 `Name`。普通带叶的本地路径在 `54FFC–55031` 从卷、共享前缀起算，`ParentDir` 含叶前的 `\`。切片借用同一缓冲，按字节计长；用完调 `FltReleaseFileNameInformation`（`555D0`）。根和短名的输出须另测。

**名称提供者**：据 `fltKernel.h:2045–2072,2081–2089`，`GenerateFileName` 接收管理器给的 `PFLT_NAME_CONTROL`。`FltpCreateFileNameInformationWorker` 在 `5B84B–5B88F` 分配初始化，`5B8F0–5B914` 交给提供者。PDB 的 `_FLT_NAME_CONTROL` 仅有 `0x10` 字节的 `Name`，位于私有 `_NAME_CONTROL`（`0x120` 字节）开头。

* `FltpInitNameControl`（`5EA50`）起始长度为零，内嵌容量 254 字节。提供者调用 [`FltCheckAndGrowNameControl`][grow]（`#34/5C2D0`）传所需**总字节数**。本版为一个 WCHAR 留空间，`0xFFFF` 返回 `STATUS_NAME_TOO_LONG`。
* 容量不足时，`FltpReallocNameControl`（`5C320`）分配至少 `0x400` 字节，较大时取 `NewSize + 0x202`，按 `Name.Length` 复制，公开 `MaximumLength` 封顶 `0xFFFE`。成功后须重读 `Name.Buffer`，不可自行更换或释放；回收见 `FltpCleanupNameControl`（`5E530`）。这些私有尺寸不能用来构造客户端对象。

### 客户持有的同步查询

从实例发起的[同步 I/O][send] 从它下方开始，较低实例仍可能收到回调。以下两版静核限原实例、同一有效打开、普通非分页查询、无下层回调和换缓冲。**客户独占自己分配的 CBD；回调借来的 CBD 不可自行复用或释放。**

`FltQueryInformationFile`（`#201`，`602D0 | 6F890`）和下节六参卷查询分别用普通分配和 Ex(0)，填四项，调用 `FltPerformSynchronousIo`（`#189`，`A5E0 | AAD0`），读结果再释放。文件包装器的分配、同步、释放点为 `602FC/60351/6036D | 6F8BC/6F911/6F92D`。

**客户直接调用时**（`fltKernel.h:388–396,444–452,1199–1290,3001–3047,3440–3451`）：用 `FltAllocateCallbackData`（`#10`，`7680 | 64C0`）或 `FltAllocateCallbackDataEx`（`#11`，`13710 | 17650`）传入实例和 FO。新分配或复用后，在原 `Data->Iopb` 填主码及对应的三项参数：

| `MajorFunction` | `Parameters` 成员 | 要填的字段 |
|---|---|---|
| `0x05` | `QueryFileInformation` | `Length`、`FileInformationClass`、`InfoBuffer`，如类 5 用 24 B |
| `0x0A` | `QueryVolumeInformation` | `Length`、`FsInformationClass`、`VolumeBuffer`，如类 3 用 24 B |

保留其余初值，次码、`OperationFlags`、`IrpFlags`、`Reserved` 为零，不手填线程、模式、Dirty 或结果。实例、打开及独立、对齐、可写的内核缓冲须有效至同步返回。两个 Target 可留空：`FltpBuildRequest`（两版 `C240`）在 `C2AC–C2C8` 优先用 `TargetFileObject`，空则取私存 FO。起点和设备由私存实例、设备决定，无须填 `TargetInstance`。未验证跨对象重定向。

**从分配到完成**（两版静态，末值为路径推断）：

1. 新 CBD 的 `Flags=0x10001`（IRP、GENERATED_IO），`Thread=NULL`、`KernelMode`，IOPB 与 `IoStatus` 清零。初始零状态不能当作完成。普通分配和 Ex(0) 尚无 IRP；Ex(1) 可[预分配 IRP](../Development/Reviews/114-CallbackDataEx.md)，存入 `_IRP_CTRL+0x30`（`13795 | 176D5`）。
2. 普通查询在 `PASSIVE_LEVEL` 调同步入口。由 `Data−0xE8` 定位控制块，从 `+0x48` 取发起实例，`A661 | AB61` 取其 `RundownRef`（`+0x8`），`A6E4 | ABE7` 记当前线程。宿主 `A710` 调 `FltpGetNextCallbackNodeForInstance`（`9D40`）。`A71A | AD3D` 先查已有 IRP，缺失才在 `A730 | AD56` 分配。
3. `A771 | AD97` 调 `FltpBuildRequest`，文件和卷查询分别在 `C345`、`C3A8` 构包。输出地址进 IRP 的 `SystemBuffer`，CBD 加 `SYSTEM_BUFFER` 成 `0x10009`；这不强设 `IRP_BUFFERED_IO`。经 `FltpPassThroughInternal` 和旧式处理路径下发（`BDD1 | B451`）。完成例程 `13100 | 1A1E0` 通知事件、返回 `STATUS_MORE_PROCESSING_REQUIRED`，挂起则等完成。
4. `CF73/CF79 | 41E8/41EE` 复制状态和全宽计数。`68BF | 5145` 加 POST 位，早于 `6986 | 51DE` 的零节点判断；`6E7C | 571A` 恢复内嵌 IOPB，`A8BD | AEF6` 还实例保护。因此该路径预计为 **`0x10001 → 0x10009 → 0x90009`**，未实测。下层改变缓冲还可能涉及 `NEW_SYSTEM_BUFFER`，不可按固定终值判断成功。

**同步入口返回 `VOID`**。读同一 CBD 的 `IoStatus.Status` 和 `ULONG_PTR Information`；只有两种包装器的可选 `PULONG LengthReturned` 取低 32 位。实例保护失败返 `STATUS_FLT_DELETING_OBJECT`，线程仍空；临时分配 IRP 失败返 `STATUS_INSUFFICIENT_RESOURCES`，线程已写。两例均未下发，`Flags=0x10001`、计数为零。实际下层失败保留完成计数，不能由状态码推定缓冲有效。

**读完再复用或释放**：`FltReuseCallbackData`（`#231`，`18AF0 | 3DE0`）清相关 MDL 链，有 IRP 才调 `IoReuseIrp`（`18B0C | 3DFC`）。保留该 IRP、所有权和私存发起对，清 CBD 和 IOPB，重建指针与 `0x10001`，下次重新填参。同步调用不代为释放；`FltFreeCallbackData`（`#92`，`7720 | 6560`）后不得再用。

`FltIsIoCanceled`（`#165`，`198A0 | 1D9C0`）对非 IRP 返 `FALSE`；对 IRP 只读当时的 `Irp->Cancel`，不发起取消。仅凭 `IRP_OPERATION` 不能认定可查询无 IRP 的闲置 CBD。

**查名另有路径**：宿主私有 `FltpQueryInformationFile`（`637B0`）可直接建 IRP。类 48 在 `638B9–638D0` 可核 `Flags=4`（`IRP_SYNCHRONOUS_API`）、主码 5、原 FO 和 `SystemBuffer`，`638DD–638ED` 设完成例程和 `Control=0xE0`，`638F1` 下发。`63953` 可调 `FltpCancellableWaitForIo`。查名不一定经过 `#201`，也不一定发包。

## 打开卷和查询卷信息

**取设备名**：`FltGetVolumeName`（`#152`，`624C0 | 71CD0`，项目 `@17`）在至多 `APC_LEVEL` 接收卷、可选 `PUNICODE_STRING VolumeName` 和可选 `PULONG BufferSizeNeeded`（`fltKernel.h:2904–2912`）。所需字节数 L 取 `DeviceName.Length`，不含终止符。探长或容量不足返 `STATUS_BUFFER_TOO_SMALL`，短缓冲的 `Length` 清零；足长用 `RtlCopyUnicodeString` 复制。**成功也向非空第三参写 L。** Ctx 在 `CtxInit.c:775` 传空第二参探长，`:793–794` 按 L 分配，`:811` 再取计数名，不能假定末尾有 NUL。

下列三项均为 `PASSIVE_LEVEL` 的 `NTSTATUS FLTAPI` 入口（`fltKernel.h:3242–3254,4394–4404,3567–3578`），均已核两版：

**三参 `FltOpenVolume`（`#177`，`66700 | 628A0`）** 接收实例、必填的 `PHANDLE VolumeHandle`、可选的 `PFILE_OBJECT *VolumeFileObject`。卷的 `Flags & 1` 非零即返 `STATUS_INVALID_PARAMETER`。否则取卷 `DeviceName` 作对象名，`OBJECT_ATTRIBUTES.Attributes=0x240`（内核柄、忽略大小写），访问 `0x100180`（同步、读写属性），共享读、写、删除（`7`），`FILE_OPEN`（`1`），选项 `0x20`（同步非警醒）。宿主调用私有 `FltpCreateFile`（`564E0`），另传内部值 `0x900`。卷标志和内部值均不占公开参数。

**五参 `FltQueryVolumeInformation`（`#204`，`66680 | 62770`）** 接收实例、`PIO_STATUS_BLOCK Iosb`、缓冲、`ULONG` 长度和 `FS_INFORMATION_CLASS`。先调 `FltOpenVolume(Instance, &Handle, NULL)`，失败直接返回。成功后把柄和原后四参交给 `ZwQueryVolumeInformationFile`，保存查询状态，调一次 `ZwClose`，返回所存状态。

**六参 `FltQueryVolumeInformationFile`（`#205`，`13670 | 175B0`）** 接收实例、已有 FO、缓冲、`ULONG` 长度、`FS_INFORMATION_CLASS` 和可选 `PULONG LengthReturned`。`13691 | 175D1` 以原实例、FO 和 `Flags=0` 调 `FltAllocateCallbackDataEx`，失败直接返回，不写长度。`136AB | 175EB` 起填 `IRP_MJ_QUERY_VOLUME_INFORMATION`（`0x0A`）及原类别、长度和缓冲，`136C9 | 17609` 同步执行。取 CBD 的状态、按需写计数低 32 位，`136E5 | 17625` 释放 CBD，返回所存状态。

另按完整函数独立核对：两版 `#152` 各 113 B、`#205` 各 141 B，同名函数仅相对位移有别。项目的[卷查询](FastFatIo.md#已有文件或目录上的六参查询)另限 FO 和类别。

## 普通文件刷新

`FltFlushBuffers(Instance, FileObject)` 是 `PASSIVE_LEVEL` 的两参 `NTSTATUS FLTAPI` 入口（WDK `fltKernel.h:3604–3631`）。两版 `#90`（`67040 | 76DD0`）原样传实例与 FO，在 `6704A | 76DDA` 以 `FlushType=0`、源 CBD 为 `NULL` 调 `FltFlushBuffers2`（`#91`，`165F0 | 1B460`）。扩展入口从 Windows 10 19H1 起声明。

1. **分配**：按目标设备栈深调 `IoAllocateIrpEx`（`1662B | 1B49B`），失败返 `STATUS_INSUFFICIENT_RESOURCES`。再调私有 `FltpAllocateIrpCtrlInternal`（`16655 | 1B4C5`）；失败在 `1673B | 1B5AB` 释放 IRP，保留分配错误。
2. **绑定**：控制块 `+0x30` 持 IRP，`+0x4` 置所有权位 `0x01000000`，`+0x48/+0x70` 记发起实例和 FO。CBD（`+0xE8`）标志 `0x10001`。普通路径写 `IRP_MJ_FLUSH_BUFFERS`（`0x09`，`166A7 | 1B517`）、次码 `0`（`166C8 | 1B538`），无查询缓冲或长度。
3. **发送**：`166CF | 1B53F` 调 `FltPerformSynchronousIo`。取保护失败为 `STATUS_FLT_DELETING_OBJECT`。普通路径用已有 IRP 构包，成功进 `FltpPassThroughInternal`（`A89E | AED7`），按需继续旧式处理。构包失败也还保护。
4. **返回**：`166D4 | 1B544` 取 CBD 的 `IoStatus.Status`，`166DA | 1B54A` 调 `FltFreeCallbackData`，原样返回所存状态，无字节数判据。自有 IRP 在宿主经 `FltpFreeIrpCtrl` 释放，客体在 `67FD` 调 `IoFreeIrp`。

扩展入口按 `1/2/4/8` 的优先次序选次码 `1/2/3/4`（刷新并清缓存、仅文件数据、不做设备同步、仅数据同步）；有源 CBD 才调 `FltPropagateIrpExtension`，失败释放新 CBD。两版包装和扩展函数各长 21、348 B，分别屏蔽 1、9 处外部相对位移后字节相同。宿主另核 IDA 与磁盘三段共 94 B；客体据磁盘 PE/PDB。未据此推定内部辅助函数布局相同或设备已持久化。

## 同一文件的两次打开，何时撤掉上下文

**公开约定**：同一实例的 `STREAMHANDLE` 跟随 FO。复制句柄仍指向同一 FO；重开同一流可得另一 FO。`STREAM` 跟随流，可跨 FO；`FILE` 跟随文件，可跨流。均受文件系统支持范围限制。

**能力与关联**：两版 `FltSupportsStreamContexts`（`#259`）和 `FltSupportsStreamHandleContexts`（`#260`）[共用入口](../Development/Reviews/108-StreamSupport.md) `12C30 | 199D0`。核 `FO->FsContext` 所指流头的 `Flags2 & 0x02`（`FSRTL_FLAG2_SUPPORTS_FILTER_CONTEXTS`；WDK `ntifs.h:21812,24539–24549`）。返回真只表示支持，不保证已有关联、Get/Set 成功或两类寿命相同。

`FltGetStreamContext`（`8830 | 7A30`）经 `FltpGetStreamListCtrl`（`8B90 | 7D90`，`Create=0`）从实例的 `Volume` 取 `OwnerId`，按 `FO->FsContext` 查已有 FsRtl 槽，再按实例取 STREAM。删除 FO 时不能依赖其卷参数块（VPB）定位流。

| 时点 | 对这次打开的意义 |
|---|---|
| [`IRP_MJ_CLEANUP`][cleanup]（`0x12`） | 本 FO 的末柄已关，仍可有内核引用；不能假定 STREAMHANDLE 已摘或流已消失。 |
| [`IRP_MJ_CLOSE`][close]（`0x02`） | FO 末引用消失，进入最终关闭。要取流句柄上下文应在 pre-close 查，不能等 post-close。 |
| 流拆除 | 文件系统经 [`FsRtlTeardownPerStreamContexts`][fsrtl] 清流头关联，调登记的释放例程。多个 FO 可共用流头，单个 CLOSE 不能确定此时点。 |

**普通仅 pre 的 CLEANUP/CLOSE**：CBD `Flags=1`（IRP），沿用原线程、模式和 `IoStatus`。IOPB 传 IRP 标志、栈标志和主次码，参数区清零。`CompletionContext` 初值 `NULL`。按 [pre 约定][pre]，两者均可 PENDING 或以成功状态 COMPLETE，过滤器不得使它们失败。

**CLOSE 清理**：正常路径在本帧 pre 结束、下发前检查清理（`BB15/BC49`）。提前 COMPLETE（`BC13`）和挂起交还（`D703/D8A8`）也有对应路径。摘除同一 FO 上各实例的柄槽可沿下列符号追查：

`FltpCleanupStreamListCtrlForFileObjectCloseWithStreamListCtrl`（`13550`） → `FltpRemoveAllStreamHandleContextsForFileObject`（`56DC0`） → `FltpDeleteContextList`（`56DF0`）。

**摘除与释放**：[删除关联][delete]后，新的 Get 不再命中旧值；已有引用仍须逐份 `FltReleaseContext`（`3920`）。末引用才触发清理，高 IRQL 下可转工作线程（`3D52/3C0F`）。FsRtl 释放通知、CLOSE 或 TeardownComplete 均不能证明客户的 `ContextCleanupCallback` 已执行。

**样例**：Microsoft Corporation 的 WDK Ctx 在 `CtxInit.c:137–188` 登记操作。`operations.c:123,143,230,315` 的 post-create 依次查名、处理 STREAM、STREAMHANDLE、FILE，`406–645` 是 CLEANUP、CLOSE 的 pre。这些是源码调用点。

## 实例拆卸时，哪些 post 只做清理

**手动拆卸先询问过滤器**。卸载、撤卷等强制拆卸跳过询问（`fltKernel.h:1708–1727`）。手动路径传给 `FltpCommonDetachVolume`（`6C830`）的第五参决定后续执行者：

* 控制请求：`FltpCommonDeviceControl` 在 `57FE6` 调 `FltpDetachVolume`（`51238`），`51373` 置第五参 `0`，`51378` 进入公共函数。
* 内核调用：`FltDetachVolume`（`6C810`）在 `6C814` 传 `1`，`6C819` 进入公共函数。客体内核入口 `6C220` 的 20 B 与宿主相同，公共函数在 `6C240`。

宿主 `6C84B` 按过滤器、卷和可选实例名取实例引用，`6C885` 调 `FltpDoInstanceDetachNotification`（`4D69C`）。`_FLT_FILTER.InstanceQueryTeardown`（`+0x118`）为空返 `STATUS_FLT_DO_NOT_DETACH`，否则 `4D6F2` 以 `Flags=0` 调用。负值时还引用，本次不拆。

`6C890` 分流。控制路径 `6C8EA` 直接调 `FltpFreeInstance(I, 1)`；内核路径准备成功后在 `6C8DB` 以队列号 `1` 提交 `FltpCommonDetachVolumeWorker`（`49580`），由它在 `49592` 调同一函数。调用方不等工作项，谁先返回不定。第二参 `1` 表示手动拆卸，`708C3–708FF` 原子争取拆卸权。

**工作项限流**：两版 `_GLOBALS.ThrottledWorkCtrl`（`+0x1260`）三行上限先设 10，前两行改 30（`8476A/847A5/847B2 | 8C76A/8C7A5/8C7B2`）。宿主 `FltpQueueThrottledWorkItem`（`15700`）有名额时增计数，解锁后调 `ExQueueWorkItem`，否则入 `PendingList`。`495B2` 调 `FltpDequeueThrottledWorkItem`（`196D0`），有待处理项就移交名额，否则减计数。

**两版静态**：`FltpFreeInstance`（`70840 | 64C10`）按以下顺序退役实例。两次通知各自要求对应回调非空且原因不为 `0xFFFFFFFF`。

1. 标记回调删除（`70949 | 64CE2`），通知 TeardownStart（`70978 | 64D10`）。据 WDK `fltKernel.h:1777–1792`，此时仍可有操作回调在执行，过滤器可恢复挂起操作。
2. **仅当 `TrackCompletionNodes`（实例 `+0x128`）非空时**，才依次调用 `FltpDrainActiveCompletions`（`709BF | 64D40`）、等待在途操作结束（`OperationRundownRef`，实例 `+0x38`，`709CA | 64D4B`）、释放实例对跟踪结构的引用。
3. 已有回调结束后通知 TeardownComplete（`70A4F | 64DB4`），再由 `FltObjectDereference` 归还实例引用，`70A92 | 64DDF` 调 `FltpObjectRundownWait`。宿主该函数（`664B0`）在 `664D1/664D7` 等 `_FLT_OBJECT.RundownRef`（`+0x8`），与上一步的操作保护分开。随后清剩余关联（`71150/71186/712D3`）和实例上下文（`7135D–71362`）。

### 哪些完成节点可以直接清理

两版 PDB 中，`_COMPLETION_NODE_TRACKING_LIST` 有 `Lock`、`ActiveList`、`WaitingList` 和 `TrackCtrl`（`+0x28`）；`_TRACK_COMPLETION_NODES.DrainingRefCount` 在 `+0x4`。

**两个入口（宿主静态）**：`FltpLinkCompletionNodeToInstance`（`DDE0`）检查实例 `Flags`（`+0x50`）的 `0x2`。未标删时可入 `ActiveList`。拆卸须同时考虑正要挂链和已挂链的节点。

两处直接清理的前提是 CBD `Flags` 的 `0x2` 和 `FltpOperationFlags` 表项的 `0x1` 均为零。表索引取 `Major+0x16` 的低字节。两版中 CREATE、SET_INFORMATION、CLOSE、CLEANUP 的表值依次为 `0x42`、`0`、`5`、`4`，CLOSE 因此被排除。对满足这两项的普通 IRP，再看节点 `Flags`：

| 入口 | `0x8` 为零：可调用 `DrainCompletionNode`（`14F8`） | `0x8` 置位 |
|---|---|---|
| 已标记删除，新节点正要挂链 | `E044` | `DF93–DFC9` 入 `WaitingList`，节点置位 `0x4`，写原 IRP 的 `Cancel` |
| `FltpDrainActiveCompletions` 排空已挂节点 | `17167` | `1703B–170F6` 转入 `WaitingList`，再置位 `0x20` |

**转入等待链的已挂节点**：先取取消锁，放跟踪队列锁后调 `FltpCancelIrp`（`1700`）。它置 `Cancel` 并原子取走取消例程，有则调用，否则放取消锁。普通回卷（`6A24–6A58`）也可能经取消锁同步。入链不保证调用取消例程或取消成功。

**直接清理只通知一次**：`DrainCompletionNode` 持跟踪队列锁，先置原节点 `Flags` 的 `0x10`，再复制节点和本层 IOPB。FO 非空且主码非 CLOSE 时另取 FO 引用。增加 `DrainingRefCount` 后放锁（`15DF`），调 post（`16AA`），归还所取 FO 引用和一份操作保护。普通回卷（`69AF–69DC`）在同锁下见 `0x10` 就还跟踪引用，不再调 post。跟踪存储可比实例活得久。

清理副本 CBD `Flags=0xC0000`（仅 `DRAINING_IO` 和 `POST_OPERATION`），`IoStatus` 为 `STATUS_FLT_POST_OPERATION_CLEANUP / 0`，`Thread=NULL`，无原 IRP，IOPB 独立。第三参仍为本层 `CompletionContext`，第四参为 `1`（`FLTFL_POST_OPERATION_DRAINING`）。**清理可先于下层完成**（WDK `ntstatus.h:15013–15019`），不能据此判定 IRP 已取消。只清本层状态，返回 `FLT_POSTOP_FINISHED_PROCESSING`。

## Windows 客体实际记录了什么

**同步 CREATE 实测**：Hyper-V，Windows 11 Enterprise 26H2 x64 `26300.9457`。客体磁盘 `fltMgr.sys` 为 `10.0.26100.9278`（SHA-256 `33fe4804a039e5d52c53a3a656ebf6aa1ea767e955ca7ff1643e8ac55c2c7a09`），`ntoskrnl.exe` 为 `10.0.26100.9457`，`fastfat.sys` 为 `10.0.26100.9444`。记录取自有界遥测版观察器；未加遥测的对照版没有采到回调行。

**复测**：在独立 FAT16 卷手动附加三个只观察 CREATE 的实例（frame 0）：高 `370198.63` 仅 pre，中 `370198.62` pre/post，低 `370198.61` 仅 post。两进程分别对已有文件、同目录缺叶调 `NtOpenFile`，传 `OpenOptions=0x60`（同步非警醒、非目录）。记客户端 PID/TID，两层 pre 核名，中层 pre 用 `CompletionContext` 传各例独有的 cookie，post 核指针。

按客体性能计数器（QPC）排序，两例均为 **高 pre → 中 pre → 低 post-only → 中 post**。

| 目标 | 客户端 PID/TID | 两次 pre：Status / Information | 两次 post：Status / Information | 低层 cookie | 中层 cookie |
|---|---|---|---|---|---|
| 已有 | `4444/5524` | `00000000 / 0` | `00000000 / 1`（`FILE_OPENED`） | `NULL` | 精确匹配 1 |
| 缺叶 | `5980/5284` | `00000000 / 0` | `C0000034 / 0`（`STATUS_OBJECT_NAME_NOT_FOUND`） | `NULL` | 精确匹配 2 |

* 八条记录的 `FltGetRequestorProcessId(Data)`、`PsGetThreadId(Data->Thread)` 均匹配客户端。`PsGetCurrentThreadId()` 恰等于原 TID，无法检验跨线程归属。均为 `RequestorMode=UserMode`、IRQL 0（PASSIVE）。
* `NtOpenFile` 无处置参数。选项 `1` 表示 `FILE_DIRECTORY_FILE`；`Create.Options=0x01000060` 的高字节 `1` 才是 `FILE_OPEN`（`ntifs.h:7722–7729`、`wdm.h:7460–7478`）。关联对象匹配，主次码、`OperationFlags` 和 post 第四参均为 0。共享 `7`，访问 `0x00100081`，`IrpFlags=0x00000884`，CBD `Flags` 从 pre `0x00000009` 到 post `0x00080009`。
* 高、中、低层原有 `2/4/4` 条。低层 post 不读名；两客户端各一条在名称与 cookie 界定的区间外，均剔除。见 `Kernel-R2/REPORT.md` 和 `132-kernel-verdict.json` 的 `Observed`、`TraceSources`（JSON SHA-256 `bb124fc7a05d1dd38a661a4d616049c212c371ec7f501ff06db943ba348a9a0f`）。

已有文件读回 47 字节，缺叶未获句柄。八条记录只核公开回调，未记 CBD、IOPB 地址、文件系统入口、完成例程或用户 `IO_STATUS_BLOCK`。不能从间隔推断下层完成方式，也不能用 post 读数代填用户结果。

**另一次 KD 只核模块身份**：原模块列表两次未列出 FltMgr，不能据此判定未加载。执行 `.reload /s fltmgr.sys;lm t m fltmgr;g` 后，AMD64 客体显示映射大小 `0x9A000`，可复现构建标记 `54AD72BC`（`evidence.json`，SHA-256 `79ca94e6d70e771352a007b2b1078b7a922c4a2e33f48c4d3ea695980193823a`）。两项与 `10.0.26100.9278` 参考磁盘件吻合；标记不表示日期，也不足以证明整像字节相同。此次没有观测上述函数执行。

**尚待实测**：记录两层改参前后的 IOPB 和缓冲、挂起交还者与同步 post 的线程；同流双开并另持上下文引用，分看 CLEANUP、CLOSE、并发拆卸、排空和末次释放。查名须记查询状态、`Name`、解析前后切片和下层请求。自有 CBD 同步查询、卷操作和刷新均无本次运行记录。结论不外推至其他文件系统、NT 5.2 或 i386。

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
