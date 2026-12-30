# FastFAT 上的 Filter Manager：从一次打开到最后一次关闭

打开 `\d\a.txt`，在同目录改名为 `b.txt` 后关闭。按微软 Ctx 源码，改名成功后应更新流和本次打开的名称，文件上下文仍记旧名。**原版 Ctx 未运行。** 115 缺 `FltGetFileContext`、`FltSetFileContext` 两个导入名；开发版虽补名，仍拒绝活动操作注册，SET 仍透传。

* **正式分支 `8fd0210b` 止于 [115](../Development/Reviews/115-FileStandardQuery.md)**。开发包取自 `a0d177cac3b2025e0e26ae5dc8742c446800d568` 的 115 源码，ReactOS 根 `02501a2916364d7baff5a9fe355c9f0df608f400`。
* **开发版指累计 Dev68 源码，未合入。** 管理器对象证据截至 Dev64。Dev67 扩展[已有文件上的卷查询](#已有文件或目录上的六参查询)，Dev68 接入[三参卷打开](#三参打开卷)；两者不能串用。Dev65–68 未编译。

源码在 `drivers/filters/fltmgr`、`ntoskrnl/io/iomgr`、`ntoskrnl/fsrtl`、`drivers/filesystems/fastfat`。行号默认按 Dev68，历史坐标另标。`@` 为项目导出序号，`#` 为 [Windows 序号](WindowsIo.md)；私有同名例程按各自源码或映像解释。

## 先有卷和实例，才有可选的层

Native FAT 默认 **OFF**：可管理被动过滤器，不发布原生卷。ON 限单帧、本地固定非热插拔分区、已挂载 FastFAT，管理器独占直连卷设备。

115 `Interface.c:DriverEntry` 登记文件系统通知，`DiskSource.c` 记控制设备。`NativeVolume.c` 枚举同驱动卷，`ReplayVolume` 经 `IoRosOpenMountedFatRoot` 受保护地只读打开根，核存储设备、卷设备和当前卷参数块（VPB）。`VolumeDetach.c` 经 `IoRosAttachNativeFatVolume` 直连，根流上的 FsRtl 上下文通知撤销；`DiskLifecycle.c` 发布卷、提供实例。入口和允许自动附加的 Start 扫描已挂卷，不保证持续发现或截住触发挂载的首个 CREATE。

Ctx 的[操作和上下文表][tables]有四行 `SKIP_PAGING_IO`：CREATE、SET 有 pre/post，CLEANUP、CLOSE 仅 pre。四种定长上下文共用 `CtxContextCleanup`，无 VOLUME 或名称提供者。[DriverEntry](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/CtxInit.c#L273-L291) 先注册再 `FltStartFiltering`，启动失败则注销。查 `Filter.c:61–169,313–415`：

* `FltpCaptureRegistration` 要求 `FLT_REGISTRATION` 2.00/2.02/2.03 在 i386 恰为 48/56/60 B、AMD64 为 88/104/112 B。Flags 限 0/1；扩展版三项名称回调和新增尾槽须空，OFF 时扩展版上下文表也须空。
* **`:139–141` 拒绝活动表**：仅 NULL 或首项 END 归空。首项 CREATE 即 `STATUS_NOT_SUPPORTED`，仅 post 也一样。此时 `FltpHoldOperations` 尚未复制非分页表、查重主码或缓存 SET 行。
* 开发版 `DiskLifecycle.c:ActiveFixedLifecycle` 只放宽内部 Start/Attach 资格。须有默认实例、磁盘源，无名称回调；操作限上述四主码的非空子集，标志限低四位；上下文限样例四类的非空子集，每项 1–65535 B。注册仍先被拒。

**样例 ABI**：微软源码固定在 `bc620750290b6bd463a8168ade5e54255ab9cac7`。WDK AMD64 Release 四个 COFF 对象有 39 处 `Flt*` 调用，涉及 15 个 FltMgr 和 10 个内核导入名。注册为 `0x0203` / 112 B，上下文掩码 `0x1E`，INSTANCE、FILE、STREAM、STREAMHANDLE 分别 32、16、40、24 B。对象记录不能证明 `Ctx.sys` 能链接、装载。

**Start 成功可有零个实例**。还要核卷发布和 Setup。`Filter.c:GetFilterAltitude` 先读 `Parameters\Instances`，键不存在才试 `Instances`。[样例 INF](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/ctx.inf#L53-L132) 设默认实例 Ctx，高度 370070，Flags=0（`0x1` 禁自动、`0x2` 禁手动）。

[CtxInstanceSetup](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/CtxInit.c#L754-L885) 申请非分页 INSTANCE。`CtxInit.c:775,811` 两次调 `FltGetVolumeName`（`@17`，Windows `#152`）：先传 NULL 得 `STATUS_BUFFER_TOO_SMALL` 和设备名的字节数，再按此长度取名。KEEP 安装成功后槽另持一份，分配引用仍要释放。

**只余 1 B 时怎样处理**：115 `Volume.c:821–865` 与 Dev64 `:1377`、Dev68 `:1517–1566` 均按 `DeviceName.Length` 计长，不含 NUL，成功也写非空的 `BufferSizeNeeded`。115 直接调 `RtlCopyUnicodeString`，本树 `sdk/lib/rtl/unicode.c:2291–2294` 只要有余量就写一个 WCHAR。开发版先把临时目标容量向下取偶，余 0 或 1 B 均不补零，避免越界。

## 打开：原线程如何取回一个完成中的 IRP

`iomgr/file.c:IopParseDevice` 构造 CREATE 请求包（IRP），解析栈保有文件对象（FO）、安全上下文和打开引用。`Interface.c:FltpCreate` 在磁盘帧调 `CreateOwner.c:FltpDispatchOwnedCreate`。`CreateInput` 只收原线程、UserMode、PASSIVE、特殊 APC 可用、无顶层 IRP 的普通同步非警醒非目录打开，限 OPEN/CREATE/OPEN_IF，无 EA、相对 FO 或已有句柄。IRP 外形不足以认定来源。

`DiskLifecycle.c:FltpSnapshotCreate` 持列表共享锁，按高度从高到低计数、填充。115 `CreateOperation` 只看首行且要求零标志；开发版查到 CREATE 或 END，普通非分页打开可选 `SKIP_PAGING_IO`，遇 `SKIP_NON_DASD_IO`（`0x4`）跳过。无订阅返 `STATUS_NOT_FOUND`，原包透传。

**以下须先有订阅**（Dev64 `CreateOwner.c:777–944,1549–1677`；Dev68 `:881,970,1817,1893`）。各层共用回调数据（CBD），切换 I/O 参数块（IOPB）。

1. 快照持帧的 `DiskCreateOwners`、各实例的 `CreateOwners`，覆盖等待和回卷。普通回调另取 `CreateCalls`，退出即还，让退役通知有机会归还挂起请求。列表锁不跨回调、下发或等待。
2. `Descend` 在第 0 槽初始化一次 CBD、工作 IOPB 和回复锁，首层跳过也沿用。每层浅拷贝入参。pre 标 Dirty 才提交创建方式、属性、共享和分配大小的合法修改；拒换 FO、实例、安全上下文或改低 24 位选项。决定后清 Dirty。
3. NO_CALLBACK 放行；WITH_CALLBACK、直接 SYNCHRONIZE 登记 post 和 `CompletionContext`，仅 post 行用 NULL。pre COMPLETE 只能给本地失败。截停或拒绝改参后仍逆序交付已登记的 post。
4. pre PENDING 或 post MORE_PROCESSING_REQUIRED 时，`FltCompletePendedPreOperation` 或 `FltCompletePendedPostOperation` 只收本轮首个匹配回复。早答暂存；回调退出并还 `CreateCalls` 后原线程在同锁下确认，迟答在锁外等。同址跨轮迟答无法辨认，交还后须停用 CBD。
5. `SendCreate` 只发一次。`CaptureLower` 置事件、返 `STATUS_MORE_PROCESSING_REQUIRED`，截住内核完成。即使内联返回或发后取消，原线程也等下层完成事件再读 `Irp->IoStatus`。
6. `RunPosts` 只导入一次终态。普通 post 见本层入参的可写副本和当前 I/O 状态块（IOSB）。改 IOSB 无需 Dirty；仅 `NT_SUCCESS` 分类不变、未写 PENDING 且前后均非 `STATUS_REPARSE`、`STATUS_REPARSE_OBJECT` 才接纳，否则整块回滚。post 间保留 Dirty。
7. 原线程写回最终 IOSB，调一次 `IoCompleteRequest` 恢复完成，归还快照。顶层未报 pending。解析器仍可失败，post 见成功不保证客户拿到句柄。

**退役时的 post**：已有本地终态或下层完成，且该层失去普通准入，才持 `CreateOwners` 等 `CreateStartDone`，由 `DrainCompletionNode` 清理一次。Dev58 起给独立副本：CBD `Flags=0xC0000`，`STATUS_FLT_POST_OPERATION_CLEANUP / 0`，`Thread=NULL`，无原 IRP 或 `Query` 绑定，IOPB 内指针仍属借用。保留完成上下文，第四参为 `1`，忽略修改和返回值，不能挂起。Ctx 虽忽略第四参，`operations.c:113` 仍因状态跳过查名。已进普通 post 不再补发，未实现下层完成前主动排空。

### 为何 post-CREATE 能先于句柄查名

[CtxPreCreate](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L39-L143) 返回 WITH_CALLBACK，post 见 `NT_SUCCESS` 才用 `NORMALIZED | QUERY_DEFAULT` 查名。此时未置 `FO_HANDLE_CREATED`，不能走带柄查询。

* `CreateOwner.c:RecordLowerOpen` 只认真实下发的打开：`STATUS_SUCCESS` 且全宽 `Information` 为 `FILE_OPENED` 或 `FILE_CREATED`。客户不能补造。
* `ValidPostCreateOpen` 等只准原线程最内层未回交的普通 post 借用。核原进程、实例、IRP、IOPB、双 IOSB、FO、文件和打开控制块（FCB/CCB）、挂载及取消。查名还须原 CBD。内层遮住外层，查名中不得重借。
* 同一 post 暂改 `Information` 只影响当次借用，改回且其余条件满足即可再借。若 `RunPosts` 在下一普通 post 开始前发现已接纳的 `Final` 偏离原结果，就清除 `OpenedForNames`，此后改回也无效（`:1855–1857,1875–1887`）。
* 借用期可无柄 Get/Set FILE、STREAM、STREAMHANDLE，不开放按目标 Delete。`FltpGetPostCreateHandleList` 还需内核新导出 `FsRtlRosGetFatHandleListForCreate`。Unsafe 查名无此借用。

**共享 CBD 后的误拒**：115 至 Dev56 普通 CREATE 为 `0x1 → 0x80001`。Dev57 据 Windows 宿主 `ED4B–ED57/68BF` 和客体 FAT16 记录补 `SYSTEM_BUFFER`，无 EA 也为 `0x9 → 0x80009`，IRP 标志仍为 `0x884`。Dev63 共享 CBD 后，下层 post 留 Dirty 可使上层见 `0x80080009`，精确比较误拒无柄查名（`STATUS_FLT_INVALID_NAME_REQUEST`）和三类上下文借用。Dev64 仅在 `ValidPostCreateOpen` 比较时屏蔽 bit 31，客户仍见 Dirty，其余检查保留。

### 规范名和缓冲区

115 `Misc.c` 的 `FltGetFileNameInformation`、Unsafe、目的名查询均返 `STATUS_NOT_IMPLEMENTED`，Release 为空；`FltParseFileNameInformation`（`@194`）只能拆已有记录。开发版仍无目的名查询，普通及 Unsafe 入口见 Dev64 `Misc.c:238–354`：

* 仅 NORMALIZED 配 DEFAULT/CACHE_ONLY/FILESYSTEM_ONLY/ALWAYS_ALLOW_CACHE_LOOKUP（`0x101/0x201/0x301/0x401`），可加 DO_NOT_CACHE。无缓存，合格的仅查缓存请求返 `STATUS_FLT_NAME_CACHE_MISS`。拒绝 CLEANUP、CLOSE 和 draining 的 CBD。
* 稳定带柄打开经 `IoQueryFileInformation` 走全栈；无柄 post 由原线程另建 IRP，复核下层，排除会跳过的 QUERY 回调和名称提供者后直发 FastFAT。只查类 48，不回退类 9，也不能用 `@218`。
* 115 FastFAT `fileinfo.c:581–591,1579–1659` 把类 48 放在 Vista 条件内。类 9（`FileNameInformation`）向 `FatQueryNameInfo` 传 `FALSE`，有长名且 CCB 记短名打开时可把末段换成短名，不能直接当规范名。
* 开发版为原生 SP1 补类 48，调 `FatQueryNameInfo(..., TRUE, ...)`。先给 512 B，头 4 B 报卷内名总字节数 N。仅 `STATUS_BUFFER_OVERFLOW` 且恰填满、N 为偶数且大于 508、前缀与总长合法才按 `4+N` 重试一次；再溢出返 `STATUS_RETRY`。
* 成功须实收 `4+N` 和合法绝对卷内名；拼卷设备名，复验绑定后交付独立分页对象。总长至多 65534 B，不保证尾零。取得或 `FltReferenceFileNameInformation`（开发版 `@221`）增引一次，各配一次 `FltReleaseFileNameInformation`。

**构名缓冲**：Dev53 起 ON/OFF 均有 `FltCheckAndGrowNameControl`，仅给管理器登记、独占使用的活对象扩容。`NewSize` 是总字节数，另留 2 B；内嵌 254 B 时请求 252 不动，254 则扩为 `max(0x400, NewSize+0x202)` 即 1024 B。只复制 `Length` 字节；失败保留原缓冲，公开容量封顶 `0xfffe`，请求 `0xffff` 返 `STATUS_NAME_TOO_LONG`。外部结构容量够可原样成功，需扩容返 `STATUS_INVALID_PARAMETER`。`FltpInitNameControl`/`FltpCleanupNameControl` 暂无生产调用，尚未给 `GenerateFileName` 提供缓冲。

## 查到名字后，谁拥有哪一份状态

[CtxPostCreate](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L175-L401) 先查找或创建 STREAM，在资源锁内增加 CreateCount、更新名称；再替换本 FO 的 STREAMHANDLE 并写名；最后以 `Name.Length - Stream.Length` 查找或创建 FILE。这里未调 Parse。退出时释放名称，逐一 `FltReleaseContext`；辅助操作失败不改原 I/O 结果。

| 上下文 | 查找键和存储位置（`InstanceContext.c`） | 自动解除关联的边界 |
| --- | --- | --- |
| VOLUME | 过滤器 + 卷，节点挂两侧链表；Ctx 未登记 | 任一侧退役时摘走，锁外还引用 |
| INSTANCE | 实例的单槽，`InstanceContextLock` 保护 | 实例最终释放；[TeardownComplete](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/CtxInit.c#L1030-L1059) 仍要 Get/Release |
| STREAM | 实例地址作 OwnerId，挂在 V0 FCB/DCB 的 FsRtl 流表 | 文件系统拆流或实例清退，同流不同 FO 共享 |
| FILE | 115 无存储；开发版在单流 FastFAT 同一张表用 `&Instance->DiskStreamLinks` 作不同 OwnerId | 随流或实例清退；不随单次关闭消失 |
| STREAMHANDLE | 实例 + FO，内核私有 FO 上下文容器（FOCX）内的表 | 本 FO 的 CLOSE 或实例清退；复制句柄仍是同一 FO |

**支持查询不分配槽**。`FltSupportsStreamContexts`（`@158`）和 `FltSupportsStreamHandleContexts`（`@162`）同查流头 `Flags2 & 0x02`（`InstanceContext.c:825,2809`；Windows `#259/#260`）。FastFAT 对分页文件清此位（`strucsup.c:1513`）。能存取还须注册、匹配打开和资源。

`FltSupportsFileContexts` 查 V1 以上的原生指针（含 V1）；开发版 `FltSupportsFileContextsEx`（`@258`，`0x600+`）有合格实例才可能回退到 V0 模拟。开发版 FILE 的 Get/Set/Delete 分别为 `@111/240/220`。

* `FltAllocateContext`（`@96`）给客户一份引用。非分页头记引用、归属和清理函数，分页载荷另配。开发版 ON 对大于 65535 B 的请求先报 `STATUS_INVALID_BUFFER_SIZE`、保留有效输出槽原值；普通非分页池定长载荷显式清零，不能推及 Ctx 三个分页类型。
* [FILE][filekeep]、[STREAM][streamkeep] 的 Get 命中即增引，仅 `STATUS_NOT_FOUND` 且允许创建才分配。KEEP 成功多一份槽引用；竞争输家得 `STATUS_FLT_CONTEXT_ALREADY_DEFINED`，请求旧值才增引，样例释放新值、接用旧值。[柄槽 REPLACE][replace] 转交旧槽引用，不接收则由管理器锁外释放。
* 115 的 `Used` 阻止重装。开发版仍链接时优先报 `STATUS_FLT_CONTEXT_ALREADY_LINKED`；`FltDeleteContext` 不消耗未设置对象。完全解绑且仍持引用时可重装到同一过滤器的合格槽。摘槽不消费客户引用。
* 旧链接只还自己的引用，延迟工作项不得清除新归属。FsRtl 回收或高 IRQL 末次归还可经 `CriticalWorkQueue`；分页对象须在 ≤ APC_LEVEL 释放。末引用触发一次 [Ctx 清理][cleanup]，释放名称、资源，再释放存储和过滤器保护。

复验须检查实际内容。[文件名分配失败分支](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/context.c#L270-L279) 仍可返回 `STATUS_SUCCESS`；增加计数或替换柄槽后，后续步骤也可能失败。只看 CREATE 的返回码会漏掉部分更新。

## 同目录改名：同步 post 的结果从哪里来

[CtxPreSetInfo](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L649-L739) 只为 Rename/RenameEx 返回 `FLT_PREOP_SYNCHRONIZE`，要求原线程、IRQL ≤ APC_LEVEL 的 post。[成功的 post][setpost] 取 INSTANCE、查当前名、更新已有 STREAM、替换本 FO 的 STREAMHANDLE；FILE 只取不改。

FastFAT `fileinfo.c:FatSetRenameInfo` 可等 oplock，重建名称时丢弃 FCB 的 `FullFileName`；`FatQueryNameInfo` 按需重建。目标叶名不能代替完成后查到的名称，同名成功也不证明发生了改名。

**SET 实际仍透传**。115 `iomgr/iofunc.c:IopTryNativeReadSet` 只在 `NtReadFile` 普通 IRP 路径及 `NtSetInformationFile` 的 Basic（40 B）、EOF（8 B）路径尝试交接。开发版加 `FileRenameInformation`（类 10），不含 RenameEx。

1. `nativefatreadset.h:RosNativeFatIsRenameLeaf` 核捕获缓冲：单叶 1–255 个 WCHAR，无父目标、根句柄、斜杠、冒号、NUL、`.` 或 `..`，替换标志合法且一致。最终由 FastFAT 裁决。
2. I/O 管理器（IOP）持同步 FO 锁和引用，核原线程、顶槽、VPB 和独占直连，推进一层，调 `FromProducer(Frame, Irp, File, Lower, SourceMajor)`。未选中走普通路径；交接后失败或 pending 也不重发。
3. `Interface.c:330–352` 的 `FltpDispatchNativeReadSet` 匹配后调 `FltpForwardReadSet(Lower, Irp, NULL)`，跳过当前栈位，无订阅、无完成钩。Dev60 只修订头注释：后三参仅在转发或完成前有效。普通派发、`Busy` 和栈字段不能证明五参来源。

### 同步承诺前，一次能处理哪一层

Dev66（5EA8）的 `FltpRunFirstSetPre`、`FltpJoinFirstSetPre` 只处理一个改名 pre 的决定和交还（Dev66 `CreateOwner.c:1455,1552`；Dev68 `:1459,1556`）。**常规派发没有调用它们。** 须为同次五参原栈，`FltpBuildSetLayers` 成功、`Rename.Top` 有效、未发包且未承诺同步。调用方要预留独立非分页记录、专用 System 线程及独立回交者，保住原包、打开、FO 锁、缓冲和替换目标，排除 APC 重入与并发收尾。

1. 原线程在 PASSIVE 逐层尝试。`FltpEnterSetCall` 拒绝仅推进 `Call.Next`，尾层全跳过时 `NextPre` 可小于层数。仅 post 行由 Prepare 登记 NULL 上下文。调 pre 前开回复窗口，压空作用域遮住外层 CREATE、SET post 和结束 pre，不授予查名或 STREAM 借用。出栈成功才还 `SetCalls`。
2. `FltpFinishSetPre` 接纳直接决定。仅直接 SYNCHRONIZE（`5`）且登记 post 才承诺原线程同步回卷。WITH 要普通 post；COMPLETE 只回卷先前层。仅 `STATUS_SUCCESS`、Ready 或 Skipped 且 `Next < Count` 才可继续。
3. PENDING 的早答只暂存。还 `SetCalls` 后登记挂起，撤销同步发送资格、清 `Top`，一次 `FltpCommitPendingSet` 标挂并移交原包和 Lower。`Publish` 须一次成功、无等待且不内联续办；原方随即返 `STATUS_PENDING`，不再碰记录或包。指定线程独占接收，等到 `STATUS_WAIT_0` 并在同锁下闭窗才用首答。交还不能补作同步承诺，事件也不证明回交者已退栈。

**Join 只结束本层**。挂起后答 WITH/NULL 仍须普通 post。旧 `FltpOpenSetReply`、`FltpReturnSetReply`、`FltpJoinSetReply` 和名称作用域入口仍要求原线程及已有同步承诺。尚缺发布、后继分派、拒绝收尾、取消仲裁及排空保证。若回交也靠等答线程，或 TeardownStart 早于挂起登记且无人另答，等待可能无法结束。

### 改参、下发和查名的限制

* `FltpBuildSetLayers` 留原快照。共享 CBD 初值 `0x9`，进入 post 时加 `0x80000`。整体复制 `SetFile` 四指针宽前缀；`ParentOfTarget` 与源 FO 分开，`InfoBuffer` 指原 `SystemBuffer`。每层另存浅入参、关联对象和完成上下文。上层 A/P 标脏改 B/Q，下层可见 B/Q，上层 post 仍见 A/P。未标脏、FO 为空或实例被改则恢复目标 FO，其他浅参数仍可能改变。管理器不代引新目标。
* 另存 `[0, FIELD_OFFSET(FILE_RENAME_INFORMATION, FileName)+FileNameLength)`，逐次决定和发送前比对。pre 记差异后清 Dirty，post 间保留。5EA8 见 Dirty、IOPB 或有效字节变化即停，既有承诺、post 和 COMPLETE 结果仍须处理。挂起须事先保证参数不变：若换等长缓冲或原地 A→B 后挂起，标挂时原线程已无读权，Join 才能发现，改回还可能漏检。
* COMPLETE 状态为 PENDING、−1 或 `STATUS_REPARSE` 时清整份 IOSB 再置 `STATUS_INVALID_PARAMETER`。普通 post 非法编辑回滚整块，合法结果连同全宽 `Information` 上传。
* 同步发送须原线程保留 IOP 的 FO 锁，先还 `SetCalls`、放管理锁、退出临界区。`FltpSendSetRename` 复验后经 `FltpSendSynchronousSet` 下发，完成例程截住 IRP。中断可尝试取消，内联完成也等到 `STATUS_WAIT_0` 才读 IOSB。已发失败也逆序结清 post，再由 `FltpResumeSetRename` 恢复一次；未发不能自动透传。`FltpSendRetainedSet` 另可保留原包。
* Dev56 起 `Misc.c` 可转 `FltpTryPostRenameName`。`FltpCheckSetRenameResult` 要求真实下层 `STATUS_SUCCESS`，复核取消、原目标和全宽结果；发现失配即置 `Revoked`，改回无效。改名时 FO 忙，原线程须另发类 48 以免重锁；普通 post 的 `SetCalls` 又禁跨下发或等待，不能临时归还再取。此冲突未解。

## 清理和关闭：句柄、文件对象和流何时结束

[CtxPreCleanup 和 CtxPreClose](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L405-L645) 只取已有 STREAM，分别在锁内增加 CleanupCount、CloseCount，释放引用并返回 NO_CALLBACK。末柄、末次 FO 解引用和拆流可能相隔很久。

1. **末柄**：`IopCloseFile` 发 CLEANUP。开发版从 `ObpCloseHandleTableEntry` 取 `ExDestroyHandle` 实际结果，核递减前进程、系统句柄数均为 1。建柄回滚、删除时补送或单见 `FO_HANDLE_CREATED` 均不足。合格末柄持原 FO 锁交接，无需柄槽；仅 `IopLockFileObject` 精确返回 `STATUS_SUCCESS` 才配对解锁。
2. **末指针**：`IopDeleteFile` 扣 VPB 引用后发 CLOSE。115 由 `FsRtlPTeardownPerFileObjectContexts` 在下层完成后清 FO 表。开发版可提前摘槽，FO 对容器的引用仍留到完成后。
3. **拆流**：115 FastFAT `close.c:228–271,1131` 可延迟关闭；到 `FatDeleteFcb` 才由 `strucsup.c:2055` 调 `FsRtlTeardownPerStreamContexts`。剩余 STREAM 和开发版模拟 FILE 此时脱链，载荷等末引用释放。

**怎样证明是原 CLOSE**：`fsrtl/filtrctx.c` 在无柄 post 首次发布 FOCX 时记 OPENED/CREATED（1/2）。`IopParseDevice` 核成功且未重解析后记 Parsed（4），`IopCreateFile` 三次输出写完记 OutputsWritten（8），真实末柄记 LastEntry（16）。后两者可乱序；晚建表不能补记，写完不证明用户读到句柄。

删除期先保护原设备。扣 VPB 引用前核零指针计数、标志恰为 `0x1D/0x1E`、表非空、已 CLEANUP 和当前挂载，扣后复核直连和栈深。仅合格原 CLOSE 经五参入口下发，不重引 FO，不读可能复用的 HandleCount，不改投新卷。

**结束 pre**：Dev56 起 `Interface.c:296–342` 将合格 CLEANUP、CLOSE 交给 `FltpDispatchCleanupClose`。至多 APC_LEVEL 接收，仅 PASSIVE 尝试 `FltpSnapshotCleanupClose`。匹配主码后先拒未知位，再跳过 `SKIP_NON_DASD_IO` 行。其余只准 pre，带 post 或同类上下文有多种尺寸即拒整批（`DiskLifecycle.c:148–151,2581–2589`）。空订阅、绑定早失、填充时退役分别返 `STATUS_NOT_FOUND`、`STATUS_VOLUME_DISMOUNTED`、`STATUS_FLT_DELETING_OBJECT`，不改原包。

* 有快照才由 `FltpPerformPreCallbacksWorker` 逐层准入，成功 Enter 才配 Leave。共享 CBD `Flags=1`，原线程、模式、IOSB、栈标志、主次码及 IRP 标志取原包，参数清零。每轮恢复固定输入；PENDING 时原线程等独立首答，不能凭取消抢回。
* 有无快照，CLOSE 均在 pre 和回交结束后尝试摘本 FO 各实例的柄槽。表锁内摘下并自链，锁外排 `ReturnWork`，并发 Delete 或拆卸的输家只撤跟踪。公开注册仍无法建立所需的 post-CREATE 槽。
* 还快照后只转发或本地完成一次。仅 `FLT_PREOP_COMPLETE`、空上下文、`STATUS_SUCCESS`、全宽 `Information=0` 可在原线程成功截停。跳过 FastFAT 后，清理、计数和回收责任仍须另证。

**何时还能 Get**：Dev61 起，真实末柄 pre-CLEANUP 或删除 pre-CLOSE 中，原线程最内层未答窗口可对本层实例和原 FO 调 `FltGetStreamContext`。FsRtl 查找前后复核 V0 流头、FCB/CCB、挂载及窗口，命中另得一份引用。删除中不重引 FO，不循已扣引用的 VPB 取卷。窗口不延续到挂起等待，不授予 Set、Delete 或查名；同流另一 FO 也不能代替。须排除未登记的同线程重入。

## 实例拆卸时，哪些请求仍能继续

手动控制请求和内核调用都走 `FltDetachVolume`。无 `InstanceQueryTeardown` 返 `STATUS_FLT_DO_NOT_DETACH`。询问另借 `Base.RundownRef`，锁外通知；获准且赢得摘链才负责拆卸，先还保护。转工作线程也等事件。[Windows 宿主](WindowsIo.md)的内核入口提交工作项后不等它完成。

**标删、摘链后停止准入**（`DiskLifecycle.c:ChangeMembership`）。Dev56 在 TeardownStart 前等 Base 和逐次调用。若 A 的调用等同批 B 的 Start，先等 A 退出就会挡住 B。Dev62 起 Native ON、精确 SP1 的活动实例按以下顺序退役（`:347–394,1469–1475`）：

1. `StartTeardown` 等 Base，调可选 TeardownStart，返回或未登记即置 `CreateStartDone`。已准入回调仍可执行，甚至尚未进入客户。被动实例仍在 Start 前等 Calls。
2. 同批先发完所有 Start。撤卷另等 `Edge->DiskCreateOwners`，包括其他拆卸方接管实例上的在途选择。各摘链者负责自己的通知，批间无全局顺序。
3. `CompleteTeardown` 依次等 `CreateCalls`、`SetCalls`、`CreateOwners`、`SetOwners`，再通知 TeardownComplete。仅有 SET 行才初始化、等待两项 SET 保护。再等通用工作项并还所有者引用。

115 被动路径在 Start 前清流和柄。开发版合格活动实例在 Complete 后仍可有引用；末引用才清剩余 STREAM/FILE、STREAMHANDLE、INSTANCE 和父卷、过滤器引用，必要时由工作项收尾。注销等过滤器保护归零才释放操作表。快照保住对象寿命，不能阻止撤边或重挂。

## 已有文件或目录上的六参查询

`FltQueryInformationFile`（`@218`，Windows `#201`）和 `FltQueryVolumeInformationFile`（`@216`，Windows `#205`）依次取实例、已有 FO、缓冲、长度、各自的类和可选 `PULONG LengthReturned`。i386 为 `_FltQueryInformationFile@24`、`_FltQueryVolumeInformationFile@24`。**查卷信息用普通文件或目录的 FO。** FastFAT 从它找到卷控制块（VCB），验证根 DCB，按类填系统缓冲（`volinfo.c:317–428`）。

| 入口、主码 | 类别和引入范围 | 最短 / 下发字节数 |
|---|---|---|
| 文件 `@218`，`0x05` | 115 `FileStandardInformation`（5） | 24，定长 |
| 同上，开发版另加 | `FileInternalInformation`（6）、`FileEaInformation`（7）、`FilePositionInformation`（14） | 8、4、8，定长 |
| 卷 `@216`，`0x0A` | 115 `FileFsSizeInformation`（3）、`FileFsDeviceInformation`（4）、`FileFsFullSizeInformation`（7） | 24、8、32，定长 |
| 同上，Dev67 起 | `FileFsVolumeInformation`（1） | 24 / `min(Length, 40)` |
| 同上，Dev67 起 | `FileFsAttributeInformation`（5） | 16 / `min(Length, 22)` |

文件类 7 只查 EA 大小，未启用 `IRP_MJ_QUERY_EA`。`FltIsDirectory`（`@171`）实际查询用文件类 5，分页文件和卷的快捷分支不发包。

**准入**：OFF 或不支持的类返 `STATUS_NOT_SUPPORTED`。ON 先验 PASSIVE、特殊 APC 可用、无顶层 IRP，再验参数、类别、最短长度、打开和 Busy。过短返 `STATUS_INFO_LENGTH_MISMATCH`，足长才限幅。只收同步非警醒、缓冲、已建柄且未清理的普通打开，排除挂载私有根、分页文件、卷和扩展 FO。Busy 返 `STATUS_DEVICE_BUSY`（`InstanceContext.c:1000,1173–1217,1404–1463`）。

**115**（`InstanceContext.c:929–1101`）：用 8 字节对齐的私有缓冲按类长调 `IoQueryFileInformation` 或 `IoQueryVolumeInformation`，走全栈。仅 `STATUS_SUCCESS`、实收恰为类长且复验打开和绑定成功才复制。其余非负完成返错长，警告和错误不复制。预检失败或 `STATUS_INSUFFICIENT_RESOURCES` 且计数仍为 `MAXULONG` 时两项输出不动（与同值完成有歧义）；其余已委托请求失败也按需写计数。

### 开发版怎样定向下发

`QueryGeneratedInformation` 配新 CBD 和清零的非分页缓冲，调私有 `FltpPerformGeneratedQuery`。只有发布完成的合格实例才可发起。下方不得有应收 QUERY 的回调，名称提供者由发布条件排除。按原 FastFAT 栈深另配 IRP 直发，客户地址不下传。完成例程置事件、返 `STATUS_MORE_PROCESSING_REQUIRED`；提交后即使内联完成或异常展开，也等真正完成再取 IOSB、释放 IRP。等待成功只说明已收回请求（`CreateOwner.c:449–569`）。

**硬错误怎样返回**：IOPB 次码保持 0，仅直发 IRP 用私有次码：post 查名 48→`C0`，文件 5/6/7/14→`D0/E0/B0/F0`，卷→`A0`（十六进制）。`nativefat.h:17,37–52` 让管理器和同版 FastFAT 同验卷类及长度。`fatdata.c:343–357,726–744` 另核原 IRP、上下文、线程、顶槽和完成条件；匹配时在原拟排硬错误 APC 处以原错、零长度完成，避免等被阻塞的 APC。次码不证明来源或权限。

### 查询卷标和文件系统名

Dev67（29C6）只扩展 `@216`。两类按字节截断，**`STATUS_BUFFER_OVERFLOW` 警告也可能交付有效前缀**。令 N 为表中的实际下发长度，`Information` 为 N 减剩余字节数。

* **卷标，类 1**（`volinfo.c:623–658`）：先清 24 B，卷标却从偏移 18 开始。`VolumeLabelLength` 报全长 L，实收 `18 + min(L, N−18)`。L 是 0–22 的偶数：挂载最多转 11 个 OEM 字节，设置最多 11 个 WCHAR（`fsctrl.c:1423–1471`，`volinfo.c:1029–1066,1129–1142`）。上限由此得 40 B。核创建时间、`SupportsObjects` 和字节 17 为零；溢出须填满且 L 大于实拷卷标长度。
* **文件系统名，类 5**（`volinfo.c:851–914`）：名从偏移 12 开始，`FAT` / `FAT32` 全长 6 / 10 B。`FileSystemNameLength` 报实拷 K，即 `min(全长, N−12)`，实收 `12+K`。核属性 `0x6` 或 `0x80006`、最大分量 12 或 255、名称等于 UTF-16LE `FAT32` 的前 K 字节。成功 K 只能是 6 或 10；溢出须填满且 K 小于 10。

| 复验输入 | 预期状态 | `Information` / 名称长度字段 |
|---|---|---|
| 空卷标，给 24 B | 成功 | 18 / 0 |
| 8 B 卷标，给 25 B | 溢出，交付 7 B 卷标 | 25 / 8 |
| FAT，给 18 B | 成功 | 18 / 6 |
| FAT32，给 18 B | 溢出，同样只见 `FAT` | 18 / 6 |
| FAT32，给 22 B 或更多 | 成功 | 22 / 10 |

**交付顺序**（`InstanceContext.c:1253–1389`）：

1. 未提交失败不写两项输出。已完成先按 `ULONG_PTR` 核 `Information`，再读所报范围内的字段。定长类只接受精确成功且等长；卷 1、5 只验精确成功或溢出。畸形成功、新类畸形溢出及其他非负完成转 `STATUS_INFO_LENGTH_MISMATCH`；其余警告、错误原样返回，不复制。
2. 结构合格才缩为复制长度。重验 `CheckQueryOpen` 和原目标快照，失败返复验错误、不复制；通过则只复制 `Information` 字节，恢复 CBD 原状态，含溢出。尾部不动，不取偶、不补 NUL。
3. 已完成且正常返回时最后按需写原计数低 32 位，无哨兵。终验失败也可有计数。FastFAT 用两个 `ULONG` 相减（`volinfo.c:293,414`），AMD64 高位非零的错长须用桩或注入。若下层报成功和 `0x100000018`，计数为 24，仍返错长，不复制。异常外传，输出无回滚。

### 生成查询与拆卸怎样交接

Dev64 普通生成查询一直持 Base，可能挡住 TeardownStart。Dev65（10F7，`Volume.c:831–882`；Dev68 `:832–883`）按不可变操作表选择保护，Dev67 两个新类沿用。范围含 `@218`、`@216` 和 `@171` 所用的文件类 5；类 48、post 查名、手动拆卸裁决另走原路径。

* 被动实例仍借 `Base.RundownRef`，Start 前等齐。有操作表且首项非 END 时，即使仅 post 或没有 CREATE、SET，也借 `CreateOwners`，Start 可早于发送、写回或清理，Complete 前须等归还。**活动分支仍受注册限制。** 手动裁决另借 Base，仍可能挡 Start。
* 配 IRP 前在共享锁内依次取实例保护、`Edge->DiskCreateOwners` 和真实 Lower 引用。发送前及交付前对照实际保护地址、Edge、Lower、栈深和当前挂载，失败不改投。外层 `finally` 清 CBD、池，逆还 Lower、Edge、实际取得的 `InstanceRundown`；部分失败只还已取项。撤卷等完 Edge 时实例仍可能欠最后一份保护。
* 直发不取 IOP 的 FO 锁，Busy 仅采样。位置查询须排除重复句柄等并发改位。客户须保活代码、线程、实例、实际打开、FO/FCB/CCB 和独立可写输出至返回或退栈。裸 FO 引用或 Complete 均不足。若 Start 持锁等工作者，工作者在 APC 中又等同一锁，即使下层完成也会互等。

## 三参打开卷

Dev68 已重接 972A：`FltOpenVolume(Instance, VolumeHandle, VolumeFileObject)`，`fltmgr.spec:202` 新增 `@224`（i386 `_FltOpenVolume@12`）。**目前仅有源码证据。** OFF 通过基础检查后返 `STATUS_NOT_SUPPORTED`。ON 限稳定挂载、已发布被动实例、单帧独占直连，下方不得有活动表或名称提供者。见 `Object.c:572–695`、`Volume.c:980–1080`、`VolumeName.c:113–140`。

1. 原线程持有效实例，PASSIVE、APC 可用，无顶层 IRP、待验证设备或同过滤器重入，余栈两验至少 `0x2000`。先清可用输出；柄槽必填，FO 槽可选，须独立可写。卷 `Flags & 1` 非零返 `STATUS_INVALID_PARAMETER`。另取实例 Base、Edge 的 `DiskCreateOwners`、存储栈顶和 Lower，前后核成员、VPB、序列号、设备和栈深。
2. 按 `\Device\HarddiskVolume` 加十进制卷号的计数名，向 `IoCreateFileSpecifyDeviceObjectHint` 传真实 FastFAT 卷设备。访问 `0x100180`、共享 `7`、`FILE_OPEN`、选项 `0x20`。对象属性 `0x640` 比 Windows 的 `0x240` 多强制访问检查，按原主体核权；另传 `0x201`，DDI 合成 `0x301`。Windows 私有 `0x900` 仅供定位。原请求含写属性，排除直开设备；空剩余名经 `FatOpenVolume` 建 `UserVolumeOpen`。
3. 内联扩展使内核提前结束共享记账。仅此同步和属性请求的八种剩余权限子集均无读写删占用，分享全开，首开须有合法空表。核内核柄、类型、精确授权、创建和 IOSB 双 `STATUS_SUCCESS`、`FILE_OPENED`、卷 FO 及原挂载后才交付。
4. 失败按已得资源退引用、关私柄；只取柄时内部释放临时 FO。保护不随柄转交。客户关柄一次，若取 FO 再 `ObDereferenceObject` 一次。末柄 CLEANUP，末引用 CLOSE。前后复核不能冻结重挂，预检后遇 `VPB_LOCKED` 仍有设备计数未配对风险，不保证关闭失败补偿或完成时限。

**为什么不能接着调 `@216`**：`@224` 得到带内联扩展的非缓冲卷 FO。即使类受支持、长度足够，`InstanceContext.c:1000–1001` 仍因扩展返 `STATUS_NOT_SUPPORTED`。普通 `FltCreateFile[Ex]` 仍拒卷。[Windows 五参查询](WindowsIo.md#打开卷和查询卷信息)另开临时卷柄；项目 `FltQueryVolumeInformation` 在 115、Dev68 均仅有声明（`fltkernel.h:1814`、`:1829`），没有导出。

## 普通文件刷新

115 与 Dev68 均无 `FltFlushBuffers` 或 `FltPerformSynchronousIo` 导出。`@209–211` 供分配、复用和释放 CBD，`FltAllocateCallbackDataEx`（`@217`）预配的 IRP 仅供闲置持有。与 [Windows 同步查询](WindowsIo.md#客户持有的同步查询)相比，私有执行器只认内部新包、空 Target、无 `OwnedIrp`、指定查询类长和非空缓冲；另配的 IRP 完成即释放。

[普通刷新](WindowsIo.md#普通文件刷新)须另发主码 `0x09`、次码 `0`、无查询缓冲的请求。仍缺普通文件身份与授权、FO 串行化和防清理、下层回调及硬错误按原状态完成的保证。FastFAT `flush.c` 验 FCB，写回缓存，更新目录项、父目录并按需刷新 FAT，再向目标设备发同一 IRP。设备成功或 `STATUS_INVALID_DEVICE_REQUEST` 时恢复文件系统状态，其他失败保留下层结果。单独 `CcFlushCache` 覆盖不了全程，成功也不证明设备已持久化。

## 跨组件兼容性

**按名导入**。项目 `@177` 仍为 `FltGetContexts`，不能照搬 Windows `#177` 打开卷。`@165/204/205` 仍为 `FltDeleteStreamHandleContext`、`FltUninitializeFileLock`、`FltInitializeOplock`。宿主 `#218` 对应项目 `@23 FltReleaseFileNameInformation`。`FltCheckAndGrowNameControl` 为 `#34`、项目 `@222`，`@34` 已属 `FltGetInstanceInformation`。

**取消状态**：Dev59 起 `FltIsIoCanceled` 用 `@223`（Windows `#165`）。仅在有效借用且绑定原包时读当前 `Irp->Cancel`，不发起取消。清理副本无 IRP 位；闲置生成 CBD 虽有该位，预配或复用后仍无 `Query` 绑定。两者均返 `FALSE`。SET 保存地址不授予读权；发送后原包由传送方独占，汇合后只交结果副本，`CancelledAtJoin` 不能代替当前值。

**私有布局**（i386 / AMD64）：ON 的 `SET_REPLY` 从 Dev56 到 Dev64 仍为 92 / 168 B。加 `CancelByte` 后锁偏移从 56 / 112 移到 60 / 120，旧锁地址落在新指针上；`Window` 改单字节，移至 80 / 152。OFF 的 CREATE 层首也移动。Dev66 静算 SET 组含头上限 64 KiB，可容 809 / 475 层，选择快照另计；结束 pre 增加 `EndInstance` 后独立 Call 记录须 84 / 152 B。CREATE 受计数、指针宽度和实际分配限制。

## 如何复验，什么才算通过

* **仅限 115**：按[构建说明](../README.md#build-and-check) 在独立检出依次运行 `python -IB Build/IntegrateFilterManager.py verify`、`Configure.cmd x64 Debug --native-fat`、`Build.cmd x64 Debug -OEM=Kundows`、`MakeISO.cmd x64 Debug`。Win32 同理。仅 Configure 接受该开关，省略即 OFF，即使旧缓存为 ON。
* **配套条件**：MSVC i386/AMD64 分开核。FltMgr、FltLib、FastFAT 用 `NTDDI_WS03SP1`，内核用 `NTDDI_WS03SP4`；`DLL_EXPORT_VERSION=0x600` 只选导出级。OFF 须不定义 `FLTMGR_NATIVE_FAT_VOLUME`，定义为 0 仍算 ON。内核、驱动、私有头和导入库须同树、同配置、同位宽，115 内核缺开发版新导出。
* **115 记录**：四版各 125 名、218 槽、93 洞。OEM ISO 已构建并安装到桌面。每架构 `@218` 宿主串行桩的用例/委托/复制数（OFF `1441/0/0`、ON `2937/2180/722`）来自源码断言，运行不输出统计（115 评审第 36–38 行）。

### 开发版证据

`Kundows-FilterManager-Dev68-115-ba87` 仅供本机重放和逆撤源码。上文 Win32、OFF 和构建步骤不适用。未授权发布、分发、重配、编链或运行。

1. 在树外核 `SHA256SUMS`（SHA-256 `8358637823edbfdf20b6e8c6cb86f081f9d4b2219eb241c3637cdb03155fe053`），据表核 `Changes.zip` 和 `README.md`。按 `README.md:3–10` 核 ZIP 根清单（SHA-256 `bfd93abd158db3ef22bb8ae3707eab524c4978c0bddbae661ca156a1e8ebbbfd`）、CRC、成员顺序、根表 164 项、7 份子表各 2 项及内外说明一致。
2. 按 `Kundows-FilterManager-Source-115-20261228` 独立恢复上述 115 和 OEM，核 `OEM/after-ReactOS.tsv` 和起始根，保留配置、锁文件、原 Series、010。仅限首次 `Configure.cmd x64 Debug --native-fat` 成功后、首次 Build 前。不用现用树或冻结 OEM 树，不混用其他包或散件，不与配置、构建并行。
3. 在 `Upstream/ReactOS/Source` 只按根 `series`、`trees.tsv` 顺序重放 1–68 各一次，排除 9 件 `*.archive-only`，63 后必须紧接 64。逐件核序号、摘要、段块数、前后树和目录。去 `a/`、`b/` 后双路径须同名，核 `100644`、双侧完整 LF blob、绝对起行、计数、上下文及增删字节。工作件保持 CRLF。
4. 不符即停并保留现场，禁偏移、模糊、跳件或重复。只逆撤已核连续前缀，逐件核后树、后像，交换双侧坐标、计数、索引和增删，再核前像、前树。经过 63 继续撤，最终按母表逐字节复原 115。

* **Dev68 源码**：末树 `2ec2875f6398ac27632b345f176c3dbe1da1c6ef`。68 件、33 文件、169 段、605 块，LF、CRLF 均正放、逆撤。972A 重接只改 `Volume.c`、`fltmgrint.h` 的索引及前者一处块坐标。`0x600` 静算 136→137 名（`0x502` 为 121→122），旧序号保留，未核成品。
* **Dev64 管理器对象**（旧记录）：四组 MSVC `/c` 共 92 次（含 4 个 PCH）均返 0，250 条警告。较 Dev56 仅 `DiskLifecycle`、`CreateOwner`、ON 的 `InstanceContext` 执行节有变，外部依赖名集未扩。两组 ON 均核过 Dirty 比较指令。`0x600` 各组有 135/136 个定义，缺 `FltGetRoutineAddress` 生成表。未含内核、FastFAT、链接、装载或客户运行。

### Dev56 首次 x64 Debug OEM 整编为何停下

`7F46` 的版本沿用旧记录，未独立核实。按 `5D23`，OEM 投影完成，已写 `media.json`；`cmd` 自然退出 `1`，双流为空，无 `built.json`。`stage.py:204–243` 涵盖启动、子进程返回和提交完成标记。VS、MSBuild 或编译器是否启动不明，不能将 `1` 视作 VS 退出码或归因于源码。现场停在 Build，未补标记或进入 MakeISO，**原因未定**。

**合成校准**：`cmd → Python` 用 `DETACHED_PROCESS` 时只录到 cmd 标记，Python 双流指向控制台；`CREATE_NO_WINDOW` 则两边均入文件。后者在 `cmd → 父 Python → 子 Python` 也录全父子双流。子退出 `23`，父报告该码后退出 `1`，cmd 也返 `1`。仅验证合成链采集和退出码转换，未验证 VS，不能解释原失败。

### 仍需运行验证

* **卷接口**：在被动实例上用文件和目录复验上表，另测短缓冲、奇数长度、超限、注入错长、撤卷和终验失败，分记状态、计数、复制及尾部。`@224` 分测只取柄、另取 FO、拒绝访问和清理，核 `@216` 拒绝扩展 FO。29C6 有限模型的 496 次溢出、248 次奇数截断不能代替实测。
* **原版 Ctx**：115 缺导入名，可能在 `DriverEntry` 前装载失败。依次核链接、按名导入、装载、注册、实例发布。注册拒绝据源码；[旧客体记录](ImplementationStrategy.md) 和 COFF 不能代替实测。
* **改名条件**：A 须有 `DELETE`（`io_i.h:161–173`），共享删除只解决共享冲突。排除旁路打开，确认各步成功。单、双开各用新流或记录基线，比较 CREATE/CLEANUP/CLOSE 增量。仅新建 STREAM 时清零（`context.c:507`；递增见 `operations.c:181,481,603`）。
* **单开**：A 改名后 FILE 仍记 `a.txt`，STREAM 和新柄槽记 `b.txt`。CLOSE 后增量 `1/1/1`。改名失败不应更新名称。
* **双开**：独立打开 A、B，同实例同 FCB、不同 FO、共享删除。A 改名后，FILE 和 B 柄槽仍记旧名，STREAM 和 A 的新柄槽记新名。等 A 的 CLOSE 完成再关 B，增量依次 `2/1/1`、`2/2/2`。
* 另测复制句柄、挂起早晚交还、分配失败、卸载和撤卷竞争。核一次下发或本地完成、逆序 post、无重复归还、末引用清理及无遗留等待。删除、退役与实际清理回调分开记录。

**来源与署名**：[Windows-driver-samples 的 Ctx][tables]（© Microsoft Corporation）是客户源码依据。ReactOS FltMgr（Ged Murphy）和内核（Alex Ionescu、Gunnar Dalsnes、Eric Kohl、Filip Navara、Pierre Schweitzer、Thomas Weidenmueller 等）保留原 GPL 署名；`fltkernel.h`（Amine Khaldi）、`ntdddisk.h`（Casper S. Hornstrup，w32api）保留公有领域声明。
FastFAT `fileinfo.c`、`fatdata.c` 保留 © 1989–2000 Microsoft Corporation 及 MS-PL 记录；Kundows 新增 MIT 文件 © 2026 Kundows contributors，`CreateOwner.c` 保留对 `Modules/FilterManager/Dispatcher/src/dispatcher.c` 的改编说明。逐文件许可和修改通知见[分层记录](../Development/layers.json)及各快照原说明。
[ReactOS PR #5100](FltLibStatus.md) 已关闭未合并。FltLib 只借用了状态转换和同步完成逻辑，保留 Ged Murphy、Copyright 2023 Ratin Gao、GPL-2.0-or-later 的原记录。

[tables]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/CtxInit.c#L137-L208
[cleanup]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/CtxInit.c#L557-L690
[setpost]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L757-L1078
[filekeep]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/context.c#L89-L209
[streamkeep]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/context.c#L330-L445
[replace]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/context.c#L653-L749
