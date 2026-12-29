# FastFAT 上的 Filter Manager：从一次打开到最后一次关闭

> 前半篇对照 115、Dev50、Dev53。“开发版”和下表缺口均截至 Dev53。后续差异见 [Dev56 补记](#dev56-补记) 及其后各节。

功能分支提交 `a0d177cac3b2025e0e26ae5dc8742c446800d568` 的第 [115 层](../Development/Reviews/115-FileStandardQuery.md) 对应 ReactOS 树 `02501a2916364d7baff5a9fe355c9f0df608f400`。
Dev50、Dev53 从 115 累计，未入分支，复核须另备快照。前 50 件按 Dev50 源码定位，末三件按补丁名定位。
源码在 `drivers/filters/fltmgr`、`ntoskrnl/io/iomgr`、`ntoskrnl/fsrtl`、`drivers/filesystems/fastfat`。宿主 AMD64 `10.0.26100.9974` 的行为见 [Windows I/O 流程](WindowsIo.md)。

打开 `\d\a.txt`，在同一目录改名为 `b.txt` 后关闭。原版 Ctx 给哪些上下文换名？**三版公开注册都拒绝 Ctx 的操作表**，115 还缺 `FltGetFileContext`、`FltSetFileContext` 两个导入名。以下区分源码路径和样例预期。

| 原请求 | 115 的调用点 | 开发版增加了什么 | Ctx 还缺什么 |
| --- | --- | --- | --- |
| CREATE | `FltpCreate` 会尝试选层；无订阅就转发 | 按主码选层，成功 post 可借尚未建柄的打开 | 公开注册无法产生订阅 |
| SET_INFORMATION | Basic、EOF 有内核交接，管理器透传 | 同目录单叶改名也可交接；另有同步发送、回卷例程 | 无执行这些例程的派发者，改名 post 查名未接 |
| CLEANUP | `IopCloseFile` 走普通栈 | 记录真实末柄；可单独构造 pre 快照 | 无私有 CLEANUP 交接、客户调用或 STREAM 借用 |
| CLOSE | `IopDeleteFile` 发送，完成后清文件对象（FO）的容器 | Dev53 可在下发前摘柄槽；另有 pre 快照 | 发送路径未用快照；无客户调用或 STREAM 借用 |

## 先有卷和实例，才有可选的层

Native FAT 默认 **OFF**：可以管理被动过滤器，不发布原生卷。ON 限单帧、固定本地非热插拔分区、当前已挂载的 FastFAT，管理器须独占直连卷设备。
115 `Interface.c:DriverEntry` 注册文件系统通知，`DiskSource.c` 记住控制设备。`NativeVolume.c` 枚举同驱动的卷，`ReplayVolume` 用 `IoRosOpenMountedFatRoot` 受保护地只读打开根，核对存储设备、卷设备和当前卷参数块（VPB）。
`VolumeDetach.c` 经 `IoRosAttachNativeFatVolume` 建立直连，根流上的 FsRtl 上下文通知撤销；`DiskLifecycle.c` 发布卷、向过滤器提供实例。入口和允许自动附加的 Start 扫描已挂卷，不保证持续发现或截住触发挂载的首个 CREATE。

原版样例的 [操作和上下文表][tables] 有四行 `SKIP_PAGING_IO`：CREATE、SET 有 pre/post，CLEANUP、CLOSE 仅 pre；四种定长上下文共用 `CtxContextCleanup`，无 VOLUME 和名称提供者。
[DriverEntry](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/CtxInit.c#L273-L291) 先注册再 `FltStartFiltering`，启动失败则注销。三份源码的注册检查均见 `Filter.c:61–169,313–415`：

* `FltpCaptureRegistration` 要求 `FLT_REGISTRATION` 2.00、2.02、2.03 的尺寸在 i386 恰为 48/56/60 B，AMD64 为 88/104/112 B。Flags 限 0/1；扩展版三项名称回调及新增尾槽须空，OFF 时扩展版上下文表也须空。
* 操作表为 NULL 或首项 END 才归为空表；首项为 CREATE 即 `STATUS_NOT_SUPPORTED`，仅 post 也一样。拒绝发生在 `FltpHoldOperations` 复制非分页表、查重主码和缓存 SET 行之前。
* 开发版 `DiskLifecycle.c:ActiveFixedLifecycle` 只放宽内部 Start/Attach 资格：须有默认实例、磁盘源、无名称回调；操作限上述四主码的非空子集，标志限低四位；上下文限样例四类的非空子集，每项 1–65535 B。它不能让注册走到复制表这一步。

**原版 Ctx 的调用 ABI**：微软源码固定在 `bc620750290b6bd463a8168ade5e54255ab9cac7`。已核 WDK AMD64 Release 的四个 COFF 对象，共 39 处 `Flt*` 调用，外部导入涉及 15 个 FltMgr 符号和 10 个内核符号。`FLT_REGISTRATION` 为 `0x0203` / 112 B，上下文掩码 `0x1E`，INSTANCE、FILE、STREAM、STREAMHANDLE 分别为 32、16、40、24 B。这批对象不能证明原版 `Ctx.sys` 能链接、装载。

**Start 成功可有零个实例**，还要查卷发布和 Setup 结果。`Filter.c:GetFilterAltitude` 先读 `Parameters\Instances`，键不存在才试 `Instances`。[样例 INF](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/ctx.inf#L53-L132) 设默认实例 Ctx，高度 370070，Flags=0（`0x1` 禁自动、`0x2` 禁手动）。
[CtxInstanceSetup](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/CtxInit.c#L754-L885) 申请非分页 INSTANCE，两次调 `FltGetVolumeName`：先取 `STATUS_BUFFER_TOO_SMALL` 和设备名的字节数，再按计数字符串取名（115 `Volume.c:821–865`；Dev50、Dev53 从 `Volume.c:1377` 起）。KEEP 安装后仍释放分配引用，槽另持一份。

## 打开：原线程如何取回一个完成中的 IRP

`iomgr/file.c:IopParseDevice` 构造 CREATE 请求包（IRP），解析栈仍保有 FO、安全上下文和打开所需的引用。`Interface.c:FltpCreate` 在磁盘帧调用 `CreateOwner.c:FltpDispatchOwnedCreate`。
`CreateInput` 只收原线程、UserMode、PASSIVE、特殊 APC 可用、无顶层 IRP 的普通同步非警醒非目录打开，限 OPEN/CREATE/OPEN_IF，无 EA、相对 FO 或已有句柄。单看一个相似 IRP 不能确立来源。
`DiskLifecycle.c:FltpSnapshotCreate` 在同一段列表共享锁内按高度从高到低计数、填充。115 的 `CreateOperation` 只看首行且要求零标志；开发版查到 CREATE 或 END，非分页普通打开可选 `SKIP_PAGING_IO`，`SKIP_NON_DASD_IO`（`0x4`）跳过。无人订阅时返回 `STATUS_NOT_FOUND`，原包透传。

**有订阅才会执行以下步骤**（Dev50 `CreateOwner.c:639–889,1258–1390`）：

1. 快照持帧的 `DiskCreateOwners` 和各实例的 `CreateOwners`，覆盖等待和回卷。每次普通回调另取 `CreateCalls`，调用一返回就还，使退役通知有机会归还挂起请求。列表锁不跨回调、下发或等待。
2. `Descend` 为每层准备独立的回调数据（CBD）、I/O 参数块（IOPB）和入层副本。pre 标记 Dirty 后，合法的创建方式、属性、共享模式和分配大小修改传给下层；拒绝换 FO、实例、安全上下文或改低 24 位选项。每层 post 重见自己的入层值。
3. NO_CALLBACK 不登记 post；WITH_CALLBACK、直接 SYNCHRONIZE 保存本层 `CompletionContext`，仅 post 行用 NULL。pre COMPLETE 停止下传，只允许本地失败，逆序调用先前已登记的 post，不能凭空造出成功打开。
4. pre PENDING / post MORE_PROCESSING_REQUIRED 把 CBD 交给客户。`FltCompletePendedPreOperation` / `FltCompletePendedPostOperation` 只接受活窗口内首个匹配回复；早到可先存，迟到由原线程在锁外等。发送前可检查取消，客户未归还时不能抢回 CBD。
5. `SendCreate` 只发一次。`CaptureLower` 置事件并返 `STATUS_MORE_PROCESSING_REQUIRED`，暂时截住内核完成。即使下层同步返回或发送后发生取消，原线程也须等到下层完成事件再读 `Irp->IoStatus`。
6. `RunPosts` 从低到高交付。开发版允许在 `NT_SUCCESS` 判定不变时直接修改 I/O 状态块（IOSB），不要求 Dirty；禁止写入 PENDING 或跨越 `STATUS_REPARSE`、`STATUS_REPARSE_OBJECT`。准入已撤时等 TeardownStart 返回，给 draining 副本清理，忽略其结果且不许挂起。
7. 原线程写回最终 IOSB，调用一次 `IoCompleteRequest` 恢复完成，归还快照；顶层没有报 pending。解析器随后仍可失败，post 看到下层成功并不保证调用者拿到句柄。

### 为何 post-CREATE 能先于句柄查名

[CtxPreCreate](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L39-L143) 返回 WITH_CALLBACK，post 见 `NT_SUCCESS` 才以 `NORMALIZED | QUERY_DEFAULT` 查名。此时 `FO_HANDLE_CREATED` 尚未置位，普通带柄查询不适用。
开发版 `CreateOwner.c:RecordLowerOpen` 只记录实际下发、完成为 `STATUS_SUCCESS` 且全宽 `Information` 为 `FILE_OPENED` 或 `FILE_CREATED` 的打开。客户改写成功不能补造这一记录。
`ValidPostCreateOpen` 等只允许当前线程最内层、尚在调用且未回交的普通 post 借用这次打开。核原进程、实例、IRP、IOPB、两份 IOSB、FO、文件和打开控制块（FCB/CCB）、挂载和取消；查名还须原 CBD。内层请求遮住外层，查名中不得重借，已观察到结果失配后改回也无效。
同一借用期允许无柄 FILE、STREAM、STREAMHANDLE 的 Get/Set，不开放按目标 Delete。`FltpGetPostCreateHandleList` 还需新内核导出 `FsRtlRosGetFatHandleListForCreate`；Unsafe 查名没有这份借用。

115 `Misc.c` 中 `FltGetFileNameInformation`、Unsafe、目的名获取均返 `STATUS_NOT_IMPLEMENTED`，Release 为空；`FltParseFileNameInformation`（`@194`）只能拆已有记录。开发版仍无目的名查询，普通及 Unsafe 的受理范围见 Dev50 `Misc.c:238–327`：

* 仅 NORMALIZED，配 DEFAULT/CACHE_ONLY/FILESYSTEM_ONLY/ALWAYS_ALLOW_CACHE_LOOKUP（合值 `0x101/0x201/0x301/0x401`），可加 DO_NOT_CACHE。没有缓存，合格的仅查缓存请求返回 `STATUS_FLT_NAME_CACHE_MISS`。拒绝 CLEANUP、CLOSE 和 draining 的 CBD。
* Dev50 `InstanceContext.c:1558–1797` 对稳定的带柄打开走 `IoQueryFileInformation` 全栈；无柄 post 在原线程另建 IRP，复验原下层、排除会被跳过的下层 QUERY 回调和名称提供者后直发 FastFAT。两路都只查类 48，不回退到类 9，也不能改调只收定长类的 `@218`。
* 115 的 FastFAT（`fileinfo.c:581–591,1579–1659`）将类 48 放在 Vista 条件内。类 9（`FileNameInformation`）向 `FatQueryNameInfo` 传 `FALSE`；若有长名且 CCB 记录以短名打开，可将末段换成短名，不能把结果原样当作规范名。
* 开发版为原生 SP1 补类 48 入口，调用 `FatQueryNameInfo(..., TRUE, ...)`。先给 512 B，头 4 B 报卷内名总字节数 N。仅 `STATUS_BUFFER_OVERFLOW` 且恰填满、N 为偶数且大于 508、前缀和总长合法，才按 `4+N` 重试一次；再溢出返 `STATUS_RETRY`。
* 成功须实收 `4+N` 和合法绝对卷内名；拼接卷设备名，复验绑定后交付独立的分页名称对象。总长至多 65534 B，不能假定尾零。成功取得或用 `FltReferenceFileNameInformation`（开发版 `@221`）增引一次，各配一次 `FltReleaseFileNameInformation`。

**构名缓冲与查名结果分开管理**。Dev53 `NameControl.patch` 在 ON/OFF 增加 `FltCheckAndGrowNameControl`，只给管理器登记且独占使用的活对象扩容。`NewSize` 是总字节数，另留 2 B；内嵌 254 B 时请求 252 不动，254 则扩为 `max(0x400, NewSize+0x202)` 即 1024 B。
只复制 `Length` 字节，失败保留原缓冲，公开容量封顶 `0xfffe`，请求 `0xffff` 返 `STATUS_NAME_TOO_LONG`。外部结构容量够可原样成功，需扩容则返 `STATUS_INVALID_PARAMETER`。`FltpInitNameControl`/`FltpCleanupNameControl` 暂无生产调用，尚未给 `GenerateFileName` 提供缓冲。

## 查到名字后，谁拥有哪一份状态

[CtxPostCreate](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L175-L401) 先查找或创建 STREAM，在资源锁内增加 CreateCount、更新名称；再替换本 FO 的 STREAMHANDLE 并写名；最后用 `Name.Length - Stream.Length` 查找或创建 FILE。这里没有实际调用 Parse。退出时释放名称，对取得的上下文逐一调用 `FltReleaseContext`；辅助操作失败不改原 I/O 结果。

| 上下文 | 查找键和存储位置（`InstanceContext.c`） | 自动解除关联的边界 |
| --- | --- | --- |
| VOLUME | 过滤器 + 卷，节点挂两侧链表；Ctx 未登记 | 任一侧退役时摘走，锁外还引用 |
| INSTANCE | 实例的单槽，`InstanceContextLock` 保护 | 实例最终释放；[TeardownComplete](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/CtxInit.c#L1030-L1059) 仍要 Get/Release |
| STREAM | 实例地址作 OwnerId，挂在 V0 FCB/DCB 的 FsRtl 流表 | 文件系统拆流或实例清退，同流不同 FO 共享 |
| FILE | 115 无存储；开发版在单流 FastFAT 同一张表用 `&Instance->DiskStreamLinks` 作不同 OwnerId | 随流或实例清退；不随单次关闭消失 |
| STREAMHANDLE | 实例 + FO，内核私有 FO 上下文容器（FOCX）内的表 | 本 FO 的 CLOSE 或实例清退；复制句柄仍是同一 FO |

FILE 是模拟槽。`FltSupportsFileContexts` 查 V1 及以上的原生指针；开发版 `FltSupportsFileContextsEx` 有合格实例才可能回退到 V0 模拟。返回真仍需注册、匹配打开和空闲资源。开发版 FILE 的 Get/Set/Delete 分别为 `@111/240/220`，SupportsEx 为 `@258`（`0x600+`）。

* `FltAllocateContext`（`@96`）给客户一份引用。非分页头记引用、归属和清理函数，分页载荷另配。开发版 ON 对大于 65535 B 的请求先报 `STATUS_INVALID_BUFFER_SIZE`、保留有效输出槽原值，普通非分页池的定长载荷显式清零；不可推及 Ctx 的三个分页类型。
* [FILE][filekeep]、[STREAM][streamkeep] 的 Get 命中即增引，只在 `STATUS_NOT_FOUND` 且允许创建时分配。KEEP 成功多一份槽引用；竞争输家得 `STATUS_FLT_CONTEXT_ALREADY_DEFINED`，请求旧值才增引，样例释放新值、接用旧值。[柄槽 REPLACE][replace] 转交旧槽引用，客户用完释放；不接收则由管理器在锁外释放。
* 115 的 `Used` 阻止重装。开发版仍链接的对象优先报 `STATUS_FLT_CONTEXT_ALREADY_LINKED`；对未设置对象调 `FltDeleteContext` 不耗掉它。完全解绑且客户仍持引用时，可重装到同一过滤器的合格槽。摘槽不消费客户手中的引用。
* 旧链接只归还自己持有的引用，延迟工作项不得清除新归属。FsRtl 回收或高 IRQL 末次归还可经 `CriticalWorkQueue`；分页对象的客户须在 ≤ APC_LEVEL 释放。末引用才触发一次 [Ctx 清理][cleanup]，释放名称、资源，再释放存储和过滤器保护。

复验须检查实际内容。[文件名分配失败分支](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/context.c#L270-L279) 仍可返回 `STATUS_SUCCESS`；增加计数或替换柄槽后，后续步骤也可能失败。只看 CREATE 的返回码会漏掉部分更新。

## 同目录改名：同步 post 的结果从哪里来

[CtxPreSetInfo](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L649-L739) 只为 Rename/RenameEx 返回 `FLT_PREOP_SYNCHRONIZE`，要求原线程、IRQL ≤ APC_LEVEL 的 post。[成功的 post][setpost] 先取 INSTANCE，再查当前名，更新已有 STREAM、替换本 FO 的 STREAMHANDLE；FILE 只取不改。
FastFAT `fileinfo.c:FatSetRenameInfo` 可等待 oplock，并在重建名称时丢弃 FCB 的 `FullFileName`；`FatQueryNameInfo` 必要时重建它。请求中的目标叶名不能代替完成后重新查询的名称，同名成功也不证明发生了改名。

**已有调用路径**：115 `iomgr/iofunc.c:IopTryNativeReadSet` 只在 `NtReadFile` 的普通 IRP 路径及 `NtSetInformationFile` 的 Basic（40 B）、EOF（8 B）路径尝试交接。开发版加 `FileRenameInformation`（类 10），不含 RenameEx。
开发版 `nativefatreadset.h:RosNativeFatIsRenameLeaf` 核捕获缓冲：单叶 1–255 个 WCHAR，无父目标、根句柄、斜杠、冒号、NUL、`.` 或 `..`，替换标志合法且一致。最终语义仍由 FastFAT 判断。
I/O 管理器（IOP）持原同步 FO 锁和引用，核原线程、顶槽、VPB 及独占直连关系，推进一层，调用 `FromProducer(Frame, Irp, File, Lower, SourceMajor)`。未选中走普通路径；一旦交接，哪怕失败或 pending 也不重发。
Dev50 `Interface.c:292–317` 的 `FltpDispatchNativeReadSet` 实际调用 `FltpForwardReadSet(Lower, Irp, NULL)`，跳过当前栈位下传，没有订户或完成例程。普通派发、`Busy` 或栈字段不能证明来自这个五参入口。

**Dev50 的 SET 例程尚无上层调用者**（`DiskLifecycle.c:1547–2354`、`ReadSetCompletion.c`）：

1. `FltpBuildSetLayers` 保留原始快照；一份共享 CBD 和工作 IOPB 贯穿各层。pre 的初始标志为 `0x9`，进入 post 时按位或入 `0x80000`。`SetFile` 四指针宽的前缀整体复制，`ParentOfTarget` 与源 FO 分开，`InfoBuffer` 指向原 `SystemBuffer`。各层另存浅拷贝、相关对象和完成上下文。
2. 上层以 FO A、参数 P 进入，置 Dirty 改成 B/Q；下层 pre/post 见 B/Q，上层 post 仍见 A/P。未标脏、文件为空或实例被改时回退目标 FO，其他浅参数仍可能可见；管理器不替客户引用新目标。`FltpFinishSetPre` 在每层 pre 结束时记录差异并清 Dirty，`FltpFinishSetPost` 不逐层清 Dirty。
3. 指针不变也能原地换名，故另存原字节 `[0, FIELD_OFFSET(FILE_RENAME_INFORMATION, FileName)+FileNameLength)`，不取尾部填充。每次 pre 决定和发送前比较。发现改动不能照发原包，也没有改参下传路径。
4. `FltpFinishSetPre` 对 COMPLETE 只回卷先前层。若此时状态为 PENDING、−1 或 `STATUS_REPARSE`，清整份 IOSB 再置 `STATUS_INVALID_PARAMETER`；普通 post 的非法编辑回滚到该层进入前的整份 IOSB，合法结果连同全宽 Information 传给上层。
5. `CreateOwner.c` 的 `FltpOpenSetReply`、`FltpReturnSetReply`、`FltpJoinSetReply` 区分直接返回与挂起回交；挂起时，首个匹配回复和调用返回都齐了才取回 CBD。只有直接 SYNCHRONIZE 能作同步承诺，WITH_CALLBACK、仅 post 或挂起后回复都不能补作承诺。
6. 原线程保有 IOP 的 FO 锁，释放管理锁和 `SetCalls`、退出临界区。`FltpSendSetRename` 复验后才经 `FltpSendSynchronousSet` 下发，完成例程截住 IRP。等待被中断可尝试取消，仍须等到 `STATUS_WAIT_0` 才读取 IOSB；内联完成也要等。
7. `FltpCheckSetRenameResult` 只认真实下层 `STATUS_SUCCESS`，还要核取消、原目标和全宽结果；观察到失配后不得恢复。它与 `FltpPushSetNameScope` 都未接入查名。已发即使失败也要逆序结清 post，由 `FltpResumeSetRename` 恢复完成一次；未发不能自动透传。

`FltpCommitPendingSet` 标记原包挂起，`FltpSendRetainedSet` 可在完成时继续或保留原包，也都缺执行者。客户交还 CBD 不能决定 IRP 是否已报 pending。承诺同步前须保证原线程能处理 APC 重入、取消、未发收尾和退役竞态；下层或客户不归还会一直等。改名时 FO 正忙，不能套用要求空闲 FO 的带柄查询。

## 清理和关闭：句柄、文件对象和流何时结束

[CtxPreCleanup 和 CtxPreClose](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L405-L645) 只取已有 STREAM，分别在锁内增加 CleanupCount、CloseCount，释放引用并返回 NO_CALLBACK。末柄、末次 FO 解引用和拆流可能相隔很久。

1. **末柄**：`IopCloseFile` 发送 CLEANUP。开发版从 `ObpCloseHandleTableEntry` 取得 `ExDestroyHandle` 的实际结果，文件关闭方法还须核递减前进程及系统句柄数均为 1。建柄回滚、删除时补送 CLEANUP、单独的 `FO_HANDLE_CREATED` 均不能证明正常末柄。
2. **末指针**：`IopDeleteFile` 扣 VPB 引用后发送 CLOSE。115 在下层完成后才由 `FsRtlPTeardownPerFileObjectContexts` 清 FO 表。Dev53 令合格的柄槽提前失效，FO 对容器的引用仍留到完成后。
3. **拆流**：115 FastFAT `close.c:228–271,1131` 可延迟关闭；到 `FatDeleteFcb` 才由 `strucsup.c:2055` 调 `FsRtlTeardownPerStreamContexts`。未被显式删除或实例清退的 STREAM、开发版模拟 FILE 此时才脱链，载荷还要等最后一份引用。

Dev50 `fsrtl/filtrctx.c` 在无柄 post 首次成功发布 FOCX 时记 OPENED/CREATED（1/2）。`IopParseDevice` 核原解析成功且未重解析后记 Parsed（4），`IopCreateFile` 三次输出写完记 OutputsWritten（8），真实末柄记 LastEntry（16）。后两者可乱序；晚建表不能补记，写完也不证明用户读到句柄。
Dev53 `IopClose.patch` 在删除期保护原设备。扣 VPB 引用前核零指针计数、事实恰为 `0x1D/0x1E`、表非空、已 CLEANUP 和当前挂载，扣后复核直连和栈深。仅合格的原 CLOSE 通过五参入口下发，不重引 FO，不读已可能复用的 HandleCount，不改投新卷。
Dev50 已有的 `FltpUnlinkStreamHandleContextsForClose` 至此有了内核调用点。它在下发前摘本 FO 各实例的槽，表锁内摘下并自链确定唯一归还者，锁外排 `ReturnWork`；并发 Delete/detach 的输家只撤跟踪。此处不查名或借 FCB。公开注册仍不能产生所需的 post-CREATE 槽。

Dev53 `EndSnapshot.patch` 的 `FltpSnapshotCleanupClose` 只供原线程在下发前选择仅含 pre 的行，命中带 post 的行则拒绝整批。空订阅、早期绑定失败、填充时退役分别返 `STATUS_NOT_FOUND`、`STATUS_VOLUME_DISMOUNTED`、`STATUS_FLT_DELETING_OBJECT`，均不改 IRP。
`FltpEnterCleanupCloseCall` 成功才配 `FltpLeaveCleanupCloseCall`，最后 `FltpReleaseCreate` 一次。Dev53 未接私有 CLEANUP 生产者、CLOSE 快照调用、客户执行或 pending 回交。删除中的 FO 不能沿用要求活打开和原 VPB 的普通 STREAM 查询。

**实例可先于文件退役**。115 `DiskLifecycle.c:184–232` 的被动路径在 TeardownStart 前清流和柄。开发版活动路径先撤成员，排空逐次 Calls → TeardownStart → 等 Owners 归还 → TeardownComplete → 排空通用工作项。
普通实例引用可跨过 Complete。末引用归还后才清剩余 STREAM/FILE、STREAMHANDLE、INSTANCE 和父卷、过滤器引用；必要时由工作项收尾。快照维持对象寿命，不能阻止撤边或重挂。注销还须等过滤器保护归零才能释放操作表。

## 定长查询与跨组件约定

115 `InstanceContext.c:929–1101` 的 `FltQueryInformationFile`（`@218`，六参，i386 `_FltQueryInformationFile@24`）只查 `FileStandardInformation`（类 5，24 B）。OFF 或其他类返 `STATUS_NOT_SUPPORTED`。ON 须持匹配实例和稳定的已建柄普通文件或目录，同步、非警醒、缓冲，PASSIVE、特殊 APC 可用、无顶层 IRP；Busy 返 `STATUS_DEVICE_BUSY`。
`IoQueryFileInformation` 用 8 字节对齐的私有缓冲走全栈。仅 `STATUS_SUCCESS`、恰好 24 B 且复验打开及绑定成功才复制。短缓冲或其余非负完成返 `STATUS_INFO_LENGTH_MISMATCH`，警告、错误不复制。预检失败或资源不足且内部计数仍为 `MAXULONG` 时两项输出不动（与同值完成有歧义）；其余委托即使失败也按需写回计数。

开发版 `QueryGeneratedInformation` 实调 `CreateOwner.c:FltpPerformGeneratedQuery`。`@218` 支持文件类 5/6/7/14（标准/内部/EA/位置，24/8/4/8 B），`FltIsDirectory`（`@171`）的普通查询复用它；`FltQueryVolumeInformationFile`（`@216`）查卷类 3/4/7（24/8/32 B）。
**文件类 7** 是 4 B 的 `FileEaInformation`，只查询 EA 大小信息。这里的 FastFAT 未启用实际 EA 获取，不能据此认定支持 `IRP_MJ_QUERY_EA`。
管理器另分配 CBD、非分页缓冲和 IRP，确认发起实例以下没有应接收请求的 QUERY 回调，复核原目标后直发并等待。先按 `ULONG_PTR` 验长再截成公开 ULONG：AMD64 返回 `0x100000018` 可报 24 但不得复制。直发不取 IOP 文件锁，Busy 为零只是一瞬，位置查询须排除经任何句柄并发改变文件位置。
这条内部路径没有开放通用 Perform。115 的 `@209–211` 只分配、复用、释放生成的 CBD；`FltAllocateCallbackDataEx`（`@217`）的预分配选项即使取得 IRP 也不发送。

开发版 `sdk/include/reactos/drivers/nativefat.h` 约定直发查询的私有次码：post 名称 48→`C0`，文件 5/6/7/14→`D0/E0/B0/F0`，卷→`A0`（十六进制）。FastFAT `fatdata.c` 在原本要排硬错误 APC 处核完整请求形态，匹配才以原错误及零长度完成，避免发起方等待被阻塞的 APC。次码本身不能证明来源或权限。
默认须**按名导入**。宿主 `FltQueryInformationFile` 为 `#201`，`#218` 对应项目 `@23 FltReleaseFileNameInformation`；`FltCheckAndGrowNameControl` 为 `#34`，Dev53 用 `@222`（`@34` 已是 `FltGetInstanceInformation`）。公开布局一致也须核私有头、内核导出和路由约定。

## Dev56 补记

Dev56 从 115 累计 56 件（树 `d6b52795f21aa6a155ca8d7dfb457f763ba44c36`），不叠加 Dev53。Dev56 至 Dev61 及下列独立候选均未合入分支、未运行。下文按各自父树静态复核，管理器对象编译另列。

**结束请求**：`IopCleanup.patch` 在真实末柄（递减前进程和系统句柄数为 `1/1`）持 FO 锁发送 CLEANUP，无需 STREAMHANDLE 槽。仅 `IopLockFileObject` 精确返回 `STATUS_SUCCESS` 才配对解锁。
`EndPre.patch` 把合格的 CLEANUP、CLOSE 原包交 `FltpDispatchCleanupClose`（`Interface.c:296–324`）。有快照时，`FltpPerformPreCallbacksWorker` 用共享 CBD 逐层调 pre。遇 PENDING，原线程等独立执行者交还。最后一次 pre 及回交结束后仅 CLOSE 摘柄槽，归还快照后才转发或完成。

**原包只处理一次**。`EndContract.patch`（Dev56 独立候选 2B64）仅修正 `nativefatreadset.h` 注释：后三参只在转发或完成前有效。拒接也转发一次，不得重发。仅合格的 CLEANUP、CLOSE 可由原 IOP 线程改作本地完成，须 `FLT_PREOP_COMPLETE`、空上下文、`STATUS_SUCCESS` 和 `Information=0`。此时跳过 FastFAT，清理或关闭责任仍须另证。

**关闭前取流**（`PreCloseStream.patch`，Dev56 独立候选 8D21）：仅在真实末柄 pre-CLEANUP 或删除 pre-CLOSE，原线程可在当前层回复窗口已开且未答时，对原 FO 同步调用 `FltGetStreamContext` 取 FastFAT V0 已有 STREAM。复验原 FCB/CCB，成功另得一份引用。删除中的 FO 不重引、不保留，不循已扣引用的 VPB 取卷。异线程、另一 FO 或交还后无此资格；不能推广到任意客户或未登记的同线程重入。

**改名后查名**：`RenameName.patch` 为同步 post 提供查名例程。确认下层改名成功后，原线程另发 IRP 查类 48，避免 `IoQueryFileInformation` 重锁 FO。但 `SetCalls` 会跨越查询下发和等待，违反执行保护须先释放的约定。Dev56 的 SET 仍透传，未调用此例程。

**手动拆卸**：Dev56 的控制请求（`Dispatch.c:638`）和内核调用都走 `FltDetachVolume`（`DiskLifecycle.c:828–890,930–943,991–997`）。询问获准且摘链成功后同步执行两阶段，转工作线程也等事件。[Windows I/O 流程](WindowsIo.md) 中宿主内核入口排队成功后不等工作项。

Dev56 `StartTeardown` 在 TeardownStart 前等 `Base.RundownRef`、`CreateCalls` 及适用的 `SetCalls`，`CompleteTeardown` 在 TeardownComplete 前等相应 Owners。

`TeardownOrder.patch`（Dev56 独立候选 63A2）限 Native ON、WS03SP1 的活动表。先标删、摘链，Start 可与已获准的回调重叠。批内先发完 Start，再逐实例等正常调用（Calls）和选中借用（Owners）归还，才通知相应 Complete。`CreateStartDone` 只表示本实例 Start 已返回或未登记。`Base.RundownRef` 仍在 Start 前等，生成查询仍可阻塞 Start。没有主动排空完成节点。

## Dev57 和 Dev58：普通 CREATE 与清理通知

两份增量依次接在 Dev56 上，静态复核含有限模型检查，未编译或链接。下表比较 `FLT_CALLBACK_DATA.Flags`，与 IOPB 的 `IrpFlags` 分开。

| 依据 | CREATE pre → post | 标志来源及影响 |
| --- | --- | --- |
| Windows AMD64 `10.0.26100.9974`（宿主静态） | `0x9` → `0x80009` | CREATE 即使无 EA，`FltpMoveIrpToCallbackData` 也置 `SYSTEM_BUFFER`（`0x8`，RVA `0xED4B–0xED57`）；post 在 `0x68BF` 再置 `0x80000`。 |
| Windows 客体（FAT16 实测） | `0x9` → `0x80009` | 磁盘件 `10.0.26100.9278`。两次同步打开共 4 条 pre、4 条普通 post。`IrpFlags=0x884`，post 第四参均为 `0`。 |
| 115 至 Dev56 | `0x1` → `0x80001` | `CreateOwner.c` 的 `InitializeLayer`、`RunPosts` 分别赋值。 |
| Dev57（`CreateCbdFlags.patch`）及 Dev58 | `0x9` → `0x80009` | `Descend` 仅为 CREATE 补 `SYSTEM_BUFFER`，`RunPosts` 与 `ValidPostCreateOpen` 同步更新普通 post 标志和借用检查。原 IRP 不改，CLEANUP、CLOSE 的 pre 仍为 `0x1`。 |

**Dev58（`CreateDrainCopy.patch`）** 只在本地已有终态或下层已完成后处理迟到的清理通知。`RunPosts` 逆序回卷时，若本层已订阅 post 而 `FltpEnterCreateCall` 失败，才等 `CreateStartDone`（TeardownStart 返回或未登记），再由 `DrainCompletionNode` 通知一次。没有提前排空活动完成节点。

清理副本从 Dev57 的 `0xC0009` 和当轮结果改为 `0xC0000` 和 `STATUS_FLT_POST_OPERATION_CLEANUP / 0`。`Thread=NULL`，无原 IRP 或 `Query` 绑定。IOPB 独立，内部指针仍属借用。通知保留本层 `CompletionContext`，第四参为 `1`。副本修改不回写，返回码被忽略，`PublishReply` 拒绝无绑定的交还。

**原版 Ctx**：`CtxPostCreate` 忽略第四参。清理状态未通过 `operations.c:113` 的 `NT_SUCCESS` 检查，跳过第 123 行查名。

**普通 CREATE 共享 CBD**（`CreateSharedCbd.patch`，Dev58 独立候选 C492）：各层 pre 共用 CBD 和工作 IOPB，分别浅存入参。普通 post 沿用同一 CBD，`Iopb` 切到本层入参副本。同址不能辨认跨层迟答，每轮只可交还一次。

**C492 的失效条件**：pre 决策后清 Dirty，post 间不清。即使打开和 IOSB 不变，下层 post 留下 Dirty，上层就会见到 `0x80080009`，不满足 `ValidPostCreateOpen`（`CreateOwner.c:1297`）精确要求的 `0x80009`。无柄查名返回 `STATUS_FLT_INVALID_NAME_REQUEST`，FILE、STREAM、STREAMHANDLE 借用资格也随之丧失。

**F9C2**（`CreatePostDirty.patch`，已静态复核）：在 C492 上独立修正一行。`ValidPostCreateOpen` 只在比较 `Flags` 时屏蔽 Dirty，`0x80009` 和 `0x80080009` 均可继续，其余校验全部保留。Dirty 仍对客户可见。恢复无柄借用资格不保证相应 DDI 调用成功。

## Dev59：查询当时的取消状态

`IoCancelQuery.patch`（B76A）直接接 Dev58，树 `3e108ff979fd6053d1390375f1902968c6a49f70`，通过静态复核。`Filter.c:136–141` 仍拒绝活动操作表，SET 仍透传。

`FltIsIoCanceled`（`CreateOwner.c:153–159,237–250`）在有效借用且绑定原 IRP 时，每次只读一次当时的 `Irp->Cancel` 字节，不发起取消。清理副本无 IRP 位；闲置生成的 CBD 有该位，但即使预分配或复用也无 `Query` 绑定。两者均返回 `FALSE`，不读包。闲置行为是项目约定，不能外推到 Windows。

**SET 发出后禁止据此读原包**。即使下层已完成并汇合，传输约定也只交付结果副本，`CancelledAtJoin` 不能代替当前值。

项目默认序号为 `@223 FltIsIoCanceled`，保留 `@165 FltDeleteStreamHandleContext`。两版 Windows 的 `FltIsIoCanceled` 均为 `#165`，按名一致，按序不同。按 `.spec` 静态复算，`0x600` 表共 136 名。

## 如何复验，什么才算通过

* **分支 115**：按 [构建说明](../README.md#build-and-check) 在独立检出运行 `python -IB Build/IntegrateFilterManager.py verify`，再依次 `Configure.cmd x64 Debug --native-fat`、`Build.cmd x64 Debug -OEM=Kundows`、`MakeISO.cmd x64 Debug`。Win32 同理。仅 Configure 接受该开关，省略即 OFF，含原缓存为 ON 的情形。
* **成套条件**：MSVC i386/AMD64 分开核。FltMgr、FltLib 和 FastFAT 目标为 `NTDDI_WS03SP1`，配套内核为 `NTDDI_WS03SP4`；`DLL_EXPORT_VERSION=0x600` 只选导出级。内核、驱动、私有头和导入库须同树、同配置、同位宽，不能把开发版驱动配给缺少新导出的 115 内核。
* **115 已有证据**：双架构 × OFF/ON 四版各 125 个导出名、218 槽、93 洞；每架构 `@218` 宿主串行桩的试例/委托/复制为 OFF `1441/0/0`、ON `2937/2180/722`。115 OEM ISO 已构建并安装到桌面。三者分别核导出、查询分支和安装，均未验收原版 Ctx。
* **Dev50**（树 `2aea4b5b86f9d74e2db7be07d98cc6231a898d62`）：每架构 ON 24、OFF 22 次 CL，共 92 次（含 4 个 PCH），250 条警告，本批未链接。
* **Dev53**（树 `b221f0b7ccd5dc33d813caeaaa730b62c17fefd4`）：53 件、32 文件、+6503/−752。历史 `Changes.zip` 的 SHA-256 为 `ecef9cc8aa9819caa7f08e6476073505e7617f7def53b4e52a0d7473a1c3a1c3`。
  只在独立 115 副本首次 Configure 后、首次 Build 前复核。核摘要，按 `series` 1→53 各应用一次，逐件核前后树及精确上下文，不叠加 Dev50 或两份 `*.archive-only`。重配前按 53→1 撤回并核还原 115。原记录按 LF、CRLF 核 130 文件段、442 块。
* **Dev56**：管理器 MSVC `/c` 独立复核覆盖 i386、AMD64 各自的 ON/OFF。92/92 次 CL 自然退出，返回码均为 0；0 错误，250 条警告与 Dev50 内容相同（16 条仅源行号移动）。四组合计新增 59 个过程，两组 ON 各新增 6 个跨单元未定义名，均在同组找到定义。内核 `file.c` 和 `fltmgr.spec` 仅核补丁索引，本批未链接。
* **Dev61**（树 `79f140118b50da355c1d621059366d985467c685`）：从 115 累计 61 件，涉及 32 个文件、150 个文件段、538 块。LF 和 CRLF 均已正向重放、逆向还原。未编译、链接或运行，未合入分支。
  第 60 件沿用 2B64 的注释修正。第 61 件将 8D21 重新定位到 Dev60，实际使用 `PreCloseStream.Dev60.patch`。63A2、C492、F9C2 均不在 Dev61。

**客户验收**：115 缺导入名，原版 Ctx 可能在 `DriverEntry` 前装载失败。注册拒绝来自源码检查，实际观察须先通过装载和初始化。逐项核同版链接、按名导入、装载、注册、实例发布；[旧客体记录](ImplementationStrategy.md) 和 COFF 分析不能替代下列运行验证。

* 单开 A 成功并确实改名后，预期 FILE 的完整名称仍以 `a.txt` 结尾，STREAM 和新柄上下文以 `b.txt` 结尾。按 CREATE/CLEANUP/CLOSE 顺序计数最终为 `1/1/1`。改名失败不应更新名称。
* 双开须在改名前独立打开 A、B，确认不同 FO、同实例同 FCB、允许共享删除且下层实际改名成功。A 改名后，共享 FILE 仍记旧名，STREAM 记新名，A 的柄槽换新，B 的仍记旧名。等 A 的 CLOSE 完成再关 B，预期计数依次为 `2/1/1`、`2/2/2`。
* 还应覆盖复制句柄、挂起早晚回交、分配失败、卸载与撤卷竞争；逐项核一次下发或本地完成、逆序 post、无重复归还、末引用清理且无遗留等待。删除或退役可早于清理回调，须分别记录。

**来源与署名**：[Windows-driver-samples 的 Ctx][tables]（© Microsoft Corporation）是客户源码依据。ReactOS FltMgr（Ged Murphy）和内核（Alex Ionescu、Gunnar Dalsnes、Eric Kohl、Filip Navara、Pierre Schweitzer、Thomas Weidenmueller 等）保留原 GPL 署名；`fltkernel.h`（Amine Khaldi）、`ntdddisk.h`（Casper S. Hornstrup，w32api）保留公有领域声明。
FastFAT `fileinfo.c`、`fatdata.c` 保留 © 1989–2000 Microsoft Corporation 及 MS-PL 记录；Kundows 新增 MIT 文件 © 2026 Kundows contributors，`CreateOwner.c` 保留对 `Modules/FilterManager/Dispatcher/src/dispatcher.c` 的改编说明。逐文件许可和修改通知见[分层记录](../Development/layers.json)及各快照原说明。
[ReactOS PR #5100](FltLibStatus.md) 已关闭未合并。FltLib 只借用了状态转换和同步完成逻辑，保留 Ged Murphy、Copyright 2023 Ratin Gao、GPL-2.0-or-later 的原记录。

[tables]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/CtxInit.c#L137-L208
[cleanup]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/CtxInit.c#L557-L690
[setpost]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L757-L1078
[filekeep]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/context.c#L89-L209
[streamkeep]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/context.c#L330-L445
[replace]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/context.c#L653-L749
