# Windows Filter Manager：一次文件 I/O 怎样经过各层实例

同一帧内，FltMgr 按实例高度从高到低调用操作前回调（pre），各层放行后才下发。约定的操作后回调（post）逆序执行。**普通 post 见本层入参的浅副本和当前结果；未下发也可通知上层。**

注册与查询见 [KernelReference.md](KernelReference.md)。[FastFatIo.md](FastFatIo.md) 对照正式 115 和累计 Dev90 源码。后者未合入、未实编，隔离静审发现了[阻碍编译的宏定义问题](FastFatIo.md#开发版证据)。活动操作注册仍被拒绝，生产路径仍透传 SET。

## 怎样复核证据

* **公开约定**：WDK `10.0.26100.0` 的 `km/fltKernel.h` 及文中 Microsoft Learn 链接。样例只说明用法。
* **静态样本**：AMD64 `fltMgr.sys`。宿主 Windows 11 Enterprise `26300.9974`，PE `10.0.26100.9974`，见[映像清单](KernelReference.md#which-binaries)；客体磁盘件 `10.0.26100.9278` 见文末。RVA 为十六进制，默认宿主，并列为 `宿主 | 客体`；`#` 后为十进制导出序号。
* **符号**：宿主 `fltMgr.pdb` SHA-256 `2a906f8291210a2c19a055b484ede7dbd508ec9f7fbb2b75dc9f0232445535db`。两版 CodeView GUID 依次为 `3155AEBA-9797-B598-0D52-4AB5CF3FA01E`、`CADCB3C2-69E9-8E12-29AE-C5BCC52FC858`，均匹配各自 PDB；RSDS、DBI Age 均为 `1`，PDB 信息流 Age 为 `4`。
* **定位**：按 `dumpbin /exports`、`/imports` 和 PDB `S_PUB32` 的节号、节内偏移核 RVA；宿主部分指令另经 IDA 与磁盘件互核。私名仅供定位，原型以 WDK 为准。调用链据静态材料推演，复核需另备 PE、PDB。FAT16 实测与 KD 核模块分属两轮，均未跟踪内部调用。

## 实例怎样收到 IRP

1. `DriverEntry` 向 `FltRegisterFilter`（`73700`）提交 `FLT_REGISTRATION`。按主码列 pre、post、跳过条件，以 `IRP_MJ_OPERATION_END` 结束。发布、遍历和取回调见 `74351–7435F/5A85E/1C420–1C4C9`。
2. `FltStartFiltering`（`50D30`）经 `FltpDoVolumeNotificationForNewFilter`（`50D70`）检查已有卷，新卷另行通知。自动或手动附加成功才有实例，Setup 可拒绝。Start 返回前须能接回调，成功时也可有零实例。
3. 同一 [frame][frames] 按卷、主码和跳过条件选择。`B2FE–B354/6F145–6F1AD` 的分页、缓存筛选限读写等适用操作。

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
| `SUCCESS_NO_CALLBACK` | 继续向下，本层不收 post。 |
| `SUCCESS_WITH_CALLBACK` | 继续向下，记下本层 post 和可空的 `CompletionContext`。 |
| `SYNCHRONIZE` | 可传完成上下文。对适用的 IRP，保证本层 post 在 pre 的线程上下文中、至多 `APC_LEVEL` 执行。 |
| `COMPLETE` | pre 填终态 `Data->IoStatus`，停止下行，跳过本层 post；仍通知此前要求 post 的上层。 |
| `PENDING` | 暂停 IRP 下行。只登记 pre 也可稍后决定。Fast I/O 不能这样挂起。 |

WITH 和 SYNCHRONIZE 均须登记 post。若仅登记 post，下行经过该层也记下它，回调时 `CompletionContext=NULL`。

挂起后，持有者对原 CBD 调一次 [`FltCompletePendedPreOperation`][pendpre]（`#49/D1A0`），交回两种 `SUCCESS_*`（至多 APC）或 `COMPLETE`（至多 DISPATCH）。仅 WITH 可带完成上下文；不能补交 SYNCHRONIZE 或再交 PENDING。

**高 pre → 低 pre → 下层 I/O → 低 post → 高 post** 是两层放行并要求 post 的次序。下层返回 `STATUS_PENDING` 时已下发。终态经 `FltpProcessIoCompletion`（`6500`）到 `FltpPerformPostCallbacksWorker`（`6800`）。

[普通 post][post] 可换线程，最高 `DISPATCH_LEVEL`。`FLT_POSTOP_FINISHED_PROCESSING` 继续向上；允许持有的 IRP 可返 `FLT_POSTOP_MORE_PROCESSING_REQUIRED`，再用 [`FltCompletePendedPostOperation`][pendpost]（`#48/12740`）恢复。

**同步性**：`FltIsOperationSynchronous`（`165B0`）对 IRP 调 `IoIsOperationSynchronous`，非 IRP 返真。同步 FO 不能决定下层是否内联完成、是否要求同步 post 或是否等待后续 pre。

* 普通 CREATE 已同步，非排空的 post-create 在发起线程、`PASSIVE_LEVEL` 执行，用 WITH 即可。[同步说明][sync]提醒异步读写不要请求 SYNCHRONIZE。`6B22–6B37` 另判失败和 `STATUS_REPARSE`（`0x104`）；收到 post 不保证打开成功。
* SET_INFORMATION 可直接要求同步。放行时查下层栈复制（`BE86`）、通知事件并截住下层完成的例程（`13100`）、等待（`BEE0/C1A0`）、原线程 post（`BF25`）、清位与恢复（`BF3C`、`6298–62CD`）。另见[未要求同步的改名](#没有-post-的改名为何也会返回-status_pending)。

**挂起时谁继续**：直接 SYNCHRONIZE 且有完成节点时，`D979–D9C4` 可置 `_IRP_CTRL.Flags`（`+0x4`）的 `0x8`。后续 pre 返回 PENDING 时检查调用前保存的值，交还时检查当前值。

| `0x8` | 返回 PENDING（`B774`） | `FltCompletePendedPreOperation`（`D23B`） |
|---|---|---|
| 置位 | `B786` 进入可取消等待 | `D2E7–D303` 保存决定并唤醒等待线程 |
| 未置位 | `BB9C` 返回 `STATUS_PENDING` | `D271` 调 `FltpInternalCompletePendedPreOperation`（`D3E0`）续办 |

`FltpCancellableWaitForIo`（`DD50`）调 `FsRtlCancellableWaitForSingleObject`。遇 `STATUS_THREAD_IS_TERMINATING` 或 `STATUS_CANCELLED`，`DD9C` 调 `IoCancelIrp` 尝试取消，`DDBC` 再以 `KernelMode` 非警醒等待。前一种状态原样返回，后一种转 `0`。取消不保证唤醒；醒后另取 pre 决定或 I/O 结果。

### 同步改名在本帧完成

**仅据宿主静态推演**：同帧普通外来 SET（`0x06`）、`FileRenameInformation`（类 10）。假定主码和类不变，节点就绪，无先前异步移交、拆卸、重发或取消竞争。原线程指执行高层 H.pre 的分派线程，不能从 `Data->Thread` 或同步 FO 推定。

1. **H.pre 直接 SYNCHRONIZE**。`EE5B–EE7B` 从系统缓冲取 `InfoBuffer`。先存 H 入参，`D98F–D9C7` 留上下文并置同步位。
2. **低层 L 拒绝**。L.pre 填 `STATUS_ACCESS_DENIED / 0` 并 COMPLETE；也可先 PENDING，再由持有者填同一 CBD、调 `#49` 交还 `COMPLETE, NULL`。挂起时 `B774` 见 L.pre 前同步位已置，原线程等答。交还时 `D23B` 见该位仍在，答复者保存决定和上下文、通知事件，原线程在 `B78B–B79C` 接回。两路汇于 `B7C1`。若 L 预留了节点，`D9CC–D9ED` 只退该节点。L 无 post，更低层不进 pre。
3. **零下发**。`D9CF` 选的 `STATUS_FLT_IO_COMPLETE`（`0x001C0001`）令 pre 工作函数停止下行，实际错误仍在 CBD。`BD43/BD46 → BF51` 绕过 `BDD1` 的 `IofCallDriver` 和下层完成例程；`BF5B` 置私有位 `0x80`，`BF89 → CF40` 在 `CF68` 防止 IRP 旧值覆盖 CBD。
4. **H.post → 本帧一次完成**。`6500 → 6800` 逆序回卷。H 在原线程收到本层入参、上下文、当前结果和第四参 `0`，返回 FINISHED。`655D–6580` 写回最终状态、全宽计数。完成工作函数可返 `0`。分派返回 `6298` 保存的状态，H 不改即 `0xC0000022`。`BE76/C117` 两次清原栈 `Control` 中的 `SL_PENDING_RETURNED`，不清 `Irp->PendingReturned`。`C120 → 6280 → 62C1` 调一次 `IofCompleteRequest`。

**最后一次写回**：`62A9–62B3/6356–6369` 仅当最终状态为 `NT_ERROR` 且当时 **IRP** 带 `IRP_INPUT_OPERATION`（`0x40`）才在 `6361` 清整个 `Information`。警告不触发。未证普通改名带该位，结论止于交回 I/O 管理器。项目的[本地拒绝](FastFatIo.md#低层拒绝改名)另有准入和用户结果规则。

H.post 若返回 MORE，原线程在 `C214/C21C` 等 `#48` 退节点并唤醒，再从 `C224` 继续剩余 post，不重调 H。无同步承诺时，L 直接 COMPLETE 仍可本帧完成，L.pre 先挂起则原分派返 `STATUS_PENDING`，由答复者续办。Verifier `7BF02–7BF5C` 对非名称提供者成功截停类 10、65 等可报 `0x3C`；不能推定零售版会改码。未下发也可处理名称缓存，对照[改名下发前的处理](#没有-post-的改名为何也会返回-status_pending)。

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

### 标准链接查询何时改查类 5

**宿主静态路径。** 改名前，`6A936` 按需调 `FltpSetStreamListStandardInformationFlags`。取得实例引用时走 `QueryStandardLinkInformationFromInstance`（`615FB → 61780`），找不到可用实例时可走 `QueryStandardLinkInformation`（`6143B → 61650`）。

两路都看卷 `Flags`（`+0x38`）的 `VOLFL_STANDARD_LINK_NOT_SUPPORTED`（`0x80`）。已置位就直接查 `FileStandardInformation`（类 5，24 B）；否则先查 `FileStandardLinkInformation`（类 54，12 B，`617EB/616B6`）。

类 54 仅遇 `STATUS_NOT_IMPLEMENTED`（`C0000002`）、`STATUS_INVALID_INFO_CLASS`（`C0000003`）、`STATUS_INVALID_PARAMETER`（`C000000D`）、`STATUS_INVALID_DEVICE_REQUEST`（`C0000010`）、`STATUS_NOT_SUPPORTED`（`C00000BB`）或 `STATUS_INTERNAL_ERROR`（`C00000E5`）才置卷位（`61831/616F4`），转查类 5。另在 `6A89A`，`STATUS_NOT_SUPPORTED` 来自取流控制块，失效例程直接返回成功。

类 5 分别用自有 CBD 同步查询（`6184D–618BC`）或调 `FltpQueryInformationFile`（`6171E`）。成功后用 `NumberOfLinks` 同填 `NumberOfAccessibleLinks` 和 `TotalNumberOfLinks`，带回 `DeletePending`、`Directory`。项目正式 115 的原生 FAT 配置下，公开 `FltQueryInformationFile` 只接类 5（`InstanceContext.c:1083–1099`）。

## 每层留下什么

pre 合法改 IOPB 后须调 [`FltSetCallbackDataDirty`][dirty]（`19020`），置 CBD `Flags` 的 bit 31。只改 `IoStatus` 无需标脏。`FltClearCallbackDataDirty`（`1A400`）、`FltIsCallbackDataDirty`（`12B10`）清除、测试该位。

两版 `_COMPLETION_NODE` 长 `0x80`，含 `InstanceLink +0x10`、`InstanceTrackingList +0x20`、`Context +0x28`、`DataSnapshot +0x30` 和 `Flags +0x78`。

* **下行**：各层共用 `Data`（`B3C5/B689`）。pre 前浅拷贝入层 IOPB 到 `DataSnapshot`（`B478/B5A7`，`0x48` 字节）。`B7C1–B823`、`1330D–133BB` 处理 Dirty 和目标更新，`B81A` 清公开 Dirty 位。
* **回卷**：`6AD8` 令 `Data->Iopb` 指向本层副本，`6B64–6B8C` 构造关联对象。`6CF1–6CFF` 传同一 `Data`、本层对象和上下文、第四参 `0`。`IoStatus` 随 CBD 上传，post 不逐层清 Dirty。

**改参影响排空**：节点 `Flags` 的 `0x8` 阻止直接清理，与控制块同步位分开。装载时建参数偏移表（`85364 | 8D3C0`、`854A4 | 8D500`），不能按磁盘零值解释。`FltpProcessDirtyData`（`13130 | 1A210`）有节点且两侧解析成功才比缓冲地址，判异时置节点位（`13432 | 1A512`）。主码不变时 CREATE 比 `EaBuffer`，SET 比 `InfoBuffer`，均在 IOPB `+0x38`。读写另有 MDL 分支。

例：SET 的 FO、缓冲在高层从 A、P 合法改为 B、Q 并标脏，下层 pre/post 可见 B、Q，高层 post 仍见 A、P。完成时可恢复指针（`70EC–70EE/71A3–71B0`），无法还原整个栈或 P 内被改的字节。

`CompletionContext` 只连接本次、本实例的 pre/post。`FilterContext[4]` 与排队字段共用存储，只在本过滤器处理或合法挂起期间使用。跨 I/O 状态按对象选上下文。

## 查名、生成 I/O 与提供者缓冲

[`FltGetFileNameInformation`][name]（`#112/2390`）用当前 CBD；`FltGetFileNameInformationUnsafe`（`#113/5C8D0`）收显式 FO，由调用方检查时机。OPENED 保留打开时的拼法，NORMALIZED 请求规范名。pre-create 查到名字仍可能因缺叶打开失败。

[查询方法][options]与名称格式分别指定。DEFAULT 在安全时先查缓存；FILESYSTEM_ONLY 直查文件系统；CACHE_ONLY 不下发；ALWAYS_ALLOW_CACHE_LOOKUP 在不宜下发时仍可查缓存。分页 I/O、清理完成、非空顶层 IRP 或所有 APC 禁用时须防重入。

* **准入**：`2412–245B/2623–263E` 分判缓存和下发资格。`2449/2578` 测 POST 位，`2584–259B` 查成功及 `STATUS_REPARSE`，不要求整个 `Flags` 等于常量。拒绝未必是 `STATUS_FLT_NAME_CACHE_MISS`。
* **查找**：`2511` 调 `FltpGetFileNameInformation`（`2980`），按实例查缓存，未命中且允许时在 `2ED0` 构名；插入另有条件（`3029/313F`）。`2547–254F` 交出的引用在 `2555` 释放临时上下文后仍有效。
* **规范化**：`FltpGetNormalizedFileName`（`5BB60`）可调 `FltpCallOpenedFileNameHandler`（`71E20`）。无提供者则转 `FltpGetOpenedFileName`（`5CA80`）。FO 的 `FsContext` 非空时转 `FltpGetFileName`（`5CCA0 | 5DF40`）。

**何时改查类 9（两版静态）**：普通非卷打开、名称格式低字节为 `1` 时首选 `FileNormalizedNameInformation`（类 48）。宿主 `5CD74/5CDFF` 调 `FltpQueryInformationFile`，遇 `STATUS_BUFFER_OVERFLOW` 可扩容重查。

* 宿主类 48 成功在 `5D0E2` 置 `0x1000`。按需解析流名（`5BC56`），`5BC6A` 见该位就跳过 `FltpExpandShortNames`。
* `STATUS_NOT_IMPLEMENTED` 直接转 `STATUS_FLT_INVALID_NAME_REQUEST`（`5CECD/5D0ED | 5E146/5E632`）。
* `STATUS_INVALID_PARAMETER`、`STATUS_NOT_SUPPORTED` 或 `STATUS_INVALID_INFO_CLASS`（`5CE11–5CEC8 | 5E11E–5E145、5E555–5E59F、5E5FF`）：FAT 上 `FO_STREAM_FILE` 加空名有拒绝分支；操作属性含 `0x2` 的 post 遇空名另可返回空结果。普通分支先在内部标志 `+0x28` 置 `0x2000`，再查 `0x4000`：已置则拒绝，否则改查 `FileNameInformation`（类 9）。

`FltParseFileNameInformation`（`54EB0`）只切分已有 `Name`。普通本地路径的 `ParentDir` 含叶前的 `\`（`54FFC–55031`）。切片借用同一缓冲，按字节计长；用完调 `FltReleaseFileNameInformation`（`555D0`）。根和短名另测。

**名称提供者**：`GenerateFileName` 收管理器的 `PFLT_NAME_CONTROL`（`fltKernel.h:2045–2072,2081–2089`，`5B84B–5B914`）。公开 `Name` 占私有 `_NAME_CONTROL` 前 `0x10` B，不可自行构造。起始长度零、容量 254 B。

调 [`FltCheckAndGrowNameControl`][grow]（`#34/5C2D0`）传**总字节数**，另留一个 WCHAR。`0xFFFF` 返 `STATUS_NAME_TOO_LONG`。`5C320` 扩到 `max(0x400, NewSize+0x202)`，按 `Length` 复制，公开容量封顶 `0xFFFE`。成功重读 `Name.Buffer`；回收归管理器（`5E530`）。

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

`FltGetVolumeName`（`#152`，`624C0 | 71CD0`，项目 `@17`）在至多 APC_LEVEL 收卷及可选名称、所需字节数。所需量 L 取 `DeviceName.Length`，不含 NUL。探长或不足返 `STATUS_BUFFER_TOO_SMALL`，短缓冲 `Length` 清零；成功也向非空第三参写 L。Ctx `CtxInit.c:775,793–794,811` 先探长，再按 L 分配、取计数名。

下列均为 `PASSIVE_LEVEL` 的 `NTSTATUS FLTAPI` 入口（`fltKernel.h:3242–3254,4394–4404,3567–3578`），两版静核：

* **三参 `FltOpenVolume`**（`#177`，`66700 | 628A0`）：实例、必填 `PHANDLE`、可选 `PFILE_OBJECT *`。卷 `Flags & 1` 非零返 `STATUS_INVALID_PARAMETER`。以 `DeviceName` 为对象名，属性 `0x240`（内核柄、忽略大小写），访问 `0x100180`（同步、读写属性），共享 `7`，`FILE_OPEN`，选项 `0x20`（同步非警醒）。宿主调私有 `FltpCreateFile`（`564E0`），另传内部值 `0x900`。
* **五参 `FltQueryVolumeInformation`**（`#204`，`66680 | 62770`）：实例、`PIO_STATUS_BLOCK`、缓冲、`ULONG` 长度及 `FS_INFORMATION_CLASS`。先调 `FltOpenVolume(Instance, &Handle, NULL)`，失败直返；成功把柄和原后四参交给 `ZwQueryVolumeInformationFile`，存查询状态，调一次 `ZwClose`，返回所存状态。
* **六参 `FltQueryVolumeInformationFile`**（`#205`，`13670 | 175B0`）：实例、已有 FO、缓冲、`ULONG` 长度、`FS_INFORMATION_CLASS` 及可选 `PULONG LengthReturned`。`13691 | 175D1` 用原实例、FO 调 Ex(0)，失败不写长度。`136AB | 175EB` 起填主码 `0x0A` 及类别、长度、缓冲，`136C9 | 17609` 同步执行。保存状态，按需写计数低 32 位，`136E5 | 17625` 释放 CBD，返回所存状态。

两版 `#152` 各 113 B、`#205` 各 141 B，同名函数仅相对位移有别。项目的[卷查询](FastFatIo.md#已有文件或目录上的六参查询)另限 FO 和类别。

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

**CLOSE 摘槽**：在本帧 pre 结束、下发前检查（`BB15/BC49`），提前 COMPLETE（`BC13`）和挂起交还（`D703/D8A8`）也有清理路径。同一 FO 的各实例柄槽见：

`FltpCleanupStreamListCtrlForFileObjectCloseWithStreamListCtrl`（`13550`） → `FltpRemoveAllStreamHandleContextsForFileObject`（`56DC0`） → `FltpDeleteContextList`（`56DF0`）。

[删除关联][delete]后新的 Get 不再命中旧值；已有引用逐份 `FltReleaseContext`（`3920`）。末引用才触发清理，高 IRQL 可转工作线程（`3D52/3C0F`）。FsRtl 通知、CLOSE 或 TeardownComplete 均不能证明 `ContextCleanupCallback` 已执行。

**样例**：Microsoft Corporation 的 WDK Ctx 在 `CtxInit.c:137–188` 登记操作。`operations.c:123,143,230,315` 的 post-create 依次查名、处理 STREAM、STREAMHANDLE、FILE，`406–645` 是 CLEANUP、CLOSE 的 pre。这些是源码调用点。

## 实例拆卸时，哪些 post 只做清理

**手动拆卸先询问**。强制卸载、撤卷等跳过询问（`fltKernel.h:1708–1727`）。宿主 `FltpCommonDetachVolume`（`6C830`）按过滤器、卷和可选实例名取引用。`InstanceQueryTeardown` 为空返 `STATUS_FLT_DO_NOT_DETACH`，否则 `4D6F2` 以 `Flags=0` 调用。负值时还引用，本次不拆。

获准后 `6C890` 按第五参分流。控制请求传 `0`，`6C8EA` 直接调 `FltpFreeInstance(I, 1)`。内核 `FltDetachVolume`（`6C810 | 6C220`）传 `1`，宿主 `6C8DB` 提交工作项，由 `49592` 调同一函数，调用方不等工作项。第二参 `1` 表示手动拆卸，`708C3–708FF` 原子争取拆卸权。

两版 `ThrottledWorkCtrl` 三行上限为 30、30、10。宿主 `15700` 有名额时加计数，解锁后排工作，否则入 `PendingList`。`196D0` 有待处理项就移交名额，否则减计数。

**两版静态**：`FltpFreeInstance`（`70840 | 64C10`）按下列顺序退役。两次通知各要求对应回调非空且原因不为 `0xFFFFFFFF`。

1. 标记回调删除（`70949 | 64CE2`），通知 TeardownStart（`70978 | 64D10`）。此时操作回调仍可执行，过滤器可恢复挂起操作（`fltKernel.h:1777–1792`）。
2. **仅当 `TrackCompletionNodes`（实例 `+0x128`）非空时**，依次调 `FltpDrainActiveCompletions`（`709BF | 64D40`）、等待 `OperationRundownRef`（实例 `+0x38`，`709CA | 64D4B`）、还实例对跟踪结构的引用。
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

**项目正式 115（源码）**：`NotifyUnload` 遇正常回调成功却未开始注销时返回 `STATUS_FLT_DO_NOT_DETACH`；强制时若仍未开始注销则补调注销（`Unload.c:213–230`）。`DrainFilter` 在锁内给剩余实例逐一标删、摘链，锁外先走完整批 Start，再逐个等持有者、走 Complete（`DiskLifecycle.c:184–249,355–362,646–694`）。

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

**另一次 KD 只核模块身份**：原模块列表两次未列 FltMgr。执行 `.reload /s fltmgr.sys;lm t m fltmgr;g` 后，AMD64 客体显示映射大小 `0x9A000`，可复现构建标记 `54AD72BC`（`evidence.json`，SHA-256 `79ca94e6d70e771352a007b2b1078b7a922c4a2e33f48c4d3ea695980193823a`）。两项与 `10.0.26100.9278` 参考磁盘件吻合；未列出不能判为未加载，标记不表示日期，也不足以证明整像相同。未观测函数执行。

**尚待实测**：改参前后的 IOPB 和缓冲、直接或挂起拒绝改名、答复与 post 的线程、下发和完成次数、内核与用户结果；同流双开、拆卸、排空和末次释放；查名切片及下层请求。自有 CBD 同步查询、卷操作和刷新均无本次运行记录。结论不外推至其他文件系统、NT 5.2 或 i386。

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
