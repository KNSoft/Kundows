# FastFAT 上的 Filter Manager：从一次打开到最后一次关闭

打开 `\d\a.txt`，同目录改名为 `b.txt` 后关闭。按微软 Ctx 源码，各步成功后流和本次打开记新名，文件上下文仍记旧名。**原版 Ctx 未运行。** 正式 [115](../Development/Reviews/115-FileStandardQuery.md) 缺 `FltGetFileContext`、`FltSetFileContext` 两个导入名；开发版已补名，仍拒绝活动操作注册，生产 SET 透传。

**正式线止于 115（原记录 `8fd0210b`）。累计 Dev79 源码已通过本机静态验收，未合入，生产门仍关。Dev65–79 未实编。** 行号默认取 Dev79 的 `drivers/filters/fltmgr`、`ntoskrnl/io/iomgr`、`ntoskrnl/fsrtl` 和 `drivers/filesystems/fastfat`。历史坐标另标。`@` 为项目导出序号，`#` 为 [Windows 序号](WindowsIo.md)。

## 先有卷和实例，才有可选的层

Native FAT 默认 **OFF**：可管理被动过滤器，不发布原生卷。下文原生路径限 ON、同版 MSVC i386 / AMD64、默认有符号 `char`、FltMgr 和 FastFAT 精确 WS03 SP1、配套内核 SP4。只考虑稳定挂载的本地固定非热插拔分区，单帧独占直连。

115 `Interface.c:DriverEntry` 登记文件系统通知，`DiskSource.c` 记控制设备。`NativeVolume.c:ReplayVolume` 只读开根，核存储设备、卷设备和卷参数块（VPB）。`VolumeDetach.c` 直连，`DiskLifecycle.c` 发布卷并提供实例，根流的 FsRtl 上下文通知撤销。入口和允许自动附加的 Start 扫描已挂卷，不保证持续发现或截住触发挂载的首个 CREATE。

Ctx 的[操作和上下文表][tables]为 CREATE、SET 登记 pre/post，为 CLEANUP、CLOSE 只登记 pre，均跳过分页 I/O。四类定长上下文共用清理函数。[DriverEntry](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/CtxInit.c#L273-L291) 先注册再 Start，启动失败则注销。

* **注册先被拒**：`Filter.c:136–141,330–332` 要求操作表为 NULL 或首项 END。首项 CREATE 即报 `STATUS_NOT_SUPPORTED`，仅 post 也一样。`DiskLifecycle.c:122–156` 放宽的是内部 Start/Attach，限上述四主码和四类上下文的子集，不能绕过注册。
* **Start 成功可有零实例**。`GetFilterAltitude` 先读 `Parameters\Instances`，键不存在才试 `Instances`。[样例 INF](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/ctx.inf#L53-L132) 只列默认 Ctx，高度 370070，Flags=0。旧 AMD64 Release 四个 COFF 对象涉及 15 个 FltMgr、10 个内核导入名，注册 `0x0203` / 112 B，未证明链接或装载。
* [CtxInstanceSetup](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/CtxInit.c#L754-L885) 申请非分页 INSTANCE，先探长再取卷名（`CtxInit.c:775,811`，`FltGetVolumeName @17 / #152`）。KEEP 成功后仍须还分配引用。长度不含 NUL，成功也写非空第三参。115 `Volume.c:821–865` 调 `RtlCopyUnicodeString`，余 1 B 也写一个 WCHAR；开发版 `:1598–1647` 把临时容量向下取偶，避免越界。

## 打开：原线程如何取回一个完成中的 IRP

`iomgr/file.c:IopParseDevice` 构造 CREATE 请求包（IRP），持文件对象（FO）和安全上下文。`Interface.c:FltpCreate` 转 `CreateOwner.c:FltpDispatchOwnedCreate`。`CreateInput` 只收原线程、UserMode、PASSIVE、特殊 APC 可用、无顶层 IRP 的同步非警醒非目录 OPEN/CREATE/OPEN_IF，排除 EA、相对 FO 和已有句柄。

`DiskLifecycle.c:2922–2951,3098–3224` 持共享锁由高到低选层。115 只看首行且要求零标志；开发版查到 CREATE 或 END，非分页打开可选 `SKIP_PAGING_IO`，跳过 `SKIP_NON_DASD_IO`。无订阅则透传。

**以下须先有订阅**（`CreateOwner.c:1072–1357,2319–2461`）。快照持帧 `DiskCreateOwners` 和实例 `CreateOwners`，普通回调另取 `CreateCalls`。列表锁不跨回调、下发或等待。

1. `Descend` 逐层浅拷贝入参，各层共用首槽回调数据（CBD）、参数块（IOPB）和回复锁。pre 标 Dirty 才提交合法的处置、属性、共享和分配大小修改，拒换 FO、实例、安全上下文或改低 24 位选项。决定后清 Dirty。
2. NO_CALLBACK 放行；WITH_CALLBACK 和直接 SYNCHRONIZE 留 post 与完成上下文，仅 post 行用 NULL。pre COMPLETE 只准本地失败。截停或拒绝改参仍逆序通知上层。
3. `SendCreate` 至多发一次。`CaptureLower` 置事件并返 `STATUS_MORE_PROCESSING_REQUIRED`，截住完成。内联或发后取消也等事件再读 I/O 状态块（IOSB）。
4. `RunPosts` 只导入一次终态。post 见本层入参副本和当前 IOSB。改结果无需 Dirty；仅 `NT_SUCCESS` 分类不变、未写 PENDING 且前后均非 `STATUS_REPARSE`、`STATUS_REPARSE_OBJECT` 才接纳，否则整对回滚。post 间保留 Dirty。
5. 原线程写回最终 IOSB，一次 `IoCompleteRequest` 恢复完成，归还快照。顶层不报 pending；解析器仍可失败。

**挂起**：pre PENDING 和 post MORE 分别由 `FltCompletePendedPreOperation`、`FltCompletePendedPostOperation` 交还。只收本轮首答。回调退出、归还 `CreateCalls` 后，原线程在同锁下确认早答或在锁外等迟答。同址跨轮迟答无法辨认。

**退役**：已有终态且失去普通准入，才等 `CreateStartDone`，调 `DrainCompletionNode` 一次。Dev58 起副本 `Flags=0xC0000`，`STATUS_FLT_POST_OPERATION_CLEANUP / 0`，线程空，无原包或 `Query`。第三参保留，第四参 `1`，不可挂起。Ctx 因状态跳过查名。已进普通 post 不补发；不在下层完成前主动排空。

### 为何 post-CREATE 能先于句柄查名

[CtxPreCreate](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L39-L143) 返回 WITH_CALLBACK。post 见 `NT_SUCCESS` 才用 `NORMALIZED | QUERY_DEFAULT` 查名，此时未置 `FO_HANDLE_CREATED`。

`CreateOwner.c:2135–2317` 只认真实下层 `STATUS_SUCCESS` 且全宽 `Information` 为 `FILE_OPENED` 或 `FILE_CREATED`。核原线程、进程、实例、IRP、IOPB、双 IOSB、FO、文件与打开控制块（FCB/CCB）、挂载和取消。仅最内层未答的普通 post 可借，查名须原 CBD，禁止重借。可无柄 Get/Set FILE、STREAM、STREAMHANDLE，不开放按目标 Delete 或 Unsafe 查名。柄表依赖新导出 `FsRtlRosGetFatHandleListForCreate`。

同层暂改计数后恢复可再验；下一普通 post 开始时已接纳的结果若偏离原值，`:2372` 清 `OpenedForNames`，改回也无效。

**历史误拒**：115 至 Dev56 普通 CREATE 为 `0x1 → 0x80001`。Dev57 据 Windows 和 FAT16 记录补 `SYSTEM_BUFFER`，无 EA 也为 `0x9 → 0x80009`，IRP 标志仍为 `0x884`。Dev63 共用 CBD 后，下层 post 留 Dirty，上层可见 `0x80080009`，精确比较误拒查名和三类借用。Dev64 仅在比较时屏蔽 bit 31（现 `:2183`）。

### 规范名和缓冲区

115 `Misc.c` 的普通、Unsafe、目的名查询返 `STATUS_NOT_IMPLEMENTED`，Release 为空，Parse 只拆已有记录。开发版仍无目的名查询。

* `Misc.c:239–364` 只收 NORMALIZED 配 DEFAULT、CACHE_ONLY、FILESYSTEM_ONLY 或 ALWAYS_ALLOW_CACHE_LOOKUP，可加 DO_NOT_CACHE。无缓存，合格 CACHE_ONLY 报未命中；拒绝 CLEANUP、CLOSE 和排空副本。
* 稳定带柄打开走 `IoQueryFileInformation` 全栈。无柄 post 在原线程另建 IRP，排除会跳过的查询回调和名称提供者后直发 FastFAT。只查类 48，不走 `@218` 或类 9。115 的类 48 限于 Vista，类 9 可返回短名；开发版 SP1 调 `FatQueryNameInfo(..., TRUE, ...)`（`fileinfo.c:558–563`）。
* `InstanceContext.c:1805–2058` 先给 512 B，头 4 B 报卷内名全长 N。仅溢出且恰填满、N 偶数且大于 508、前缀和总长合法才按 `4+N` 重试一次；再溢出返 `STATUS_RETRY`。成功须实收 `4+N` 和绝对卷内名，拼卷设备名、复验后交独立分页对象，至多 65534 B，无尾零保证。取得和增引（`@221`）各配一次 Release。

`FltCheckAndGrowNameControl @222` 在 ON/OFF 均有。只为管理器登记的独占活对象扩容。另留 2 B，容量 254 B 时请求 252 不动、254 扩至 1024。失败保留原缓冲；请求 `0xffff` 报 `STATUS_NAME_TOO_LONG`，外部对象需扩容报参数错。尚未接入 `GenerateFileName`。

## 查到名字后，谁拥有哪一份状态

[CtxPostCreate](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L175-L401) 先查找或创建 STREAM，锁内增 CreateCount、写名；再替换本 FO 的 STREAMHANDLE 并写名；最后以 `Name.Length - Stream.Length` 查找或创建 FILE，未调 Parse。退出逐项还引用，辅助失败不改 I/O 结果。

| 上下文 | 查找键和存储位置（`InstanceContext.c`） | 自动解除关联的边界 |
| --- | --- | --- |
| VOLUME | 过滤器 + 卷，节点挂两侧链表；Ctx 未登记 | 任一侧退役时摘走，锁外还引用 |
| INSTANCE | 实例的单槽，`InstanceContextLock` 保护 | 实例最终释放；[TeardownComplete](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/CtxInit.c#L1030-L1059) 仍要 Get/Release |
| STREAM | 实例地址作 OwnerId，挂在 V0 FCB/DCB 的 FsRtl 流表 | 文件系统拆流或实例清退，同流不同 FO 共享 |
| FILE | 115 无存储；开发版在单流 FastFAT 同一张表用 `&Instance->DiskStreamLinks` 作不同 OwnerId | 随流或实例清退；不随单次关闭消失 |
| STREAMHANDLE | 实例 + FO，内核私有 FO 上下文容器（FOCX）内的表 | 本 FO 的 CLOSE 或实例清退；复制句柄仍是同一 FO |

**支持查询不建槽**。`FltSupportsStreamContexts @158`、`FltSupportsStreamHandleContexts @162` 同查 `Flags2 & 0x02`（Windows `#259/#260`），分页文件清此位。`FltSupportsFileContexts` 查 V1 及以上原生指针；Ex（`@258`，`0x600+`）有合格实例才可能回退 V0 模拟。FILE 的 Get/Set/Delete 为 `@111/240/220`。

* `FltAllocateContext @96` 给客户一份引用。开发版 ON 拒绝超过 65535 B 的请求；普通非分页定长载荷清零，不能推及 Ctx 三个分页类型。
* [FILE][filekeep]、[STREAM][streamkeep] 的 Get 命中增引，仅未找到且允许创建才分配。KEEP 成功另加槽引用，竞争输家释放新值、接用取回的旧值。[柄槽 REPLACE][replace] 转交旧槽引用，不接收则锁外释放。
* 115 的 `Used` 阻止重装。开发版仍链接时报 `STATUS_FLT_CONTEXT_ALREADY_LINKED`；解绑不消费客户引用，持引用可重装到同一过滤器的合格槽。旧链接只还自己的引用。
* 末次释放触发 [Ctx 清理][cleanup]，可转工作项。分页对象须在至多 APC_LEVEL 释放。[文件名分配失败分支](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/context.c#L270-L279) 仍可返回 `STATUS_SUCCESS`，须核实际内容。

## 同目录改名：同步 post 的结果从哪里来

[CtxPreSetInfo](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L649-L739) 只为 Rename/RenameEx 直接返回 `FLT_PREOP_SYNCHRONIZE`，要求原线程、至多 APC_LEVEL 的 post，不写完成上下文。FastFAT `FatSetRenameInfo` 可等 oplock，重建名称时丢弃 FCB 的 `FullFileName`。同名成功也可能没改名，须查完成后的名字。

**生产 SET 仍透传**。115 `IopTryNativeReadSet` 只接普通 READ、SET Basic（40 B）和 EOF（8 B）；开发版增同目录单叶 `FileRenameInformation`（类 10），不含 Ex。

1. `NtSetInformationFile` 要求句柄有 `DELETE`，共享删除只解决共享冲突。`nativefatreadset.h:39–69` 核捕获的 1–255 个 WCHAR，无父目标、根句柄、斜杠、冒号、NUL、`.` 或 `..`，替换标志合法且一致。
2. I/O 管理器（IOP）持同步 FO 锁和引用，核原线程、顶槽、VPB 和直连，推进一层，调 `FromProducer(Frame, Irp, File, Lower, SourceMajor)`（`iofunc.c:28–145,3507–3515`）。交接后不重发。
3. 就绪 SET 经 `Interface.c:343–352 → ReadSetCompletion.c:366–372` 调 `FltpForwardReadSet(Lower, Irp, NULL)`，跳过当前栈位下传一次，无完成钩。后三参仅在转发或完成前有效。生产约定仅允许合格 CLEANUP/CLOSE 本地完成（`nativefatreadset.h:8–17`）。

**以下为私有路径，假定已有合格订阅**。限当次五参、原进程用户线程原栈持 IOP 锁、已建柄同步缓存文件、PASSIVE、APC 可用、无顶层 IRP。排除附着、重入、换卷、并发编辑和取消竞争。首个 pre 前备好固定独占的全零非分页 `Run`、专用 System 线程和独立答复者。须保活打开、缓冲、替换目标、设备连接和代码至最后使用或实际退栈。

### 同步承诺前，一次能处理哪一层

**Dev74** 用 `FltpRunSetRenamePre` 串起两段 pre（`CreateOwner.c:1953–2072`）。`FltpBuildSetLayers` 只执行一次，由高到低选层，持帧 `DiskCreateOwners`、各层 `SetOwners` 和线程、进程引用。`STATUS_NOT_FOUND` 只说明未选到可用层；成功仍须 `Rename.Top` 有效。

* **承诺前**：Dev66 的 `FltpRunFirstSetPre` 一次尝试一层（`:1820–1914`）。拒入只推进尝试游标 `First.Next`，Prepare 才更新 `NextPre`。仅 post 行记 NULL。pre 开窗、遮住外层名称作用域，退出先弹栈，成功才还 `SetCalls`。WITH 留普通 post，NO 放行。仅 `STATUS_SUCCESS`、Ready/Skipped 且还有层才继续。
* **承诺成立**：须有 post，`FltpFinishSetPre` 已接受直接 SYNCHRONIZE，首段精确成功、Closed、游标推进一层，未撤销、未回卷。标 Dirty 时可能已欠同步 post 却停在 Changed，不能只看 `Promised`。末层才承诺也要验下一段入口。
* **承诺后**：Dev73 的 `FltpRunSyncLowerSetPre`（`DiskLifecycle.c:2248–2389`）由原线程逐层继续。下层 PENDING 不移交原包，原线程等 `FltCompletePendedPreOperation` 的首答。即使早答，也须先退出回调、还调用保护、登记等待，锁外等 `STATUS_WAIT_0`，重取同锁闭窗（Join）后才读答。交还不能补作同步承诺。

**承诺前先挂起**则换执行者。早答也须撤销同步发送、清 `Top`，`FltpCommitPendingSet` 移交唯一 IRP 和 Lower、标挂，再发布一次。原方立即返 `STATUS_PENDING`，不得再碰 Run、包、CBD 或缓冲。`FltpJoinFirstSetPre` 只结束本层，答 WITH 仍欠普通 post，不能回同步路径。

**Dev77** 提供专用 System 线程和单槽（`ReadSetCompletion.c:389–579`、`ReadSetCompletion.h:230–277`）。管理者 Start 一次，Build 前 Reserve。未发布则原方 Return 一次；`FltpPublishFirstSetPre` 只发消息、唤醒，不等答或内联续办。指定线程 Join 后将记录和状态交 `Continue`，失败也要交接。后继负责余层、取消、post、完成及退役，返回后退槽。`FltpRunFirstSetPhase` 自带预留和首段，不可重复 Build。

线程不自动启动，尚缺完整后继。Stop 遇占槽由最后归还者唤醒，等线程退出才关柄、撤驱动引用，不能重启。缺答、回交依赖等待线程，或 TeardownStart 早于挂起登记且无人另答，均可无限等待。Stop 成功也不能证明其他调用已退栈。

### 改参、下发和查名的限制

**发送条件**（`DiskLifecycle.c:1590–1614,1771–1835,2004–2154,2366–2432`）：

* 共用 CBD，初值 `0x9`，post 加 `0x80000`。各层浅存 IOPB、关联对象和上下文；`InfoBuffer` 指原系统缓冲。另存结构头到原名末尾的字节。逐轮记 Dirty、IOPB 和字节变化，再清 pre Dirty。管理器不替客户引用新目标。挂起须先保证参数不变；改动可能到 Join 才发现，改回可能漏检。
* 下层推进后 **Complete 优先于 Changed**，两者直接停，不回循环开头复验。其余在循环开头核原包、输入 IOSB 和视图。挂起答 NO/WITH 可继续遍历，却永久撤销发送；到底时有这类 Join，或尾层跳过使 `NextPre` 未到层数，均为 Restricted。只跳过中间层仍可能 Exhausted。
* 仅 Exhausted 再过末验才得 `STATUS_SUCCESS + SetDriveSendReady`，允许尝试发送一次。仅 WITH 或全跳过均不够。`FltpDriveSetRename` 自带发送，不能与下述入口串用。

**Dev76** 的 `FltpRunSetRename` 先调 pre，只有上述组合才接 **Dev75** 的 `FltpSendAndRunSetRenamePosts`（`DiskLifecycle.c:2819–2896,2696–2716`）。假设有两个合格 Ctx 实例（默认 INF 仅一个），顺序为 **高 pre → 低 pre → 一次 SET → 低 post → 高 post → 一次 Resume**。

1. `FltpSendSetRename` 持 IOP 锁，在管理锁、临界区和 `SetCalls` 外核打开、栈、参数、取消和 `0x2000` 余栈，仍可拒发。`FltpSendSynchronousSet` 装完成例程后下发，由该例程置事件、截住 IRP。中断可尝试取消，内联也等 `STATUS_WAIT_0` 才读 IOSB 和 `CancelledAtJoin`（`ReadSetCompletion.c:52–109`）。已发后 post 禁读原包 Cancel，包括 `FltIsIoCanceled`。
2. 下层失败也回卷。`FltpBeginSetPosts` 导入结果一次，沿递减的 `NextPost` 恢复入参，传本层上下文、第四参 `0`。WITH、仅 post 用 `SetCalls`；**同步 post 另取临时 `SetOwners`**，允许嵌套查询和资源等待，解决原 `SetCalls` 限制。先弹作用域、还临时保护，再判 FINISHED 或 MORE；后者须由 `FltCompletePendedPostOperation` 交还，早答也要 Join。验身份、Finish 成功才弹一层（`DiskLifecycle.c:2468–2505,2530–2693`）。
3. post 写 PENDING、−1 或 `STATUS_REPARSE` 则整对 IOSB 回滚；合法结果连全宽 `Information` 上传。改结果不需 Dirty，post 间保留该位。全部归还后，`FltpResumeSetRename`（`DiskLifecycle.c:2719–2737`）转调 `FltpResumeSynchronousSet`（`ReadSetCompletion.c:112–132`）。后者写终态、清顶槽 `SL_PENDING_RETURNED`，调一次 `IoCompleteRequest` 续卷。返回后再试释放层组。

**取新名**：仅直接同步层、非警醒、下层精确成功且未采到取消，才可能在最内层未答窗口用原 CBD 查名。`FltpCheckSetRenameResult` 核打开、原字节、视图和完整 IOSB。发现失配或已发路径 post 挂起即撤销资格，改回无效。`Misc.c:263–266 → InstanceContext.c:1687–1727,2108–2184` 拒递归，匹配后不回普通查询重锁 FO。仅 DEFAULT 且不跳过查询回调或名称提供者，才可另发类 48。

[Ctx 的 post][setpost] 见 `NT_SUCCESS` 才取 INSTANCE、查规范名、更新已有 STREAM、替换本 FO 的 STREAMHANDLE 并写名，最后只取已有 FILE。分配失败可留下空流名或无名的新柄槽，前几步不回滚（`operations.c:757–1078`、`context.c:558–575,653–749`）。

### 低层拒绝改名

**Dev79** 在私有入口处理[同步拒绝](WindowsIo.md#同步改名在本帧完成)。高层 H 直接承诺同步，低层 L 填 `STATUS_ACCESS_DENIED / 0`，直接 COMPLETE 或先 PENDING 再交还 `COMPLETE, NULL`。原线程走 **H.pre → L.pre →（必要时等答）→ H.post → 本帧完成**。L 无 post，以下各层不进 pre；此前应收 post 的各层逆序交还。

* **入场**：`STATUS_NOT_SUPPORTED + SetDriveComplete` 只是内部停点。`DiskLifecycle.c:2318–2322,2766–2815,2840–2851` 核拒绝层在承诺之后，修正前的 `CompleteStatus` 为合法 `NT_ERROR` 且等于 CBD 当前状态，补验原包、视图、取消和输入 IOSB。Join 禁发仍可拒绝。pre 标脏、参数变化、成功、警告均不合格。PENDING、−1 或 `STATUS_REPARSE` 修成的 `STATUS_INVALID_PARAMETER / 0` 不算真实拒绝。
* **回卷**：从 CBD 当前结果开始，免调 Begin。各 post 仍整对传递或回滚 IOSB，只遮蔽名称作用域。未改错误时 Ctx 只清理；即使中途改成成功也没有真实改名，普通查名仍受 Busy 限制。全部归还、复验通过才调 `FltpCompleteUnpendedSet`（`ReadSetCompletion.c:145–162`）。原 SET **零下发、零 Resume、本帧一次完成**。
* **写回**：只在最终 `NT_ERROR` 且 IRP 带 `IRP_INPUT_OPERATION`（`0x40`） 时清计数。本包 `0x830` 不含该位，保留全宽。按约返回时因 `IRP_DEFER_IO_COMPLETION` 且未标挂，`NtSetInformationFile` 再调一次 `IopCompleteRequest` 收尾。原生同步调用且用户区稳定可写时，最终错误原样返回，用户 IOSB 不更新，FO 完成事件仍清；成功、信息或警告写回两项并置事件（`iofunc.c:3595–3629`、`irp.c:377–389,432–436,515–575,1572–1586`）。

**先看 `State`，再看 `Status`**（`SetSnapshot.h:436–471`）。结果放在 Run 外。仅表中前三态可交回派发状态；其余留在原栈，禁重试、透传、跳过 post 或提前释放。

| `SetJoin…` | 原方还负责什么 |
|---|---|
| `Published` | 首挂起已发布，只返 PENDING，不再碰 Run 或原包。 |
| `Released` | 已恢复或本地完成，层组已释放，原样返回终态。 |
| `Retained` | 原包已交出，层组释放失败，保留层组，仍返回终态。 |
| `Unsent` / `LocalStopped` | 未发或本地回卷中断。保留原包和实际未完工作。 |
| `Held` / `Conflict` | 前者已发仍持有，后者无法判定发送或交还；须保留现场。 |

尚缺取消仲裁、拒入后的排空和统一故障恢复。完成事件不保证回交者已退栈；没有独立进展就可能一直持有原包和保护。

## 清理和关闭：句柄、文件对象和流何时结束

[CtxPreCleanup 和 CtxPreClose](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L405-L645) 只取已有 STREAM，锁内增加 CleanupCount、CloseCount，释放引用并返回 NO_CALLBACK。

1. **末柄**：115 由 `IopCloseFile` 发 CLEANUP。开发版（Native ON、内核 SP4）中，对象管理器核实 `ExDestroyHandle` 成功、递减前进程和系统句柄数均为 1、对象类型和关闭过程匹配后，直接把非零的 `HandleEntryDestroyed` 传给 `IopCloseFileWithSource`（`ntoskrnl/ob/obhandle.c:650–661`）。包装函数 `IopCloseFile` 传 `FALSE`。建柄回滚、删除补送或仅见 `FO_HANDLE_CREATED` 均不足。持 FO 锁交接，无需柄槽；仅加锁返回 `STATUS_SUCCESS` 才配对解锁。
2. **末引用**：`IopDeleteFile` 扣 VPB 引用后发 CLOSE。115 下层完成后清 FO 表，开发版可提前摘槽，容器留到完成后。
3. **拆流**：FastFAT 可延迟关闭。`FatDeleteFcb` 才调 `FsRtlTeardownPerStreamContexts`（`strucsup.c:2055`），余下 STREAM 和模拟 FILE 脱链，载荷等末引用释放。

**原 CLOSE 的依据**：`fsrtl/filtrctx.c` 无柄 post 首次发布 FOCX 时记 OPENED/CREATED（1/2），解析成功记 Parsed（4），三次输出写完记 OutputsWritten（8），真实末柄记 LastEntry（16）。后两者可乱序，晚建表不能补记。扣 VPB 引用前核指针计数为零、标志 `0x1D/0x1E`、表非空、已清理和当前挂载，扣后复验直连及栈深，不重引 FO 或改投新卷。

**结束 pre**：根序列 Dev55 起，`Interface.c:296–342` 至多 APC_LEVEL 接收，仅 PASSIVE 尝试快照。先拒未知位，再跳过 `SKIP_NON_DASD_IO`。其余只准 pre，带 post 或同类上下文有多个尺寸则拒整批（`DiskLifecycle.c:149–154,3066–3090`）。共享 CBD `Flags=1`，保留原线程、模式、IOSB 和栈标志，参数清零。PENDING 等独立首答，不能凭取消抢回。

有无快照，CLOSE 都在 pre 和交还结束后尝试摘本 FO 各实例的柄槽，锁外排 `ReturnWork`。还快照后只转发或本地完成一次。仅 COMPLETE、空上下文、`STATUS_SUCCESS / 0` 可截停，跳过 FastFAT 后的清理与回收仍须另证。

**Dev61** 起，真实末柄 pre-CLEANUP 或删除 pre-CLOSE 中，原线程最内层未答窗口可对本层实例、原 FO 调 `FltGetStreamContext`。前后验流头、FCB/CCB、挂载和窗口，命中另得引用。删除期不循已扣引用的 VPB 找卷。挂起等待无借用，不授予 Set、Delete 或查名。

**Dev70** 把 `@158/@162` 接到同一窗口（`InstanceContext.c:832–851,2540–2602,2904–2907`）。命中原 FO 后只走专路。PASSIVE、特殊 APC 可用、无顶层 IRP 时只试一次独占 `FilterListLock`；验当前层、打开、清理位和窗口，在自旋锁外读一次 `Flags2 & 0x02` 后复验。锁忙或失配返 FALSE，不回退、不发包。结果仅为布尔值。须排除未登记重入。Ctx 实际调 Get，未直接调支持查询。

## 实例拆卸时，哪些请求仍能继续

手动控制请求和内核调用都走 `FltDetachVolume`。无 `InstanceQueryTeardown` 返 `STATUS_FLT_DO_NOT_DETACH`。询问借 Base，锁外通知，获准且成功摘链才拆。转工作线程也等事件。[Windows 宿主](WindowsIo.md) 的内核入口不等工作项完成。

标删、摘链后停止准入。Dev56 在 TeardownStart 前等调用，可挡住同批其他 Start。Dev62 起活动实例按下列次序退役（`DiskLifecycle.c:312–397,831–850,1466–1481`）：

1. 等 Base，调可选 TeardownStart，置 `CreateStartDone`。已准入回调可能尚未进入客户。被动实例仍在 Start 前等 Calls。
2. 同批先发完 Start，撤卷另等 `Edge->DiskCreateOwners`，批间无全局顺序。
3. 等 `CreateCalls`、`SetCalls`、`CreateOwners`、`SetOwners`，再通知 TeardownComplete。仅有 SET 行才等 SET 保护。再等通用工作、还所有者引用。

115 被动路径在 Start 前清流和柄。开发版合格活动实例在 Complete 后仍可有引用；末引用才清剩余关联和父对象引用。注销等保护归零才释放操作表。快照不能阻止撤边或重挂。

## 已有文件或目录上的六参查询

`FltQueryInformationFile @218 / #201`、`FltQueryVolumeInformationFile @216 / #205` 均收实例、已有 FO、缓冲、长度、类别和可选 `PULONG LengthReturned`。普通文件或目录也可查卷。[三参打开卷](#三参打开卷)取得的专用 FO 另有限制。

普通打开按字节计。六参至少给最小长度，过长截到结构大小或上限；[自有 CBD](#客户持有的同步查询) 的缓冲必须直接满足表内长度和对齐。次码为直发私有码，IOPB 次码仍为 0。

| 主码 / 类（十进制） | 记录 | 长度 / 对齐 | 次码 | 来源及正常内容 |
|---|---|---|---|---|
| `0x05` / 5 | `FileStandardInformation` | 24 / 8 | D0 | 115；分配量、EOF、链接数、删除和目录位 |
| `0x05` / 6 | `FileInternalInformation` | 8 / 8 | E0 | 开发版；依父目录布局，不能当永久标识 |
| `0x05` / 7 | `FileEaInformation` | 4 / 4 | B0 | 开发版；EA 大小为零，未启用 QUERY_EA |
| `0x05` / 14 | `FilePositionInformation` | 8 / 8 | F0 | 开发版；本 FO 的 `CurrentByteOffset` |
| `0x0A` / 3 | `FileFsSizeInformation` | 24 / 8 | A0 | 115；总簇、空闲簇和分配单元参数 |
| `0x0A` / 4 | `FileFsDeviceInformation` | 8 / 4 | A0 | 115；磁盘类型和目标设备特征 |
| `0x0A` / 7 | `FileFsFullSizeInformation` | 32 / 8 | A0 | 115；调用者可用量与实际可用量相同 |
| `0x0A` / 1 | `FileFsVolumeInformation` | 24–40 / 8 | A0 | Dev67；序号、完整卷标长度和卷标前缀 |
| `0x0A` / 5 | `FileFsAttributeInformation` | 16–22 / 4 | A0 | Dev67；属性、最大分量、实拷名称长度和前缀 |

字段见 `fileinfo.c:1239–1505`、`volinfo.c:623–989`。`FltIsDirectory @171` 查文件类 5，合格的分页文件和卷可免查。`@224` 的卷 FO 带内联扩展，`@171` 在 `InstanceContext.c:1021` 即拒绝。六参 OFF 或类不支持返 `STATUS_NOT_SUPPORTED`。ON 须 PASSIVE、特殊 APC 可用、无顶层 IRP。普通打开须已建柄、缓冲同步非警醒、非分页且未清理，排除私有根、卷和扩展 FO。过短返 `STATUS_INFO_LENGTH_MISMATCH`，忙返 `STATUS_DEVICE_BUSY`（`InstanceContext.c:1194–1238,1460–1591`）。

**115**（`InstanceContext.c:929–1101`）用对齐私有缓冲走 `IoQueryFileInformation` 或 `IoQueryVolumeInformation` 全栈。只复制精确成功、等长且复验通过的结果。预检失败或资源不足且计数仍为 `MAXULONG` 时输出不动，后者与同值完成有歧义。

### 开发版怎样定向下发

**Dev71** 让 IRP 随 CBD 保留至 Free。六参经 `QueryGeneratedInformation` 各配新 CBD 和清零的非分页暂存区，不下传客户地址。填参后调 `FltpPerformGeneratedQuery`，终验及输出后 Free。Dev78 也用下述步骤（`CreateOwner.c:536–801`）：

1. 首快照后按 Lower 栈深 d 分配 IRP。旧包只收逻辑深度 d 或预留 d+1，核类型、尺寸、游标、取消例程和线程链，拒绝不换包。再由发起线程 `IoReuseIrp` 刷新 APC 环境。
2. 填原 FO、KernelMode、系统缓冲和下一槽；复验目标、余栈至少 `0x2000` 及未分离，锁外直发。完成例程最后置事件，再返 `STATUS_MORE_PROCESSING_REQUIRED`。已提交后即使内联、派发报错或异常展开也等真正完成。
3. 汇合才取完整下层 IOSB，加 POST，清顶槽、`SystemBuffer` 和 IRP 线程指针。未发失败记原错和零计数。须派发退出、下层恰完成一次。等到事件只表示收回，不能证明代码已退栈。

`nativefat.h:22–50`、`fatdata.c:343–373,701–744` 核类长、原包、上下文、栈及完成条件。匹配时按原错、零计数完成，避免等待被阻塞的硬错误 APC。post 查名另用类 48、次码 `C0`。次码不能证明来源。

### 查询卷标和文件系统名

Dev67 给 `@216` 增加两个变长类。设 N 为实际下发长度。`STATUS_BUFFER_OVERFLOW` 可交付前缀，允许奇数截断，无 NUL 保证。

* **卷标 1**（`volinfo.c:623–666`）：先清 24 B，偏移 18 起放名称。`VolumeLabelLength` 报完整偶数 L，至多 22，实收 `18 + min(L, N−18)`。核创建时间、`SupportsObjects`、字节 17 为零。
* **文件系统名 5**（`:851–923`）：偏移 12 起放名称。`FileSystemNameLength` 报实拷 K，实收 `12+K`。核属性 `0x6` 或 `0x80006`、最大分量 12 或 255、UTF-16LE `FAT32` 的前 K 字节。成功 K 为 6 或 10，溢出须填满且 K 小于 10。

| 复验输入 | 预期状态 | `Information` / 名称长度字段 |
|---|---|---|
| 空卷标，给 24 B | 成功 | 18 / 0 |
| 8 B 卷标，给 25 B | 溢出，交付 7 B 卷标 | 25 / 8 |
| FAT，给 18 B | 成功 | 18 / 6 |
| FAT32，给 18 B | 溢出，同样只见 `FAT` | 18 / 6 |
| FAT32，给 22 B 或更多 | 成功 | 22 / 10 |

**六参交付**（`InstanceContext.c:1284–1443`）：未提交失败不写输出。已完成先核全宽计数。定长只认精确成功且等长，变长只验成功或溢出。畸形成功、畸形变长溢出和其他非负完成转错长；其余警告、错误原样返回，不复制。合格再验打开和绑定，通过才复制 `Information` 字节并恢复原状态，尾部不动。

最后按需写原计数低 32 位，终验失败也可有计数。例如 AMD64 注入 `STATUS_SUCCESS / 0x100000018`，定长 24 B 会报错长、不复制，计数却为 24。异常无回滚。

### 生成查询与拆卸怎样交接

Dev64 的生成查询持 Base，可挡住 TeardownStart。Dev65 起按操作表选保护（`Volume.c:873–928`）：被动借 Base，Start 前等齐；非空且首项非 END 借 `CreateOwners`，Start 可先到，Complete 前等齐。活动路径仍受注册限制。类 48 和手动裁决另走原路径。

共享锁内取实例保护、`Edge->DiskCreateOwners`、Lower 引用。下方不得有应收查询的回调。发送前核原保护地址、连接、Lower、栈深和挂载，六参交付前再验，失败不改投。逆序归还所得项。客户保活实例、打开、线程、缓冲和代码至最后使用或退栈。直发不取 FO 锁，Busy 只采样；排除清理、并行使用和重复柄改位。Start 持锁等需要该锁的工作者仍会死锁。

### 客户持有的同步查询

**Dev78** 增加 `VOID FLTAPI FltPerformSynchronousIo(PFLT_CALLBACK_DATA)`（`@226`，[Windows 同步查询](WindowsIo.md#客户持有的同步查询) `#189`）。`CreateOwner.c:288–461,812–930` 只接受上表九类查询，限普通文件或目录且无下层查询回调。排除卷 FO、管道、邮槽、远程来源及已清理打开。首快照后还核 FastFAT 打开、流头支持位和 Busy。

1. SP1 用 `FltAllocateCallbackData @209`；保活实例、原 FO、实际打开和绑定至 Free。`FltAllocateCallbackDataEx @217` 仅 `0x600+` 导出，头从 Win7 声明；Ex(1) 按帧深预留 IRP。
2. 只填内嵌 IOPB 主码及 `QueryFileInformation` 的 `Length/FileInformationClass/InfoBuffer` 或 `QueryVolumeInformation` 的 `Length/FsInformationClass/VolumeBuffer`。双 Target、次码、标志、Reserved、TagData 留空或零。长度过大也报错长。以独立、足长、驻留、对齐、可写的内核缓冲直接作 `SystemBuffer`，须自行保证映射和寿命。
3. PASSIVE、特殊 APC 可用、无顶层 IRP 时调 `@226`。Perform、Reuse、Free 从 64 桶中摘取真实分配记录，锁外独占；无记录不写。每轮至多一次，本地拒绝也耗用；未启用时首调报不支持，未复位重发报 `STATUS_INVALID_DEVICE_STATE / 0`。客户须串行至实际返回，不跨代用旧址。
4. 实发至汇合，CBD `Flags` 经 `0x10001 → 0x10009 → 0x90009`，从同一 `Data->IoStatus` 取状态和全宽计数。无六参的隔离、缩窄或终验；失败也可能改缓冲，须自核状态、范围和字段。空卷标报 18 B 却清 24 B。退 Lower、Edge 和实例保护后才放回桶。
5. 先结束全部观察。`FltReuseCallbackData @210` 原址复位 IRP，清 CBD、IOPB、旧观察，恢复指针、KernelMode、`0x10001`，保留私存实例和 FO。有包仍可观察，未绑定 Cancel。`FltFreeCallbackData @211` 一次释放所持包和分配记录，客户另管输出。分配、复用至多 APC，释放至多 DISPATCH（`:469–531`）。

**两轮例**：同一普通文件查文件类 5，读完 Reuse，重填卷类 3，读完 Free。正常成功各得 `STATUS_SUCCESS / 24`，可共用一个 IRP，每轮独立核绑定、借还保护。

**观察权限**（`CreateOwner.c:161–257,359–390,664–795,1072–1105`）：`ReplyKind=4` 无回复权。先持线程再写 `Thread`，分配 IRP 失败仍可有线程。进程、PID 取发起时的附着快照，会话沿线程所属进程；最后拒发退进程、清同步值。汇合后保留进程、线程和 FO 同步位，才绑定 Cancel。复用或释放先解绑，再退进程、线程。AMD64 有此 KernelMode 包时位数查询为 FALSE，无包看观察者；i386 为 TRUE。

## 三参打开卷

Dev68 增加 `FltOpenVolume(Instance, VolumeHandle, VolumeFileObject)`（`@224 / #177`）。OFF 通过基础检查后返不支持。当前公开路径限已发布的被动实例，下方各层也须被动（`Object.c:573–696`、`Volume.c:1005–1159`、`VolumeName.c:113–139`）。

1. 先清可用输出。柄槽必填，FO 槽可选，须独立可写。PASSIVE、APC 可用，排除顶层 IRP、待验证设备和同过滤器重入，余栈至少 `0x2000`。卷 `Flags & 1` 非零返参数错。另持 Base、Edge、存储栈顶和 Lower。
2. 用 `\Device\HarddiskVolume` 加十进制卷号，向 `IoCreateFileSpecifyDeviceObjectHint` 提示真实 FastFAT 卷设备。访问 `0x100180`、共享 `7`、`FILE_OPEN`、选项 `0x20`。属性 `0x640` 比 Windows 的 `0x240` 多强制访问检查。空剩余名经 `FatOpenVolume` 建 `UserVolumeOpen`。
3. 核内核柄、精确授权、创建和 IOSB 双成功、`FILE_OPENED`、卷 FO 和原挂载才交付。失败退引用、关私柄；只取柄时内部还临时 FO。保护不随柄转交。客户关柄一次，若取 FO 再 `ObDereferenceObject` 一次。

内联扩展使内核提前结束共享记账。本次权限子集无读写删占用，首开须有合法空表。复核无法冻结重挂，预检后遇 `VPB_LOCKED` 仍有设备计数未配对风险。普通 `FltCreateFile[Ex]` 仍拒卷。

### 用返回的卷对象查询

**Dev72** 接通 `@224 → @216`。Dev68 会拒绝带内联扩展的非缓冲卷 FO。现在调用者须用同一实例、保有原柄和独立 FO 引用，全程空闲，无关闭、清理或换卷。仅 `@216` 有此专路。`FO_VOLUME_OPEN` 先分流，类 1、5 先于短缓冲检查返 `STATUS_NOT_SUPPORTED`；类 3、4、7 查[表中定长](#已有文件或目录上的六参查询)。

`InstanceContext.c:1344–1364,1413–1527`、`Volume.c:835–865,1005–1159`：核卷 FO 标志、内联扩展、相关设备、挂载和设备对。对 VCB/CCB 仅要求 `FsContext` 和 `FsContext2` 均非空（`:1015`）。发起实例及下方均不得有操作、名称提供者或活动节点，开卷成功不保证可查。先取快照，用实际 FO 复验，发送和复制前再验。以原 FO 发 `0x0A/A0`，不重开。每次复验还临时栈顶；清 CBD 和池后按 Lower、保存的栈顶、Edge、Base 归还所得项。

### 另开临时柄的五参查询

**Dev69** 实现 `FltQueryVolumeInformation @225`（[Windows 五参查询](WindowsIo.md#打开卷和查询卷信息) `#204`）。115、Dev68 仅有声明。`Object.c:705–770` 依次收实例、IOSB、缓冲、长度和卷信息类：

1. 先 `FltOpenVolume(Instance, &Handle, NULL)`。开卷或本地检查失败不写输出。开卷成功才验类 1/3/4/5/7、最短长度和输出区间，依次可能报 `STATUS_INVALID_INFO_CLASS`、`STATUS_INFO_LENGTH_MISMATCH`、`STATUS_INVALID_PARAMETER`。IOSB 自然对齐、数据 4 B 对齐，均为独立可写内核区，不得回绕或重叠。
2. 通过才用原指针、原长度调一次 `ZwQueryVolumeInformationFile`。开卷后即使本地拒绝也在 `finally` 中 `ZwClose` 一次，保留查询状态。实例和挂载须全程有效。
3. 类 4 由 IOP 取分区设备特征，已挂载加 `FILE_DEVICE_IS_MOUNTED`，不发查询 IRP；六参由 FastFAT 取 VCB 目标设备特征，未必相同（`iofunc.c:4339–4387`、`volinfo.c:778–800`）。其余经卷柄走 FastFAT。先看返回值：溢出可交付前缀，`STATUS_VERIFY_REQUIRED` 到完成点仅写 IOSB；本同步分支遇 `NT_ERROR` 不复制，也不回写 IOSB。

## 普通文件刷新

115、Dev79 都只声明、未导出 `FltFlushBuffers`。`@226` 仅认查询，不能执行 [普通刷新](WindowsIo.md#普通文件刷新) 的主码 `0x09`、次码 `0`、无查询缓冲请求。仍缺普通文件身份、授权、FO 串行化、防清理、下层回调和硬错误原样完成的保证。

FastFAT `flush.c:266–366,452–523,1067–1097,1316–1345` 验 FCB，写回缓存、更新目录项和父目录，按需刷新 FAT，再向目标设备发同一 IRP。设备成功或报 `STATUS_INVALID_DEVICE_REQUEST` 则恢复文件系统状态，其余失败保留下层结果。仅调 `CcFlushCache` 覆盖不了全程，成功也不证明设备已持久化。

## 跨组件兼容性

**按名导入**。Windows `#177/204/205/189` 对应项目 `@224/225/216/226`，i386 参数为 12/20/24/4 B。项目 `@177/204/205` 已分配给其他接口。`#218` 对应 `@23 FltReleaseFileNameInformation`，`#34` 对应 `@222`。

**取消**：Dev59 起 `FltIsIoCanceled @223 / #165` 只在有权读取绑定的 Cancel 字节时查当前值，不发起取消。CREATE 排空副本及闲置生成 CBD 均返 FALSE。SET 的 `CancelledAtJoin` 只是汇合样本。

**私有布局**（i386 / AMD64）：Dev56 到 Dev64 的 ON `SET_REPLY` 虽仍为 92 / 168 B，锁偏移已变。SET 层组含头上限 64 KiB，可容 809 / 475 层，快照另计。Dev79 增加 `CompleteStatus`，`FLTP_SET_PRE_RUN` 为 120 / 216 B，整份 `FLTP_SET_RENAME_RUN` 为 144 / 264 B。私有头及使用者须同版。

## 如何复验，什么才算通过

**仅限 115**：按[构建说明](../README.md#build-and-check) 在独立检出依次核 verify、Configure、Build、MakeISO。Win32、x64 分开；仅 Configure 接受 `--native-fat`。OFF 须不定义 `FLTMGR_NATIVE_FAT_VOLUME`，定义为 0 仍算 ON。`DLL_EXPORT_VERSION=0x600` 只选导出级。内核、驱动、私有头和导入库不可混装。

115 四版各 125 名、218 槽、93 洞。OEM ISO 已构建并安装到桌面。每架构 `@218` 宿主桩的用例/委托/复制数（OFF `1441/0/0`、ON `2937/2180/722`）取自源码断言，运行不输出统计。

### 开发版证据

Dev79 仅供本机隔离还原、静核与逆撤，未授权重配、编链、运行、发布或分发。基于 `a0d177cac3b2025e0e26ae5dc8742c446800d568` 的 115，限首次 x64 Debug 原生 FAT 配置成功后、首次 Build 前的独立副本。按根说明核三件、内外清单和起始树，保留配置、锁文件、原 Series 和 010。

按 ZIP 根 `series`、`trees.tsv` 从 1 到 79 各放一次，排除 13 件归档和子序列，63 紧接 64。逐件核路径、双侧 LF blob、绝对坐标、上下文、增删和前后树，不符即停。仅从已核连续末态逆撤。交付记录为 LF、CRLF 各正逆 79 件，33 文件、191 段、676 块，末树 `5251ec9213a2b74742f34689805735a0701f676b`。

`fltmgr.spec:202–208` 依次增 `@224/225/226`。Dev68、Dev69、Dev78 的 `0x502` 名数为 122、123、124，`0x600` 为 137、138、139；Dev79 沿用 Dev78，保留旧号，均为静算。原 OEM 固定 Dev68，两次失败已冻结。

**管理器对象证据止于 Dev64**：四组 MSVC `/c` 共 92 次（含 4 个 PCH）均返 0，250 条警告。两组 ON 核过 Dirty 比较。`0x600` 各组有 135/136 个定义，缺 `FltGetRoutineAddress` 生成表。未含内核、FastFAT、链接、装载或客户运行。

### Dev56 首次 x64 Debug OEM 整编为何停下

版本沿用旧记录，未独核。OEM 投影已写 `media.json`；`cmd` 自然退出 `1`，双流为空，无 `built.json`。VS、MSBuild 或编译器是否启动不明，不能把 `1` 当 VS 退出码或归因于源码。停在 Build，未补标记或进入 MakeISO，**原因未定**。合成校准只证明采集方式影响双流可见性、子退出 `23` 可被父进程转为 `1`，不能解释原失败。

### 仍需运行验证

* **查询**：分记五参、六参、自有 CBD 的状态、计数、实际写入和尾部。测短缓冲、奇数、超限、错长、撤卷、复用、重复发送和卷 FO 类别限制。有限模型不能代替实测。
* **原版 Ctx**：115 缺导入名，可能在 `DriverEntry` 前失败。依次核链接、导入、装载、注册和实例发布。[旧客体记录](ImplementationStrategy.md) 和 COFF 均不能代替验证。
* **改名**：排除旁路打开，取新流或记录基线。单开 A 成功改名后 FILE 记 `a.txt`，STREAM 和 A 新柄槽记 `b.txt`。CLOSE 后 CREATE/CLEANUP/CLOSE 增量 `1/1/1`。
* **双开**：同实例同 FCB、不同 FO、共享删除。A 改名后 FILE、B 柄槽记旧名，STREAM、A 新柄槽记新名。等 A 的 CLOSE 完成再关 B，增量依次为 `2/1/1`、`2/2/2`。未改结果的拒绝路径不应更新名字。
* **进展**：测复制句柄、挂起早晚交还、分配失败、拆卸和撤卷竞争。分记发送、post、恢复或本地完成、用户 IOSB、末引用清理及遗留等待。

**来源与署名**：[Windows-driver-samples 的 Ctx][tables]（© Microsoft Corporation）是客户源码依据。ReactOS FltMgr（Ged Murphy）和内核（Alex Ionescu、Gunnar Dalsnes、Eric Kohl、Filip Navara、Pierre Schweitzer、Thomas Weidenmueller 等）保留原 GPL 署名；`fltkernel.h`（Amine Khaldi）、`ntdddisk.h`（Casper S. Hornstrup，w32api）保留公有领域声明。
FastFAT `fileinfo.c`、`fatdata.c` 保留 © 1989–2000 Microsoft Corporation 及 MS-PL 记录；Kundows 新增 MIT 文件 © 2026 Kundows contributors，`CreateOwner.c` 保留对 `Modules/FilterManager/Dispatcher/src/dispatcher.c` 的改编说明。逐文件许可和修改通知见[分层记录](../Development/layers.json)及各快照原说明。
[ReactOS PR #5100](FltLibStatus.md) 已关闭未合并。FltLib 只借用了状态转换和同步完成逻辑，保留 Ged Murphy、Copyright 2023 Ratin Gao、GPL-2.0-or-later 的原记录。

[tables]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/CtxInit.c#L137-L208
[cleanup]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/CtxInit.c#L557-L690
[setpost]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L757-L1078
[filekeep]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/context.c#L89-L209
[streamkeep]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/context.c#L330-L445
[replace]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/context.c#L653-L749
