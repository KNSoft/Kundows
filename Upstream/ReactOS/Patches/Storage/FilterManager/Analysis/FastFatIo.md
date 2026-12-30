# FastFAT 上的 Filter Manager：从一次打开到最后一次关闭

打开 `\d\a.txt`，同目录改名为 `b.txt` 后关闭。按微软 Ctx 源码，若改名、查名和上下文操作都成功，流和本次打开记新名，文件上下文仍记旧名。**原版 Ctx 未运行。**

* **正式线止于 [115](../Development/Reviews/115-FileStandardQuery.md)**（原记录 `8fd0210b`）。缺 `FltGetFileContext`、`FltSetFileContext` 两个导入名。
* **累计 Dev90 仅作隔离静审，未合入。** 已补导出名，私有改名路径已写到分派请求归属，但有[跨编译单元的宏可见性问题](#开发版证据)。Dev65–90 未实编。活动操作表仍被拒，生产 SET 仍透传，私有入口没有生产调用方或实际接手者。

下文开发版行号统一取 Dev90 的 `drivers/filters/fltmgr`、`drivers/filesystems/fastfat`、`ntoskrnl` 和 `sdk/include/reactos/drivers`。沿革中的 Dev 号表示引入时间；旧坐标另标版本。`@` 为项目导出序号，`#` 为 [Windows 序号](WindowsIo.md)。

## 先有卷和实例，才有可选的层

Native FAT 默认 **OFF**：可管理被动过滤器，不发布原生卷。下文原生路径限 ON、同版 MSVC i386 / AMD64、默认有符号 `char`、FltMgr 和 FastFAT 精确 WS03 SP1、配套内核 SP4。只考虑稳定挂载的本地固定非热插拔分区，单帧独占直连。

115 `Interface.c:DriverEntry` 登记文件系统通知，`DiskSource.c` 记控制设备。`NativeVolume.c:ReplayVolume` 只读开根，核存储设备、卷设备和卷参数块（VPB）。`VolumeDetach.c` 直连，`DiskLifecycle.c` 发布卷并提供实例，根流的 FsRtl 上下文通知撤销。入口和允许自动附加的 Start 扫描已挂卷，不保证持续发现或截住触发挂载的首个 CREATE。

Ctx 的[操作和上下文表][tables]为 CREATE、SET 登记 pre/post，为 CLEANUP、CLOSE 只登记 pre，均跳过分页 I/O。四类定长上下文共用清理函数。[DriverEntry](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/CtxInit.c#L273-L291) 先注册再 Start，启动失败则注销。

### 开放注册、启动工作线程和接受操作表是三件事

**Dev81 接入启动**。目标配置下，`DriverEntry` 在重放已挂卷之后、开放普通注册之前尝试创建短期 System 引导线程。加载者持有的资源可能也是线程通知所需的，故不在这里等待。引导线程另起 Dev77 的常驻 System 工作者并等它就绪。引导柄关闭成功置位 1，工作者启动成功置位 2，次序不限。`FltpFirstSetExecutorReady` 要求普通注册已开且启动字为 3；未就绪或失败不挡被动注册，就绪也不预留唯一的请求槽（`Interface.c:1563–1628,1736–1745`、`ReadSetCompletion.c:435–525`）。

**Dev82 捕获操作表**。115 `Filter.c:136–141,327–332` 见首行非 END 就拒绝。开发版先验注册头，NULL 或首行 END 仍按被动处理，只读首主码。活动表不能带名称回调；在目标配置下复用首字节，受保护地补读对齐、稳定的行，暂存在注册栈上（`Filter.c:62–167,192–274,455–474`）。

1. 至多四个互异主码加 END。验已知标志、保留字段和回调；CLEANUP/CLOSE 只收 pre，活动表的 END 其余字段须空。畸形行可先报参数错，例如 CREATE 的两个回调都空。
2. 含 SET 先查执行器就绪。随后 `FltpActiveDispatchReady` 恒为 FALSE，连仅 post 的活动表也过不去。Ctx 的四行即使校验通过，也在捕获上下文和分配过滤器前得到 `STATUS_NOT_SUPPORTED`。
3. 门后的代码才会在处理上下文后，把含 END 的行复制到非分页 `FLT_FILTER` 尾部、计数名和大写键之前。复验操作与上下文表后才指向自有副本，`SetOperation` 指其中的 SET 行。只许上述四类定长上下文；可选到 CLEANUP/CLOSE 时同类尺寸须唯一，无上下文另限含 SET 且不要求唯一的情形。Start/Attach 的内部检查不能绕过注册（`Filter.c:305–369,483–495,543–570`、`DiskLifecycle.c:130–186`）。

**Start 成功可有零实例**。`GetFilterAltitude` 先读 `Parameters\Instances`，仅路径或键名不存在才试 `Instances`。读默认实例和高度后，确认没有第二个子键，且 DWORD `Flags` 只用低两位，才留作磁盘实例配置（`Filter.c:863–911`）。[样例 INF](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/ctx.inf#L53-L132) 只列默认 Ctx，高度 370070，Flags=0。旧 AMD64 Release 四个 COFF 对象涉及 15 个 FltMgr、10 个内核导入名，注册 `0x0203` / 112 B，未证明链接或装载。

[CtxInstanceSetup](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/CtxInit.c#L754-L885) 申请非分页 INSTANCE，先探长再取卷名（`CtxInit.c:775,811`，`FltGetVolumeName @17 / #152`）。KEEP 成功后仍须还分配引用。长度不含 NUL，成功也写非空第三参。115 `Volume.c:821–865` 调 `RtlCopyUnicodeString`，余 1 B 也写一个 WCHAR；Dev90 `Volume.c:1598–1647` 把临时容量向下取偶，避免越界。

## 打开：原线程如何取回一个完成中的 IRP

`iomgr/file.c:IopParseDevice` 构造 CREATE 请求包（IRP），持文件对象（FO）和安全上下文。`Interface.c:FltpCreate` 转 `CreateOwner.c:FltpDispatchOwnedCreate`。`CreateInput` 只收原线程、UserMode、PASSIVE、特殊 APC 可用、无顶层 IRP 的同步非警醒非目录 OPEN/CREATE/OPEN_IF，排除 EA、相对 FO 和已有句柄。

`DiskLifecycle.c:3859–3885,4035–4160` 持共享锁由高到低选层。115 只看首行且要求零标志；开发版查到 CREATE 或 END，非分页打开可选 `SKIP_PAGING_IO`，跳过 `SKIP_NON_DASD_IO`。无订阅则透传。

**以下须先有订阅**（`CreateOwner.c:1077–1361,2536–2678`）。快照持帧 `DiskCreateOwners` 和实例 `CreateOwners`，普通回调另取 `CreateCalls`。列表锁不跨回调、下发或等待。

1. `Descend` 逐层浅拷贝入参，各层共用首槽回调数据（CBD）、参数块（IOPB）和回复锁。pre 标 Dirty 才提交合法的处置、属性、共享和分配大小修改，拒换 FO、实例、安全上下文或改低 24 位选项。决定后清 Dirty。
2. NO_CALLBACK 放行；WITH_CALLBACK 和直接 SYNCHRONIZE 留 post 与完成上下文，仅 post 行用 NULL。pre COMPLETE 只准本地失败。截停或拒绝改参仍逆序通知上层。
3. `SendCreate` 至多发一次。`CaptureLower` 置事件并返 `STATUS_MORE_PROCESSING_REQUIRED`，截住完成。内联或发后取消也等事件再读 I/O 状态块（IOSB）。
4. `RunPosts` 只导入一次终态。post 见本层入参副本和当前 IOSB。改结果无需 Dirty；仅 `NT_SUCCESS` 分类不变、未写 PENDING 且前后均非 `STATUS_REPARSE`、`STATUS_REPARSE_OBJECT` 才接纳，否则整对回滚。post 间保留 Dirty。
5. 原线程写回最终 IOSB，一次 `IoCompleteRequest` 恢复完成，归还快照。顶层不报 pending；解析器仍可失败。

**挂起**：pre PENDING 和 post MORE 分别由 `FltCompletePendedPreOperation`、`FltCompletePendedPostOperation` 交还。只收本轮首答。回调退出、归还 `CreateCalls` 后，原线程在同锁下确认早答或在锁外等迟答。同址跨轮迟答无法辨认。

**退役**：已有终态且失去普通准入，才等 `CreateStartDone`，调 `DrainCompletionNode` 一次。Dev58 起副本 `Flags=0xC0000`，`STATUS_FLT_POST_OPERATION_CLEANUP / 0`，线程空，无原包或 `Query`。第三参保留，第四参 `1`，不可挂起。Ctx 因状态跳过查名。已进普通 post 不补发；不在下层完成前主动排空。

### 为何 post-CREATE 能先于句柄查名

[CtxPreCreate](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L39-L143) 返回 WITH_CALLBACK。post 见 `NT_SUCCESS` 才用 `NORMALIZED | QUERY_DEFAULT` 查名，此时未置 `FO_HANDLE_CREATED`。

`CreateOwner.c:2352–2534` 只认真实下层 `STATUS_SUCCESS` 且全宽 `Information` 为 `FILE_OPENED` 或 `FILE_CREATED`。核原线程、进程、实例、IRP、IOPB、双 IOSB、FO、文件与打开控制块（FCB/CCB）、挂载和取消。仅最内层未答的普通 post 可借，查名须原 CBD，禁止重借。可无柄 Get/Set FILE、STREAM、STREAMHANDLE，不开放按目标 Delete 或 Unsafe 查名。柄表依赖新导出 `FsRtlRosGetFatHandleListForCreate`。

同层暂改计数后恢复可再验；下一普通 post 开始时已接纳的结果若偏离原值，`CreateOwner.c:2589` 清 `OpenedForNames`，改回也无效。

**历史误拒**：115 至 Dev56 普通 CREATE 为 `0x1 → 0x80001`。Dev57 据 Windows 和 FAT16 记录补 `SYSTEM_BUFFER`，无 EA 也为 `0x9 → 0x80009`，IRP 标志仍为 `0x884`。Dev63 共用 CBD 后，下层 post 留 Dirty，上层可见 `0x80080009`，精确比较误拒查名和三类借用。Dev64 仅在比较时屏蔽 bit 31（现 `CreateOwner.c:2400`）。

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

[CtxPreSetInfo](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L649-L739) 只为 Rename/RenameEx 直接返回 `FLT_PREOP_SYNCHRONIZE`，要求 post 在**执行本层 pre 的线程**、至多 APC_LEVEL 运行。它不写完成上下文，管理器预置 NULL。其他 SET 直接放行，不要 post。同步 FO、同步 post 和下层内联完成各有独立条件。

**生产 SET 仍透传**。115 `IopTryNativeReadSet` 只接普通 READ、SET Basic（40 B）和 EOF（8 B）；开发版增同目录单叶 `FileRenameInformation`（类 10），不含 Ex。

1. `NtSetInformationFile` 要求句柄有 `DELETE`，共享删除只解决共享冲突。`nativefatreadset.h:39–69` 核捕获的 1–255 个 WCHAR，无父目标、根句柄、斜杠、冒号、NUL、`.` 或 `..`，替换标志合法且一致。
2. I/O 管理器（IOP）持同步 FO 锁和引用，核原线程、顶槽、VPB 和直连，推进一层，调 `FromProducer(Frame, Irp, File, Lower, SourceMajor)`（`iofunc.c:28–145,3507–3515`）。交接后不重发。
3. 就绪 SET 经 `Interface.c:344–351 → ReadSetCompletion.c:366–372` 调 `FltpForwardReadSet(Lower, Irp, NULL)`，跳过当前栈位下传一次，无完成钩。后三参仅在转发或完成前有效。生产约定仅允许合格 CLEANUP/CLOSE 本地完成（`nativefatreadset.h:8–17`）。

**下面只推演私有代码，假定已有合格订阅和接手能力。** 限当次五参、原进程用户线程原栈、IOP 持锁的已建柄同步缓存文件、PASSIVE、APC 可用、无顶层 IRP。保活打开、挂载、直连关系、设备、原缓冲、替换目标及代码至各自末用或实际退栈。排除附着、重入、并发编辑、取消竞争和残留的下层使用。

### 先看哪一个 pre 决定了线程

从高到低看，**先直接要求同步，原线程就留下；先挂起，后续交给专用工作者**。WITH 只留下普通 post。以下均假定检查与回交成功，H 在 L 上方。

| pre 顺序 | 谁继续，是否下发 | 谁收 post |
|---|---|---|
| 各次实调均直接 NO | 满足[直发条件](#全-no-何时能直发)才由原线程下发一次 | 无 |
| H 返 WITH 或只有 post，余层直接 NO | 普通路径到底仍停在未发 | 仍欠 H，不能透传了事 |
| H 同步，L 同步 | 原线程发一次并等完成 | 原线程依次调 L、H，再恢复完成 |
| H 同步，L 挂起后答 WITH | 原线程等答，复核后可续发 | 仍是 L、H；失去专用查名资格 |
| H 同步，L 直接或挂起后答 COMPLETE 真错 | 原线程不发，在本帧完成 | 只调 H |
| H 挂起后答 WITH，L 直接同步 | 原方交回 PENDING；工作者调 L.pre、发一次并等完成 | 同一工作者调 L、H，再恢复完成 |
| H 挂起后答 COMPLETE 真错 | 工作者留住已标挂的包，零下发，最后恢复完成 | L 不进 pre，H、L 都无 post |

**先预留，再选层**。Dev90 的 `FltpOwnPublishedRename` 要求四个常驻接手函数和独立进展，分配清零的非分页外块，工作者接手指针放在 Request 之外。Dev80 的 `FltpRunPublishedRename` 验 Request 含填充全零，预留唯一槽，再进 `FltpRunSetRename → FltpRunSetRenamePre`。后者只 Build 一次；`FltpRunFirstSetPhase` 自带预留和首段，`FltpDriveSetRename` 自带发送，均不可串用（`DiskLifecycle.c:3571–3608,3748–3778`、`CreateOwner.c:2170–2304`）。

`FltpBuildSetLayers` 持帧 `DiskCreateOwners`、各实例 `SetOwners` 和原线程、进程引用。`STATUS_NOT_FOUND` 只说明未选到可用层；成功也须备好 `Rename.Top`。共用一份回调数据 CBD（初值 `Flags=0x9`），各层浅存入参 IOPB 和关联对象。`InfoBuffer` 指原系统缓冲，另存结构头到原名末尾的字节，不计尾填充（`DiskLifecycle.c:1555–1564,1603–1713,1784–1849,1896–1980`）。

### 同步承诺前，一次能处理哪一层

层号从 0 起。原线程首段由 `First.Next` 逐层尝试，承诺后由 `Pre.Next` 继续。拒入只推进尝试位置；实际 Prepare 才把 `Owner.NextPre` 写成本层号加一。`NextPost` 指下一次应还的层，空值为 `MAXULONG`；只沿 `PreviousPost` 逆行。**空上下文也可以欠 post**（`CreateOwner.c:1810–1927`、`DiskLifecycle.c:1988–2052,2095–2208,2317–2393`）。

* **只有 post**：Prepare 内立即把本层和 NULL 压入链，然后才还本次 `SetCalls`。不打开答复窗口，不清上轮答复位。
* **有 pre**：开窗，遮住外层查名作用域，调用客户。退出先弹作用域，成功才还 `SetCalls`。Finish 接受 WITH 或直接 SYNCHRONIZE 时必须有 post，连实际上下文一起入链。后者还标记同步。NO 和 COMPLETE 要求 NULL；NO 继续，COMPLETE 只回卷先前各层。
* **PENDING**：由 `FltCompletePendedPreOperation` 交 NO、WITH 或 COMPLETE，不能补作同步。首答可早于回调退出，最早也要本层已准入、进入回调并交出本轮 Data。返回登记和首答在同锁下由后到者通知；即使早答，继续者也要真等 `Ready` 得 `STATUS_WAIT_0`，重取锁闭窗（Join）才读答。下次开窗才清旧位。缺答可无限等，同址跨轮迟答无法辨认（`CreateOwner.c:960–1051,1077–1140`）。

逐轮记录 Dirty、IOPB 和原字节变化，清 pre Dirty；管理器不替客户引用新目标。挂起期间须先保证参数不变，改动可能到 Join 才发现，轮内改回可能漏检。已压同步层仍可能停在 Changed。`Promised` 只说明原方已有同步义务。

### 全 NO 何时能直发

Dev87 只接本次 `Unsent / STATUS_NOT_SUPPORTED / Ordinary / Rejected`。至少实调过一个 pre，实调全部直接 NO、NULL；没有挂起、同步承诺、待调 post、悬空上下文或额外内部完成任务。允许跳过拒入的层，连尾层也可跳过；全跳过另走未准入检查。注册过 post 的层本次也可选 NO。

`OrdinaryChanged` 在回滚前记下无欠账时 NO 对 IOSB 的修改、关联对象尺寸或事务异常。写非法状态后被回滚、后层改回原值均不能蒙混过关。还须重验原五参、线程、打开、栈、取消、查询绑定、原包与 CBD 的 IOSB 及最后实备层。**先成功释放层组，再退槽，最后用原 Lower、IRP 跳栈下发一次**。不标挂、不装完成例程、不补完。退组失败恢复 Owner，退槽后仍属未发（`DiskLifecycle.c:2167–2206,3191–3199,3522–3608`）。

[Windows 同帧普通改名](WindowsIo.md#没有-post-的改名为何也会返回-status_pending)还要看 `NextCompletion == 0` 且下发前重读的 `Flags & 0x1000518` 为零。即使全 NO，暂停名称缓存也可能新置 `0x10`，须装完成例程，内联完成也可向上返 `STATUS_PENDING`。完成时成功才清流名缓存，失败也须恢复缓存。这里没有这项内部任务；两边都不凭空增加客户 post。

### 改参、下发和查名的限制

**原线程已承诺**。首段直接同步须精确成功、Closed、游标推进一层、未撤销且未开始回卷。即使承诺在末层，也先验余段入口。下层挂起由原线程原地 Join，不移交包。每次推进先判 Complete，再判 Changed，二者不回循环开头；其余在循环开头重验原包、输入 IOSB 和视图（`CreateOwner.c:2220–2289`、`DiskLifecycle.c:2396–2458`）。

1. 无挂答、末层实备，途中可有跳过。Exhausted 再过末验才得 `STATUS_SUCCESS + SetDriveSendReady`，由 `FltpSendAndRunSetRenamePosts` 尝试发送。
2. 下层挂答放行或跳过末尾，遍历到底仍为 Restricted。Dev83 只在组合入口紧接本次 `STATUS_NOT_SUPPORTED + SetDriveRestricted` 复核：确有承诺且尝试已到底，若有 Join 须在承诺后实际准备过下层，否则须有未准备的尾段且无挂答。保留的 post 头须从首同步层起且低于 `NextPre` 的数值上界。冻结实备边界 `ContinuedPre = NextPre`，永久撤掉专用查名资格，才可续发。独立发送入口仍拒绝（`DiskLifecycle.c:3207–3225,3265–3290`）。

例如第 0 层 WITH、1 仅 post、2 同步、3 挂答 WITH、4 拒入。尝试到 5，实际边界是 4。回卷依次 **3 → 2 → 1 → 0**，越过首同步层仍须继续。末次答复位不能重建此前的 Join 历史。

**真正下发**。两路都在 IOP 持锁、管理锁和 `SetCalls` 已释放时复核打开、原包、参数、取消及至少 `0x2000` 余栈，仍可拒发。`FltpSendSynchronousSet` 装完成例程后发一次。派发报挂起时先作用户模式等待，受中断可尝试取消。完成例程置 `Done`、返 `STATUS_MORE_PROCESSING_REQUIRED` 截住原包。即使内联，也要派发已返且真等成功才取 IOSB，另在取消锁下采 `CancelledAtJoin`（`DiskLifecycle.c:2260–2311,2464–2511`、`ReadSetCompletion.c:52–109`）。

### 低层拒绝改名

[同步拒绝](WindowsIo.md#同步改名在本帧完成)的例子：H 直接承诺同步，L 填 `STATUS_ACCESS_DENIED / 0`，直接 COMPLETE 或先 PENDING 再交 `COMPLETE, NULL`。原线程走 **H.pre → L.pre →（必要时等答）→ H.post → 本帧完成**。拒绝层无 post，以下各层不进 pre。

`SetDriveComplete` 只是停点。须补验未标挂的原包、取消、视图、原输入 IOSB 和拒绝位置。只认修正前的合法 `NT_ERROR`；成功、警告、改参、标脏，以及由 PENDING、−1 或 `STATUS_REPARSE` 修成的 `STATUS_INVALID_PARAMETER / 0` 都不合格（`DiskLifecycle.c:3093–3185,3250–3264`）。

* Dev79 处理**已有同步承诺**的拒绝。拒绝层须在承诺之后，`CompleteStatus` 与 CBD 当前状态相等；这里不另比原 `Information`。此前有下层 Join 仍可拒绝。
* Dev85 补上**尚无承诺**的直接拒绝。须无抢答，`DirectComplete` 的状态和全宽计数与 CBD 两项都相符。例如 WITH、仅 post、直接拒绝，先还仅 post 再还 WITH；首层即拒也须验尾。

两路都沿用 CBD 当前结果，不调 Begin。归还完毕、复验通过才调 `FltpCompleteUnpendedSet`（`ReadSetCompletion.c:145–162`）。原 SET **零下发、零 Resume、本帧一次完成**。只有最终 `NT_ERROR` 且 IRP 带 `IRP_INPUT_OPERATION`（`0x40`）才清计数；本包 `0x830` 不含该位，保留全宽。

因 `IRP_DEFER_IO_COMPLETION` 且未标挂，`NtSetInformationFile` 再调 `IopCompleteRequest` 收尾。按约返回、同步调用且用户区稳定可写时，最终错误原样返回，用户 IOSB 不更新，FO 完成事件仍清；成功、信息或警告写回两项并置事件（`iofunc.c:3595–3629`、`irp.c:377–389,432–436,515–575,1572–1586`）。

### 先挂起，谁接着调下一层

无同步承诺时首次 PENDING，早答也要发布。原方退出回调、还短期保护、登记等待后，撤销原方发送资格，清 `Top`，移交唯一 IRP 和 Lower，标挂、发布各一次。发布只唤醒工作者。原方只凭栈上独立结果立即返 `STATUS_PENDING`；Request 甚至可能已释放，严禁回看它、Run、CBD、原包或缓冲（`CreateOwner.c:1900–1966`、`ReadSetCompletion.c:166–186,448–453,536–543`）。

1. 指定 System 线程 Join 首答，精确成功才保留决定和下一位置 `WorkerStart`。`CBD.Thread` 和请求进程仍指原方。Dev80 可处理首答拒绝与末层放行；Dev84 起可在放行后逐层续办，核原标挂栈位、打开、缓冲、视图和取消。工作者遇拒入即停，不能跳过。后续挂起仍在这里等答（`CreateOwner.c:1973–1988,2097–2165`、`DiskLifecycle.c:3321–3455`）。
2. Dev88 起，后续 pre **直接**同步且确有 post，核身份、位置、闭窗、直接上下文后，先入链并标同步，增 `SyncOwed`，再推进。工作者自己兑现，不置原方 `Promised`。计数只含已入链未归还的工作者同步层；非零时，当前链头仍可为普通层（`DiskLifecycle.c:2115–2159`、`CreateOwner.c:2018–2058`）。
3. 放行到底才 Send，内核模式真等专用 `Done`；取完成例程保存的全宽 IOSB，派发返回值不作结果。直接或挂答 COMPLETE 则验 `JoinedComplete` 合法真错且整对相符，只 Hold 已标挂的包，不下发、不再 Begin。两路都可见 `Held` 且 Lower 为空。即使无 post 也须走完 Hold 或 Send 和一次 Resume（`DiskLifecycle.c:3406–3504`、`ReadSetCompletion.c:203–270`）。

### 该还哪一层，何时可以只做清理

实际下发后，失败也要回卷。`FltpBeginSetPosts` 只导入一次合法的完成结果。每轮核当前头、线程、栈、作用域、严格递减的前驱及尚未认领的 `Fresh`。Dev89 在 `FilterListLock` 共享侧区分正常调用、已标删实例的清理和拒入。只看保护计数能否增加不足以判定准入（`DiskLifecycle.c:2242–2251,2625–2676,2718–2749,2844–2863`）。

**正常调用**。普通 post 借 `SetCalls`；同步 post 另借 `SetOwners`，允许嵌套查询和资源等待。先获准后标删仍走这一次正常调用，哪怕 TeardownStart 已先返回。认领后恢复本层入参，保存编辑前 IOSB，传共享 CBD（加 `0x80000`）、本层关联对象、上下文和 `0`。弹作用域成功才还本轮保护；弹出失败两者都留。FINISHED 须无抢答，MORE 须经 `FltCompletePendedPostOperation` 交还，早答也要 Join。复验身份和适用视图，Finish 成功才弹头。改结果无需 Dirty；PENDING、−1、`STATUS_REPARSE` 回滚整对，其余连全宽计数上传。post 间保留 Dirty（`DiskLifecycle.c:2551–2596,2901–3014`）。

**手动拆实例**。这里只处理已到安全回卷点的未认领层。[Windows 可早于下层完成清理](WindowsIo.md#哪些完成节点可以直接清理)。本路径须实例标志恰为 `INSFL_DELETING` 且正在排空，过滤器仍在过滤且未排空，活动表、原 SET 行和选择条件仍符，卷未离场。过滤器退出、撤卷或其他拒入不能靠等 Start 恢复。

1. 保留选层时的保护，不借本轮执行保护。锁外等**本实例** `CreateStartDone`，无 Start 回调也要走过该阶段。不能等 Complete，它还在等本次 `SetOwners`。等后复核线程、头、打开、原缓冲、栈和锁内标删条件；未通过则头仍未认领。
2. 先认领 `Drain`，再额外引用 FO。用独立 CBD 和本层 IOPB、关联对象的浅副本，遮蔽查名，无 Query、无答复窗口。`Flags=0xC0000`、`Thread=NULL`、KernelMode、`STATUS_FLT_POST_OPERATION_CLEANUP / 0`，第三参保留，第四参 `1`。只清本层状态，不写指针目标，不动共享 IOSB。
3. 退出尝试弹作用域并还额外 FO 引用。仅直接 FINISHED、弹出和复核都成功才能弹头。MORE、异常、非法返回或退出复核失败留 `DrainStopped` 和已认领的头，不重复调用。正常和清理两路都只在成功弹掉工作者同步层后减 `SyncOwed`（`DiskLifecycle.c:1524–1534,2758–2817,2863–2899,3011–3014`）。

**完成**。下层 `Done` 只交回被截留的包；`RenamePostsDone` 才说明 post 已还完。原线程发送路径将终态写回，清顶槽 `SL_PENDING_RETURNED`，一次 `IoCompleteRequest` 恢复完成。工作者须另验 `SyncOwed=0`、线程、持包、打开及终值，保留标挂并恢复完成，交回原线程处理。消费后才尝试释放剩余层组（`DiskLifecycle.c:3051–3090,3308–3314,3491–3503`、`ReadSetCompletion.c:112–132,255–270`）。

### 哪些 post 可以查取消或新名

**取消**。Dev86 只修订访问约定，未增加运行检查。仅实际下发的原线程正常 post（含续发，普通或同步）及已发工作者的**普通**正常 post 可用本轮原 CBD 调 `FltIsIoCanceled`，只读绑定的 `Irp->Cancel` 一字节。须派发已返、唯一完成已截留、专用 `Done` 真等成功、Send 正常返回（工作者为 TRUE），同一所有者仍独占保活原包。排除恢复、复用、下层残留、取消竞争、线程退出、解绑和重入。

跨线程须串行交接。所有客户末用严格早于 FINISHED 返回或唯一 `FltCompletePendedPostOperation` **入口**；早交还后的回调尾也不能读。直发、本地拒绝、Hold、清理、工作者同步层和停点均无此权。`CancelledAtJoin` 是另一次锁内采样，客户写 `STATUS_CANCELLED` 也不能证明发生过取消（`SetSnapshot.h:387–407,583–589`、`CreateOwner.c:252–262`）。

**查名**。FastFAT `FatSetRenameInfo` 可等 oplock，重建名称时丢弃 FCB 的 `FullFileName`。同名成功也可能没改名，须查完成后的名字。只有常规 SendReady 路径的原线程直接同步层、非警醒、下层精确成功且未采到取消，才可能在最内层未答窗口用原 CBD 查名。`FltpCheckSetRenameResult` 核打开、原字节、视图和完整 IOSB。观察到失配或已发路径 post 挂起即撤销资格，改回无效（`DiskLifecycle.c:2516–2542,2584–2594,2922–2928`）。

匹配后拒递归，不回普通查询重锁 FO。仅 DEFAULT 且不跳过查询回调或名称提供者才可另发类 48（`Misc.c:263–266`、`InstanceContext.c:1687–1727,2108–2184`）。续发、本地拒绝、发布后及清理均无这项资格。工作者即使兑现了同线程 post，也遮蔽外层查名；一般路径仍受原 FO 的 Busy 限制（`CreateOwner.c:1994–2012,2321–2329`、`InstanceContext.c:1221–1237,2060–2069`）。

[Ctx 的 post][setpost] 遇负状态（含清理）直接收尾。`NT_SUCCESS` 也要先取 INSTANCE、查 `NORMALIZED | QUERY_DEFAULT`，再锁住已有 STREAM 更新名字，替换本 FO 的 STREAMHANDLE 并写名，最后只取已有 FILE。分配失败可留下空流名或无名的新柄槽，前几步不回滚，辅助失败不改 I/O 结果（`operations.c:757–1078`、`context.c:558–575,653–749,866–883`）。下层 post 可把拒绝改成成功，不能由 Ctx 看到的成功反推已下发或已改名。

### 停在哪里，谁还持有请求

**先看独立结果的 State，再看外层 Action。** 下层透传也可返 `0x103` 或 `0xC00000BB`，不能按状态码猜归属。未发布时，预留过的槽由原方归还一次；停点中留下的线程地址不续借该槽（`SetSnapshot.h:482–489,639–735`、`DiskLifecycle.c:3691–3833`）。

| 原方结果（省略 `SetJoin`） | Dev90 外层如何处理 |
|---|---|
| 分配前退出，或能证明未准入的 Unsent | `ReturnInputs` 只交还原决定。NoEntry、BuildFailed 要核状态、接收函数和全零 Run；Unprepared、全跳过须另证无准备、无欠项、无移交并真实退组。Status 仅供诊断，不能自动重进。 |
| Forwarded | `Forwarded`：只释放外块，照交任意下层派发值，不再触包。 |
| Published | `Published`：只返 PENDING。外块、包和槽均已移交。 |
| Released / Retained | `Consumed`：已消费，原值交终态。前者退外块；后者只交剩余层组和存储，不能再碰包。 |
| 其余 Unsent / LocalStopped | 交 `Unsent` 接手者，保留原五参、未发包及实际未完工作。未用组拒退另带 `ReleaseRefused`。 |
| Held / Conflict 或未知 | 交 `Stopped`，不另传包。Held 仍欠 Resume；Conflict 不能推定已发或独占。后两行都须真正结清才可回 `Consumed` 和终态。 |

**发布后**，工作者只有走到后继返回处才调一次 `Receive`。等不到首答、余层答、post 答、下层 Done 或 Start 时，尚未交接。环境干净的 Released 才直接释放外块；其余交 `Worker`（`DiskLifecycle.c:3507–3515,3635–3685`）：

* `JoinStopped` 不推定已交回；`PreStopped` 保留尝试层、可能未闭的窗口及调用保护。`SyncStopped` 特指直接同步在 Finish 被拒：已准备、尚未入链的 `DirectContext` 先于现有链处理，不计入 `SyncOwed`。
* 复核停下或 Hold、Send 拒绝归 Marked；导入、post、终验或恢复失败归 Held。清理失败在工作者为 PostStopped，在原方已发为 Held，本地为 LocalStopped。发送抛错或未知归 Unknown，完成例程可能仍活，禁探结果。已消费但退组失败只留组和存储；已释放而线程环境不合格还须恢复环境。

接手者必须在当前栈上解决实际责任，恢复环境，最后一次 `Dispose` 只释放存储。工作者退槽在后继返回之后，未结清专属责任不能返回。**四种接手者均无实际实现**。不能把私有停点当派发结果、改走透传、跳过 post、重试或强退。例如只有 post 时，包还未发，直接交回“不支持”既会漏掉该层，IOP 还可能按包内原来的成功值收尾。

## 清理和关闭：句柄、文件对象和流何时结束

[CtxPreCleanup 和 CtxPreClose](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L405-L645) 只取已有 STREAM，锁内增加 CleanupCount、CloseCount，释放引用并返回 NO_CALLBACK。

1. **末柄**：115 由 `IopCloseFile` 发 CLEANUP。开发版（Native ON、内核 SP4）中，对象管理器核实 `ExDestroyHandle` 成功、递减前进程和系统句柄数均为 1、对象类型和关闭过程匹配后，直接把非零的 `HandleEntryDestroyed` 传给 `IopCloseFileWithSource`（`ntoskrnl/ob/obhandle.c:650–661`）。包装函数 `IopCloseFile` 传 `FALSE`。建柄回滚、删除补送或仅见 `FO_HANDLE_CREATED` 均不足。持 FO 锁交接，无需柄槽；仅加锁返回 `STATUS_SUCCESS` 才配对解锁。
2. **末引用**：`IopDeleteFile` 扣 VPB 引用后发 CLOSE。115 下层完成后清 FO 表，开发版可提前摘槽，容器留到完成后。
3. **拆流**：FastFAT 可延迟关闭。`FatDeleteFcb` 才调 `FsRtlTeardownPerStreamContexts`（`strucsup.c:2055`），余下 STREAM 和模拟 FILE 脱链，载荷等末引用释放。

**原 CLOSE 的依据**：`fsrtl/filtrctx.c` 无柄 post 首次发布 FOCX 时记 OPENED/CREATED（1/2），解析成功记 Parsed（4），三次输出写完记 OutputsWritten（8），真实末柄记 LastEntry（16）。后两者可乱序，晚建表不能补记。扣 VPB 引用前核指针计数为零、标志 `0x1D/0x1E`、表非空、已清理和当前挂载，扣后复验直连及栈深，不重引 FO 或改投新卷。

**结束 pre**：根序列 Dev55 起，`Interface.c:297–343` 至多 APC_LEVEL 接收，仅 PASSIVE 尝试快照。先拒未知位，再跳过 `SKIP_NON_DASD_IO`。其余只准 pre，带 post 或同类上下文有多个尺寸则拒整批（`DiskLifecycle.c:157–162,4003–4027`）。共享 CBD `Flags=1`，保留原线程、模式、IOSB 和栈标志，参数清零。PENDING 等独立首答，不能凭取消抢回。

有无快照，CLOSE 都在 pre 和交还结束后尝试摘本 FO 各实例的柄槽，锁外排 `ReturnWork`。还快照后只转发或本地完成一次。仅 COMPLETE、空上下文、`STATUS_SUCCESS / 0` 可截停，跳过 FastFAT 后的清理与回收仍须另证。

**Dev61** 起，真实末柄 pre-CLEANUP 或删除 pre-CLOSE 中，原线程最内层未答窗口可对本层实例、原 FO 调 `FltGetStreamContext`。前后验流头、FCB/CCB、挂载和窗口，命中另得引用。删除期不循已扣引用的 VPB 找卷。挂起等待无借用，不授予 Set、Delete 或查名。

**Dev70** 把 `@158/@162` 接到同一窗口（`InstanceContext.c:832–851,2540–2602,2904–2907`）。命中原 FO 后只走专路。PASSIVE、特殊 APC 可用、无顶层 IRP 时只试一次独占 `FilterListLock`；验当前层、打开、清理位和窗口，在自旋锁外读一次 `Flags2 & 0x02` 后复验。锁忙或失配返 FALSE，不回退、不发包。结果仅为布尔值。须排除未登记重入。Ctx 实际调 Get，未直接调支持查询。

## 实例拆卸时，哪些请求仍能继续

手动控制请求和内核调用都走 `FltDetachVolume`。无 `InstanceQueryTeardown` 返 `STATUS_FLT_DO_NOT_DETACH`。询问借 Base，锁外通知，获准且成功摘链才拆。转工作线程也等事件。[Windows 宿主](WindowsIo.md) 的内核入口不等工作项完成。

标删、摘链后停止准入。Dev56 在 TeardownStart 前等调用，可挡住同批其他 Start。Dev62 起活动实例按下列次序退役（`DiskLifecycle.c:320–405,839–858,1474–1489`）：

1. 等 Base，调可选 TeardownStart，置 `CreateStartDone`。已准入回调可能尚未进入客户。被动实例仍在 Start 前等 Calls。
2. 同批先发完 Start，撤卷另等 `Edge->DiskCreateOwners`，批间无全局顺序。
3. 等 `CreateCalls`、`SetCalls`、`CreateOwners`、`SetOwners`，再通知 TeardownComplete。仅有 SET 行才等 SET 保护。再等通用工作、还所有者引用。

115 被动路径在 Start 前清流和柄。开发版合格活动实例在 Complete 后仍可有引用；末引用才清剩余关联和父对象引用。注销等保护归零后清操作表和高度视图，内嵌行随过滤器最后一个指针引用释放（`Filter.c:629–656`）。快照不能阻止撤边或重挂。

**执行器另有寿命**。当前主机无 DriverUnload，未接 Stop。私有 Stop 遇空槽自行唤醒，遇占槽由最后归还者唤醒，须等线程退出、关柄成功才撤驱动引用，不能重启。回交或 Start 依赖同一槽、原 FO 解锁或等待线程时可无限等待。事件置位不证明发信者已退栈（`ReadSetCompletion.c:427–473,507–513`）。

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

**Dev71** 让 IRP 随 CBD 保留至 Free。六参经 `QueryGeneratedInformation` 各配新 CBD 和清零的非分页暂存区，不下传客户地址。填参后调 `FltpPerformGeneratedQuery`，终验及输出后 Free。Dev78 也用下述步骤（`CreateOwner.c:541–806`）：

1. 首快照后按 Lower 栈深 d 分配 IRP。旧包只收逻辑深度 d 或预留 d+1，核类型、尺寸、游标、取消例程和线程链，拒绝不换包。再由发起线程 `IoReuseIrp` 刷新 APC 环境。
2. 填原 FO、KernelMode、系统缓冲和下一槽；复验目标、余栈至少 `0x2000` 及未分离，锁外直发。完成例程最后置事件，再返 `STATUS_MORE_PROCESSING_REQUIRED`。已提交后即使内联、派发报错或异常展开也等真正完成。
3. 汇合才取完整下层 IOSB，加 POST，清顶槽、`SystemBuffer` 和 IRP 线程指针。未发失败记原错和零计数。须派发退出、下层恰完成一次。等到事件只表示收回，不能证明代码已退栈。

`nativefat.h:22–50`、`fatdata.c:343–373,701–744` 核类长、原包、上下文、栈及完成条件。匹配时按原错、零计数完成，避免等待被阻塞的硬错误 APC。post 查名另用类 48、次码 `C0`。次码不能证明来源。

### 查询卷标和文件系统名

Dev67 给 `@216` 增加两个变长类。设 N 为实际下发长度。`STATUS_BUFFER_OVERFLOW` 可交付前缀，允许奇数截断，无 NUL 保证。

* **卷标 1**（`volinfo.c:623–666`）：先清 24 B，偏移 18 起放名称。`VolumeLabelLength` 报完整偶数 L，至多 22，实收 `18 + min(L, N−18)`。核创建时间、`SupportsObjects`、字节 17 为零。
* **文件系统名 5**（`volinfo.c:851–923`）：偏移 12 起放名称。`FileSystemNameLength` 报实拷 K，实收 `12+K`。核属性 `0x6` 或 `0x80006`、最大分量 12 或 255、UTF-16LE `FAT32` 的前 K 字节。成功 K 为 6 或 10，溢出须填满且 K 小于 10。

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

**Dev78** 增加 `VOID FLTAPI FltPerformSynchronousIo(PFLT_CALLBACK_DATA)`（`@226`，[Windows 同步查询](WindowsIo.md#客户持有的同步查询) `#189`）。`CreateOwner.c:293–466,817–935` 只接受上表九类查询，限普通文件或目录且无下层查询回调。排除卷 FO、管道、邮槽、远程来源及已清理打开。首快照后还核 FastFAT 打开、流头支持位和 Busy。

1. SP1 用 `FltAllocateCallbackData @209`；保活实例、原 FO、实际打开和绑定至 Free。`FltAllocateCallbackDataEx @217` 仅 `0x600+` 导出，头从 Win7 声明；Ex(1) 按帧深预留 IRP。
2. 只填内嵌 IOPB 主码及 `QueryFileInformation` 的 `Length/FileInformationClass/InfoBuffer` 或 `QueryVolumeInformation` 的 `Length/FsInformationClass/VolumeBuffer`。双 Target、次码、标志、Reserved、TagData 留空或零。长度过大也报错长。以独立、足长、驻留、对齐、可写的内核缓冲直接作 `SystemBuffer`，须自行保证映射和寿命。
3. PASSIVE、特殊 APC 可用、无顶层 IRP 时调 `@226`。Perform、Reuse、Free 从 64 桶中摘取真实分配记录，锁外独占；无记录不写。每轮至多一次，本地拒绝也耗用；未启用时首调报不支持，未复位重发报 `STATUS_INVALID_DEVICE_STATE / 0`。客户须串行至实际返回，不跨代用旧址。
4. 实发至汇合，CBD `Flags` 经 `0x10001 → 0x10009 → 0x90009`，从同一 `Data->IoStatus` 取状态和全宽计数。无六参的隔离、缩窄或终验；失败也可能改缓冲，须自核状态、范围和字段。空卷标报 18 B 却清 24 B。退 Lower、Edge 和实例保护后才放回桶。
5. 先结束全部观察。`FltReuseCallbackData @210` 原址复位 IRP，清 CBD、IOPB、旧观察，恢复指针、KernelMode、`0x10001`，保留私存实例和 FO。有包仍可观察，未绑定 Cancel。`FltFreeCallbackData @211` 一次释放所持包和分配记录，客户另管输出。分配、复用至多 APC，释放至多 DISPATCH（`CreateOwner.c:474–536`）。

**两轮例**：同一普通文件查文件类 5，读完 Reuse，重填卷类 3，读完 Free。正常成功各得 `STATUS_SUCCESS / 24`，可共用一个 IRP，每轮独立核绑定、借还保护。

**观察权限**（`CreateOwner.c:166–262,364–395,669–800,1077–1110`）：`ReplyKind=4` 无回复权。先持线程再写 `Thread`，分配 IRP 失败仍可有线程。进程、PID 取发起时的附着快照，会话沿线程所属进程；最后拒发退进程、清同步值。汇合后保留进程、线程和 FO 同步位，才绑定 Cancel。复用或释放先解绑，再退进程、线程。AMD64 有此 KernelMode 包时位数查询为 FALSE，无包看观察者；i386 为 TRUE。

## 三参打开卷

Dev68 增加 `FltOpenVolume(Instance, VolumeHandle, VolumeFileObject)`（`@224 / #177`）。OFF 通过基础检查后返不支持。当前公开路径限已发布的被动实例，下方各层也须被动（`Object.c:573–696`、`Volume.c:1005–1159`、`VolumeName.c:113–139`）。

1. 先清可用输出。柄槽必填，FO 槽可选，须独立可写。PASSIVE、APC 可用，排除顶层 IRP、待验证设备和同过滤器重入，余栈至少 `0x2000`。卷 `Flags & 1` 非零返参数错。另持 Base、Edge、存储栈顶和 Lower。
2. 用 `\Device\HarddiskVolume` 加十进制卷号，向 `IoCreateFileSpecifyDeviceObjectHint` 提示真实 FastFAT 卷设备。访问 `0x100180`、共享 `7`、`FILE_OPEN`、选项 `0x20`。属性 `0x640` 比 Windows 的 `0x240` 多强制访问检查。空剩余名经 `FatOpenVolume` 建 `UserVolumeOpen`。
3. 核内核柄、精确授权、创建和 IOSB 双成功、`FILE_OPENED`、卷 FO 和原挂载才交付。失败退引用、关私柄；只取柄时内部还临时 FO。保护不随柄转交。客户关柄一次，若取 FO 再 `ObDereferenceObject` 一次。

内联扩展使内核提前结束共享记账。本次权限子集无读写删占用，首开须有合法空表。复核无法冻结重挂，预检后遇 `VPB_LOCKED` 仍有设备计数未配对风险。普通 `FltCreateFile[Ex]` 仍拒卷。

### 用返回的卷对象查询

**Dev72** 接通 `@224 → @216`。Dev68 会拒绝带内联扩展的非缓冲卷 FO。现在调用者须用同一实例、保有原柄和独立 FO 引用，全程空闲，无关闭、清理或换卷。仅 `@216` 有此专路。`FO_VOLUME_OPEN` 先分流，类 1、5 先于短缓冲检查返 `STATUS_NOT_SUPPORTED`；类 3、4、7 查[表中定长](#已有文件或目录上的六参查询)。

`InstanceContext.c:1344–1364,1413–1527`、`Volume.c:835–865,1005–1159`：核卷 FO 标志、内联扩展、相关设备、挂载和设备对。对 VCB/CCB 仅要求 `FsContext` 和 `FsContext2` 均非空（`Volume.c:1015`）。发起实例及下方均不得有操作、名称提供者或活动节点，开卷成功不保证可查。先取快照，用实际 FO 复验，发送和复制前再验。以原 FO 发 `0x0A/A0`，不重开。每次复验还临时栈顶；清 CBD 和池后按 Lower、保存的栈顶、Edge、Base 归还所得项。

### 另开临时柄的五参查询

**Dev69** 实现 `FltQueryVolumeInformation @225`（[Windows 五参查询](WindowsIo.md#打开卷和查询卷信息) `#204`）。115、Dev68 仅有声明。`Object.c:705–770` 依次收实例、IOSB、缓冲、长度和卷信息类：

1. 先 `FltOpenVolume(Instance, &Handle, NULL)`。开卷或本地检查失败不写输出。开卷成功才验类 1/3/4/5/7、最短长度和输出区间，依次可能报 `STATUS_INVALID_INFO_CLASS`、`STATUS_INFO_LENGTH_MISMATCH`、`STATUS_INVALID_PARAMETER`。IOSB 自然对齐、数据 4 B 对齐，均为独立可写内核区，不得回绕或重叠。
2. 通过才用原指针、原长度调一次 `ZwQueryVolumeInformationFile`。开卷后即使本地拒绝也在 `finally` 中 `ZwClose` 一次，保留查询状态。实例和挂载须全程有效。
3. 类 4 由 IOP 取分区设备特征，已挂载加 `FILE_DEVICE_IS_MOUNTED`，不发查询 IRP；六参由 FastFAT 取 VCB 目标设备特征，未必相同（`iofunc.c:4339–4387`、`volinfo.c:778–800`）。其余经卷柄走 FastFAT。先看返回值：溢出可交付前缀，`STATUS_VERIFY_REQUIRED` 到完成点仅写 IOSB；本同步分支遇 `NT_ERROR` 不复制，也不回写 IOSB。

## 普通文件刷新

115、Dev90 都只声明、未导出 `FltFlushBuffers`。`@226` 仅认查询，不能执行 [普通刷新](WindowsIo.md#普通文件刷新) 的主码 `0x09`、次码 `0`、无查询缓冲请求。仍缺普通文件身份、授权、FO 串行化、防清理、下层回调和硬错误原样完成的保证。

FastFAT `flush.c:266–366,452–523,1067–1097,1316–1345` 验 FCB，写回缓存、更新目录项和父目录，按需刷新 FAT，再向目标设备发同一 IRP。设备成功或报 `STATUS_INVALID_DEVICE_REQUEST` 则恢复文件系统状态，其余失败保留下层结果。仅调 `CcFlushCache` 覆盖不了全程，成功也不证明设备已持久化。

## 跨组件兼容性

**按名导入**。Windows `#177/204/205/189` 对应项目 `@224/225/216/226`，i386 参数为 12/20/24/4 B。项目 `@177/204/205` 已分配给其他接口。`#218` 对应 `@23 FltReleaseFileNameInformation`，`#34` 对应 `@222`。

**取消**：Dev59 起 `FltIsIoCanceled @223 / #165` 只在有权读取绑定的 Cancel 字节时查当前值，不发起取消。CREATE 排空副本及闲置生成 CBD 均返 FALSE。已发 SET 另受[本轮访问期限](#哪些-post-可以查取消或新名)约束。

**私有布局**（i386 / AMD64）：Dev56 到 Dev64 的 ON `SET_REPLY` 虽仍为 92 / 168 B，锁偏移已变。SET 层组含头上限 64 KiB，可容 809 / 475 层，快照另计。Dev79 引入 `CompleteStatus` 时 `FLTP_SET_PRE_RUN`、`FLTP_SET_RENAME_RUN` 为 120 / 216、144 / 264 B；Dev90 静算分别为 136 / 248、160 / 296 B。发布记录从 Dev85 的 208 / 360 B 增至 Dev88 起的 216 / 368 B，Dev90 连尾部工作者接手指针共 220 / 376 B。私有头及使用者须同版。

## 如何复验，什么才算通过

**仅限 115**：按[构建说明](../README.md#build-and-check) 在独立检出依次核 verify、Configure、Build、MakeISO。Win32、x64 分开；仅 Configure 接受 `--native-fat`。OFF 须不定义 `FLTMGR_NATIVE_FAT_VOLUME`，定义为 0 仍算 ON。`DLL_EXPORT_VERSION=0x600` 只选导出级。内核、驱动、私有头和导入库不可混装。

115 四版各 125 名、218 槽、93 洞。OEM ISO 已构建并安装到桌面。每架构 `@218` 宿主桩的用例/委托/复制数（OFF `1441/0/0`、ON `2937/2180/722`）取自源码断言，运行不输出统计。

### 开发版证据

**静审发现的编译阻断**。`FLTP_REPLY_SET` 只在 `CreateOwner.c:66` 定义为 2。Dev85 `CreateOwner.c:64` 的同一宏已被 Dev85 `DiskLifecycle.c:2884` 用于首段拒绝检查；Dev90 `DiskLifecycle.c:3107,3550` 用于首段拒绝和全 NO 直发检查。`CMakeLists.txt:11–16,54–59` 将两者分作不同编译单元，共享头没有该定义。目标配置启用 `FLTP_SET_SYNC_LOWER_PRE` 时，后一个编译单元看不到该宏。这是源码检查结果，未取得这些版本的编译器诊断。

Dev85 的独立最小修正只把 `#define FLTP_REPLY_SET    2` 从 `CreateOwner.c:64` 移到共享头 `SetSnapshot.h:72`，未改动 Dev85 和 Dev90 原包，也未重跑 OEM。

**复核范围**。基于 `a0d177cac3b2025e0e26ae5dc8742c446800d568` 的 115，限首次 x64 Debug 原生 FAT 配置成功后、首次 Build 前的独立副本。保留配置、锁文件、原 Series 和 010。仅限本机隔离还原、静核与逆撤，未授权重配、编链、运行、发布或分发。

Dev90 源码包以根目录的 `series` 为唯一重放顺序，逐项对照同目录的 `trees.tsv`。第 1 至 90 件各用一次，63 后紧接 64，不叠加分支、子序列或归档件。逐件核路径、双侧 LF blob、绝对坐标、上下文、增删和前后树。仅从已核连续末态逆撤。LF、CRLF 各正逆 90 件，34 文件、219 段、819 块，末树 `9f6ba1f114bd9e0f9e5e37e3bd8027a039ee831e`。

**时序勘误**。静审以源码为准：仅 post 在归还调用保护前入链；首挂层的早答不能早于本层准入。等待首答时只数已入链各层。例如仅 post、WITH、挂起、同步四层，等第三层首答时只欠第 1、0 层（从 0 编号），第四层尚未进入。有限模型不证明实际调度或等待一定结束。

`fltmgr.spec:202–208` 依次增 `@224/225/226`。Dev68、Dev69、Dev78 的 `0x502` 名数为 122、123、124，`0x600` 为 137、138、139；Dev79–90 沿用 Dev78，保留旧号，均为静算。

**管理器对象证据止于 Dev64**：四组 MSVC `/c` 共 92 次（含 4 个 PCH）均返 0，250 条警告。两组 ON 核过 Dirty 比较。`0x600` 各组有 135/136 个定义，缺 `FltGetRoutineAddress` 生成表。未含内核、FastFAT、链接、装载或客户运行。

**OEM 构建记录**。Dev68 的 Build 中，只确认 `devenv.com` 返回 `4294967295`，未见 `built.json` 或 ISO。旧日志不足以确定原因。新一轮在正式 115 的独立副本上执行 Configure（x64 Debug，Native FAT ON），根命令和监督程序均返回 `0`，Job 自然归空。事后核实，2,515 个 `.rule` 都是 24 B 的 CMake 占位文件，创建和最后写入时间均在 2001 年，元数据变更时间均在本轮配置期间。另有一个进程未能辨认，一个工具映像也缺少当时的文件绑定记录。外部验收结果仍为 **STOP**，未进入 Dev85 修正版的 Build。

### Dev56 首次 x64 Debug OEM 整编为何停下

版本沿用旧记录，未独核。OEM 投影已写 `media.json`；`cmd` 自然退出 `1`，双流为空，无 `built.json`。VS、MSBuild 或编译器是否启动不明，不能把 `1` 当 VS 退出码或归因于源码。停在 Build，未补标记或进入 MakeISO，**原因未定**。合成校准只证明采集方式影响双流可见性、子退出 `23` 可被父进程转为 `1`，不能解释原失败。

### 仍需运行验证

* **查询**：分记五参、六参、自有 CBD 的状态、计数、实际写入和尾部。测短缓冲、奇数、超限、错长、撤卷、复用、重复发送和卷 FO 类别限制。有限模型不能代替实测。
* **原版 Ctx**：115 缺导入名，可能在 `DriverEntry` 前失败。依次核链接、导入、装载、注册和实例发布。[旧客体记录](ImplementationStrategy.md) 和 COFF 均不能代替验证。
* **改名**：排除旁路打开，取新流或记录基线。按原线程常规发送路径，单开 A 成功改名且查名、更新均成功后 FILE 记 `a.txt`，STREAM 和 A 新柄槽记 `b.txt`。CLOSE 后 CREATE/CLEANUP/CLOSE 增量 `1/1/1`。
* **双开**：同实例同 FCB、不同 FO、共享删除。同样条件下 A 改名后 FILE、B 柄槽记旧名，STREAM、A 新柄槽记新名。等 A 的 CLOSE 完成再关 B，增量依次为 `2/1/1`、`2/2/2`。未改结果的拒绝路径不应更新名字。
* **进展**：测复制句柄、挂起早晚交还、分配失败、拆卸和撤卷竞争。分记 pre/post 的线程、发布、发送、回交、恢复或本地完成、用户 IOSB、末引用清理及遗留等待。另证取消、oplock 等待及重排都已结束，首次完成通知不足以证明下层已退出。

**来源与署名**：[Windows-driver-samples 的 Ctx][tables]（© Microsoft Corporation）是客户源码依据。ReactOS FltMgr（Ged Murphy）和内核（Alex Ionescu、Gunnar Dalsnes、Eric Kohl、Filip Navara、Pierre Schweitzer、Thomas Weidenmueller 等）保留原 GPL 署名；`fltkernel.h`（Amine Khaldi）、`ntdddisk.h`（Casper S. Hornstrup，w32api）保留公有领域声明。
FastFAT `fileinfo.c`、`fatdata.c` 保留 © 1989–2000 Microsoft Corporation 及 MS-PL 记录；Kundows 新增 MIT 文件 © 2026 Kundows contributors，`CreateOwner.c` 保留对 `Modules/FilterManager/Dispatcher/src/dispatcher.c` 的改编说明。逐文件许可和修改通知见[分层记录](../Development/layers.json)及各快照原说明。
[ReactOS PR #5100](FltLibStatus.md) 已关闭未合并。FltLib 只借用了状态转换和同步完成逻辑，保留 Ged Murphy、Copyright 2023 Ratin Gao、GPL-2.0-or-later 的原记录。

[tables]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/CtxInit.c#L137-L208
[cleanup]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/CtxInit.c#L557-L690
[setpost]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L757-L1078
[filekeep]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/context.c#L89-L209
[streamkeep]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/context.c#L330-L445
[replace]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/context.c#L653-L749
