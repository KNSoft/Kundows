# FastFAT 上的 Filter Manager：从一次打开到最后一次关闭

打开 `\d\a.txt`，同目录改名为 `b.txt` 后关闭。按微软 Ctx 源码，若改名、查名和上下文操作都成功，流和本次打开记新名，文件上下文仍记旧名。**原版 Ctx 未运行。** 下文用这个样例追踪上下文；开发版的公开注册示例另用一个只登记普通打开的客户。

* **正式线止于 [115](../Development/Reviews/115-FileStandardQuery.md)**（原记录 `8fd0210b`）。缺 `FltGetFileContext`、`FltSetFileContext` 两个导入名。
* **累计 Dev90 仅作隔离静审，未合入。** 已补导出名，私有改名路径已写到分派请求归属，但有[跨编译单元的宏可见性问题](#开发版证据)。Dev65–90 各原包未见实编通过记录；另有 Dev85+D17C 的管理器对象。
* **Dev91–94 仍是私有候选。** 改名没有同步承诺、pre 从未挂起且只欠普通 post 时，可由原线程下发、指定工作者收尾。这些版本仍拒绝活动操作表，生产 SET 仍透传，私有入口没有生产调用方或实际接手者。
* **Dev95–101** 增加首次解析的原 VPB 交接和不依赖客户柄槽的 CLOSE 来源记录。**Dev101 只让单独普通 CREATE 到达活动派发就绪检查，该检查恒为假。** 该版实编尝试停在首次调用编译器之前（0/92）。
* **Dev102 首次有可通过的[活动注册路径](#dev102-从初始化到实例发布)**：Native FAT ON、同版配套，只登记普通 CREATE，客户上下文表为空。从客户入口到[用户得到结果](#dev102-普通打开的四种走法)的过程按源码推演。默认 OFF 仍拒绝活动注册。原版 Ctx 的混合表仍被拒，生产 SET 仍透传。截至 2026-12-30，Dev102 [管理器的对象编译](#dev102-管理器的对象编译)已完成 92/92 次，尚未验证整套驱动的链接、加载或回调。

未另标版本的开发版行为和行号沿用 Dev90；Dev102 指 Dev101 原样加 `CreateReady.patch`，版本和证据见[开发版记录](#开发版证据)；标明累计版的段落按该版源码从 1 数行，Dev 号也用于注明引入时间。路径相对 ReactOS `Source`，管理器在 `drivers/filters/fltmgr`，FastFAT 在 `drivers/filesystems/fastfat`，内核在 `ntoskrnl`（`file.c`、`iofunc.c`、`irp.c`、`volume.c` 在 `io/iomgr`），原生私有头在 `sdk/include/reactos/drivers`。`@` 为项目导出序号，`#` 为 [Windows 序号](WindowsIo.md)。

## 先有卷和实例，才有可选的层

Native FAT 默认 **OFF**：可管理被动过滤器，不发布原生卷。下文原生路径限 ON、同版 MSVC i386 / AMD64、默认有符号 `char`、FltMgr 和 FastFAT 精确 WS03 SP1、配套内核 SP4。只考虑稳定挂载的本地固定非热插拔分区，单帧独占直连。

115 `Interface.c:DriverEntry` 登记文件系统通知，`DiskSource.c` 记控制设备。`NativeVolume.c:ReplayVolume` 只读开根，核存储设备、卷设备和卷参数块（VPB）。`VolumeDetach.c` 直连，`DiskLifecycle.c` 发布卷并提供实例，根流的 FsRtl 上下文通知撤销。入口和允许自动附加的 Start 扫描已挂卷，不保证持续发现或截住触发挂载的首个 CREATE。

Ctx 的[操作和上下文表][tables]为 CREATE、SET 登记 pre/post，为 CLEANUP、CLOSE 只登记 pre，均跳过分页 I/O。四类定长上下文共用清理函数。[DriverEntry](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/CtxInit.c#L273-L291) 先注册再 Start，启动失败则注销。

### 开放注册、启动工作线程和接受操作表是三件事

**Dev81 接入启动**。目标配置下，`DriverEntry` 在重放已挂卷之后、开放普通注册之前尝试创建短期 System 引导线程。加载者持有的资源可能也是线程通知所需的，故不在这里等待。引导线程另起 Dev77 的常驻 System 工作者并等它就绪。引导柄关闭成功置位 1，工作者启动成功置位 2，次序不限。`FltpFirstSetExecutorReady` 要求普通注册已开且启动字为 3；未就绪或失败不挡被动注册，就绪也不预留唯一的请求槽（`Interface.c:1563–1628,1736–1745`、`ReadSetCompletion.c:435–525`）。

**Dev82 捕获操作表**（以下三步取 Dev90）。115 `Filter.c:136–141,327–332` 见首行非 END 就拒绝。开发版先验注册头，NULL 或首行 END 仍按被动处理，只读首主码。活动表不能带名称回调；在目标配置下复用首字节，受保护地补读对齐、稳定的行，暂存在注册栈上（`Filter.c:62–167,192–274,455–474`）。

1. 至多四个互异主码加 END。验已知标志、保留字段和回调；CLEANUP/CLOSE 只收 pre，活动表的 END 其余字段须空。畸形行可先报参数错，例如 CREATE 的两个回调都空。
2. 含 SET 先查执行器就绪。随后 `FltpActiveDispatchReady` 恒为 FALSE，连仅 post 的活动表也过不去。Ctx 的四行即使校验通过，也在捕获上下文和分配过滤器前得到 `STATUS_NOT_SUPPORTED`。
3. 门后的代码才会在处理上下文后，把含 END 的行复制到非分页 `FLT_FILTER` 尾部、计数名和大写键之前。复验操作与上下文表后才指向自有副本，`SetOperation` 指其中的 SET 行。只许上述四类定长上下文；可选到 CLEANUP/CLOSE 时同类尺寸须唯一，无上下文另限含 SET 且不要求唯一的情形。Start/Attach 的内部检查不能绕过注册（`Filter.c:305–369,483–495,543–570`、`DiskLifecycle.c:130–186`）。

**Dev101 先查操作行。** `OperationRegistration` 为 NULL 或首主码为 `IRP_MJ_OPERATION_END`（`0x80`），仍是被动登记。活动表逐行验到 END，含 SET 先看执行器；`FltpCreateOnlyRows` 随后只留 CREATE、END 两行。CREATE 至少有一个回调，Flags 只许低四位且不得置 `SKIP_NON_DASD_IO`（`0x04`）。例如带 `0x04` 又有脏 END，先报参数错；END 干净才报不支持。合格表也因 `FltpActiveDispatchReady()==FALSE` 在上下文计数和分配前得到 `STATUS_NOT_SUPPORTED`。内嵌副本在发布指针前还要再筛一次。仅改就绪值仍不能登记 SET、CLEANUP 或 CLOSE（`Filter.c:94–116,164–186,267–300,349–384,485–504,573–591`）。

**空上下文的内部规则（Dev101）。** 在累计 Dev101 的上下文处理代码中，`ContextRegistration=NULL` 直接计零；单 `FLT_CONTEXT_END`（`0xFFFF`）经 `Context.c:101–114` 数出零行，归一为 NULL。无链、类型掩码为零时，Dev95 增准普通 CREATE 独行；Dev96 增准无 SET、至少一行可选 CLEANUP/CLOSE pre、若有 CREATE 也可选的组合。全被跳过的结束行不算。SET 的旧例外仍要求无可选结束行。非空表沿用四类正定长和结束类型唯一性检查。Start/Attach 与结束选层分开复核；空表不给客户分配资格（`Filter.c:292–300,326–343,373–383`、`DiskLifecycle.c:139–231,4259–4283`、`InstanceContext.c:374–390`）。这些内部条件不能绕过前述两次筛选。

[Windows 宿主静态对照](WindowsIo.md#实例怎样收到-irp)（AMD64 `fltMgr.sys 10.0.26100.9974`，下同）：`FltRegisterFilter` 遇 NULL 跳过上下文处理，单 END 则进入处理函数并成功返回，两路在 RVA `73BE1` 会合后继续查操作表。空上下文和没有操作回调是两个独立选择。

**Start 成功可有零实例**（这里的行号取 Dev90）。`GetFilterAltitude` 先读 `Parameters\Instances`，仅路径或键名不存在才试 `Instances`。读默认实例和高度后，确认没有第二个子键，且 DWORD `Flags` 只用低两位，才留作磁盘实例配置（`Filter.c:863–911`）。[样例 INF](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/ctx.inf#L53-L132) 只列默认 Ctx，高度 370070，Flags=0。原版 Ctx 的四个 AMD64 Release 对象引用 15 个 FltMgr 函数名和 10 个内核导入名，注册结构为 `0x0203` / 112 B。COFF 记录不能证明链接或装载成功。

[CtxInstanceSetup](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/CtxInit.c#L754-L885) 申请非分页 INSTANCE，先探长再取卷名（`CtxInit.c:775,811`，`FltGetVolumeName @17 / #152`）。KEEP 成功后仍须还分配引用。长度不含 NUL，成功也写非空第三参。115 `Volume.c:821–865` 调 `RtlCopyUnicodeString`，余 1 B 也写一个 WCHAR；Dev90 `Volume.c:1598–1647` 把临时容量向下取偶，避免越界。

### Dev102 从初始化到实例发布

**按 Dev102 源码，先加载管理器。** `fltmgr` 是按需服务。客户导入它时，依赖装入路径查 `DllInitialize`，不能据此认定管理器的 `DriverEntry` 已执行。先走服务装入：`IopLoadDriver → IopInitializeDriverModule → DriverInit`（`boot/bootdata/hivesys.inf:2481–2485`、`ntoskrnl/mm/ARM3/sysldr.c:477–481,1276–1281,1347`、`fltmgr.spec:5–7`、`iomgr/driver.c:758–783,2225–2233,2263–2268,2303–2316`）。本节坐标均取 Dev102。

1. **管理器 `DriverEntry`** 初始化解附、上下文桶、FastFAT 控制设备登记和 CREATE 名称索引，建立帧、列表锁、配置读取线程及通用工作线程。建控制设备和符号链接，装派发、Fast I/O 和文件系统回调，建通信对象，登记文件系统通知。清设备初始化位后尝试回放已挂卷、异步引导 SET，最后才互锁发布 `RegistrationReady`。失败回滚在发布前，管理器常驻（`Interface.c:1525–1594,1668–1793`、`Filter.c:837–887`）。
2. **客户 `DriverEntry`** 备好回调所需状态，调 `FltRegisterFilter`，成功才用返回的过滤器调 `FltStartFiltering`；Start 返回前就要能接回调，失败则 `FltUnregisterFilter`。最小例取注册 `Flags=0`，`ContextRegistration=NULL`，两行 `{IRP_MJ_CREATE, 0, Pre, Post, NULL}`、`{IRP_MJ_OPERATION_END, 0, NULL, NULL, NULL}`。客户的成功注册、启动、实例发布和某次命中要分别核对。

#### 为什么这两行现在可以注册

`FltRegisterFilter` 先清有效的输出槽。必需参数为空返 `STATUS_INVALID_PARAMETER`；参数齐备但管理器尚未发布，读注册头前即返 `STATUS_FLT_NOT_INITIALIZED`（`Filter.c:537–544`）。余下各步要求稳定、可读的内核输入。

1. **头和操作行。** `0x0200 / 0x0202 / 0x0203` 的精确字节数为 i386 `48 / 56 / 60`、AMD64 `88 / 104 / 112`。短于本地 `0x0200` 报参数错；其他错长、未知版本、非零扩展回调、活动表带名称回调或注册 Flags 超出 `0x1` 均不支持。注册位 `0x1` 禁服务停止。操作表 NULL 或首主码即 END 仍走被动路径（`Filter.c:44–86,246–316`）。
2. **第一次验行。** 捕获对齐的操作表，逐行检查至完整 END，再筛选恰好一个 CREATE。pre、post 至少一个；保留字段非空、两回调全空、重复 CREATE 或 END 其余字段非零报参数错。操作 Flags 可组合 `0x1、0x2、0x8`；`0x4` 排除普通文件，未知位也不支持。分页、读写缓存跳过位不排除此处的普通打开。只在含 SET 时才问执行器；即使已就绪，SET、CLEANUP、CLOSE 和混合表也过不了筛选（`Filter.c:95–180,310–323`、`DiskLifecycle.c:4115–4141`）。
3. **管理器就绪。** `FltpActiveDispatchReady` 改查管理器仍用同一张、尺寸恰符的 Fast I/O 表，且 `FastIoDetachDevice` 非空。已装 CREATE 槽须等于实际挂接表的 `OrdinaryCreate`（`FltpCreate`），`FromParse`（`FltpCreateFromParse`）须非空。此处不探测内核版本，不取卷或实例，纯 CREATE 不等 SET 工作者。再检查上下文：只收 NULL，或受保护地读一次首个 `ContextType` 得 `FLT_CONTEXT_END` 后归空。实际类型或可捕获的读异常均返 `STATUS_NOT_SUPPORTED`，没有客户上下文槽（`Filter.c:182–224,320–341`、`VolumeDetach.c:34–76`）。
4. **第二次验行。** 两行共 `40 / 64` B，从捕获副本复制到非分页 `FLT_FILTER` 后、服务名和大写键前。逐行复验，核 END 位置、SET 记录、空上下文和单独 CREATE，才置 `Operations=Copy`、`SetOperation=NULL`。不重读客户表或重查派发。配置通过后，在同一列表锁下排除同驱动、同名、同高度冲突，安装卸载策略，交出过滤器并入链。冲突返 `STATUS_FLT_INSTANCE_ALTITUDE_COLLISION`，失败撤销视图并释放（`Filter.c:367–440,555–695`、`RegistrationConfig.inc:26–56,133–152`、`Unload.c:72–100`）。

#### 有了过滤器，何时才有实例

注册时按客户服务短名读 `Parameters\Instances`，仅找不到父键或路径时退到 `Instances`。`DefaultInstance` 指向唯一子键，子键里的 `Altitude` 是无冲突的数字高度，两值均为 REG_SZ。子键还须有 REG_DWORD `Flags`：**0 自动和手动，1 仅手动，2 仅自动，3 都禁**。高度合格但多子键、Flags 缺失或不合格，可能注册成功却没有 `DiskInstanceName`，活动 Start 返回 `STATUS_NOT_SUPPORTED`（`Registry.c:20–67`、`Filter.c:456–483,895–982`、`DiskLifecycle.c:139–231,824–844`）。

* **自动。** Start 在锁内先取已入链卷的引用快照，再给已配置过滤器分配 `DiskStartId`、置启动位。锁外逐卷尝试并重扫，单卷失败不改 Start 的成功结果。卷入链时截取 `LastStartId`；`OfferDiskVolume` 按高度给截止前已启动的自动过滤器提供卷，之后才转为 `DiskPublished`。后启动者由自己的快照覆盖。**零卷可启动，重复启动报 `STATUS_INVALID_PARAMETER`。** Setup 拒绝、尚在发布或扫描跳过时仍可能收不到打开（`Filter.c:732–743`、`DiskLifecycle.c:791–862,1434–1496,4544–4574`）。
* **手动。** 例如 Flags=1，Start 后用 `FltEnumerateVolumes` 取得已发布卷的引用，调 `FltAttachVolume(Filter, Volume, NULL, &Instance)`，也可指定默认名。启动前可得 `STATUS_FLT_FILTER_NOT_READY`，策略禁止则为 `STATUS_FLT_DO_NOT_ATTACH`。手动不重扫；已自动附加再挂同名会冲突。成功取得的卷和实例引用用完各调 `FltObjectDereference`（`Volume.c:165–216`、`DiskLifecycle.c:608–674,1000–1059`、`Object.c:42–82`）。
* **两路汇合。** `AttachOne` 预留槽、引用过滤器和卷，建 `CreateCalls`、`CreateOwners`、`CreateStartDone`，锁外调可选的 `InstanceSetup`。同意后复核父对象仍在才入两条链，卷上按高度降序排列（`DiskLifecycle.c:558–590,608–779`）。

**怎样找到既有卷。** 配套 Native ON 内核须在 FastFAT 成功挂载提交时记下 `NativeFatDisk`，管理器和客户可以后到。文件系统通知识别 `\FileSystem\Fastfat` 的磁盘控制设备。管理器初始化和自动 Start 才尝试枚举既有设备：限 PASSIVE、特殊 APC 可用、无顶层 IRP、不重入，设备数超过 1024 就放弃这轮（`volume.c:324–373,717–757,1254–1265`、`Interface.c:1494–1519,1771`、`DiskSource.c:35–97,129–147`、`NativeVolume.c:14–92`）。

取固定非热插拔本地 MBR/GPT 分区，限 SCSI、ATA、SAS、SATA，核当前 VPB 和裸 FastFAT 卷设备。私有只读开根、安装根流监视、独占直连并把栈深加一，关根后才允许激活。原生回放传 `MountCut=NULL`，`DiskSawMount` 为假。另一条 `DiscoverDisk` 挂载观察路径未接入；即便 `DiskSawMount` 为真，普通回调仍会被挡（`file.c:3773–3887`、`device.c:81–200`、`VolumeDetach.c:232–372`、`Interface.c:468–470,1682`、`DiskLifecycle.c:90–98,4321–4326,4492–4536`）。

可复核的顺序是**先挂合格卷，再加载管理器，注册、启动客户，确认卷已发布且实例在链，最后打开文件**。也可先注册，卷挂载后再自动 Start。零卷启动后才挂盘且无后续回放，或仅手动附加却错过初扫，都没有持续发现保证。

## 打开：原线程如何取回一个完成中的 IRP

`iomgr/file.c:IopParseDevice` 构造 CREATE 请求包（IRP），持文件对象（FO）和安全上下文。Dev90 从普通 `Interface.c:FltpCreate` 转 `CreateOwner.c:FltpDispatchOwnedCreate`。Dev97 起，目标配置下只在原解析的首次派发尝试接管。先分清两笔保护：解析器持有本次打开的 VPB 引用，帧另外保护选中的卷和实例。

**115 的 VPB 引用**。从原盘打开已挂载、未锁定卷上的普通文件，`IopParseDevice` 先给原设备计数加一，`IopCheckVpbMounted` 在锁内给当前 VPB 加一。`FatSetFileObject` 把同一 VPB 写入 FO，未再加数。若相关设备与派发目标相同，解析器也不换账。`FILE_OPEN` 正常缺叶时清 FO 的设备指针，退 FO、原设备和 VPB，不发 CLEANUP/CLOSE；成功则末柄清理不扣 VPB，删除 FO 时先扣 VPB 再发 CLOSE，通常在完成后才退原设备（115 `file.c:141–169,413,667–688,1121–1159,1266–1281,1423–1425,1476–1488,1539`、`volume.c:134–151`、`filobsup.c:126–162`）。

Dev90 `DiskLifecycle.c:3859–3885,4035–4160` 持共享锁由高到低选层。这里说的是选层：115 只看首行且要求零标志，其公开注册入口已拒绝活动表。Dev90 查到 CREATE 或 END，非分页打开可选 `SKIP_PAGING_IO`，跳过 `SKIP_NON_DASD_IO`。无订阅则透传。

### Dev102 普通打开的四种走法

取配套 Native FAT ON、已发布的既有卷和一个只登记普通 CREATE、上下文表为空的存活实例。设父目录存在、访问和共享允许、盘可写，无改参、取消、重入、换挂或拆卸，资源充足、客户正常交还、下层收到请求后恰完成一次。以下次数和结果均为 **Dev102 源码推演**。Windows FAT16 的[三层观察记录](WindowsIo.md#windows-客体实际记录了什么)另列。

以绝对本地路径、无模板的同步 `CreateFileW(…, OPEN_EXISTING, …)` 为例，普通选项转成 `NtCreateFile` 的 `FILE_OPEN` 和 `0x60`；`NtOpenFile` 也固定用 `FILE_OPEN`。`IoCreateFile → IopParseDevice` 只在首次普通解析尝试交给 `FromParse`。限原 UserMode 线程、PASSIVE、特殊 APC 可用、无顶层 IRP、余栈至少 `0x2000`，无相对 FO、EA 或设备提示。必有同步非警醒和非目录两位，只可另加顺序或随机提示。`CREATE_ALWAYS` 对应 `FILE_OVERWRITE_IF`，以及异步、重解析后的再派发，都不走此入口（`dll/win32/kernel32/client/file/create.c:90–107,128–178,276–304`、`file.c:351–456,1199–1206,4557–4583,4751–4773`）。

IOP 复核新 FO、原包、同一 VPB、独占相邻设备、路由大小和槽，才推进首槽。帧核 `DiskPublished`，锁内两遍按 CREATE 选层并取保护，重验原盘、Lower 和解析 VPB。普通磁盘 `FltpCreate` 或未选中时只透传一次；必需快照分配失败可本地失败。下表均为选中且准入的单层，post 只观察并返回 `FLT_POSTOP_FINISHED_PROCESSING`（`Interface.c:358–438`、`DiskLifecycle.c:4099–4174,4259–4450`、`CreateOwner.c:99–165,1249–1354,1480–1536,2614–2687,2733–2822`）。

| 本层决定 | pre / 原包下发 / post | 结果从哪里来 |
|---|---|---|
| 放行并观察：`FLT_PREOP_SUCCESS_WITH_CALLBACK` | `1 / 1 / 1` | post 取本层入参、原完成上下文和下层结果，失败也通知 |
| 只放行：`FLT_PREOP_SUCCESS_NO_CALLBACK` | `1 / 1 / 0` | 仍由帧截留并交回下层结果 |
| 只登记 post | `0 / 1 / 1` | 下行即订阅，回卷时 `CompletionContext=NULL` |
| 拒绝：填 `STATUS_ACCESS_DENIED / 0`，返回 `FLT_PREOP_COMPLETE`，上下文为空 | `1 / 0 / 0` | 不调用 FastFAT，跳过本层 post；多层时仍逆序通知已订阅的上层 |

放行时 `SendCreate` 复制下一栈位，`CaptureLower` 置事件并返回 `STATUS_MORE_PROCESSING_REQUIRED`。下层内联或先挂起，原线程都等事件、取整对结果、逆序调应收的 post。拒绝时直接用本地结果。两路都由原线程在未标挂的顶槽完成一次，IOP 走延迟收尾，解析器摘队并释放原包（`irp.c:1388–1457,1572–1586`、`file.c:1207–1286`）。

| 普通末叶 | `FILE_OPEN` | `FILE_CREATE` | `FILE_OPEN_IF` |
|---|---|---|---|
| 已有 | `STATUS_SUCCESS / FILE_OPENED (1)` | `STATUS_OBJECT_NAME_COLLISION` | `STATUS_SUCCESS / FILE_OPENED (1)` |
| 缺失 | `STATUS_OBJECT_NAME_NOT_FOUND / 0` | `STATUS_SUCCESS / FILE_CREATED (2)` | `STATUS_SUCCESS / FILE_CREATED (2)` |

表中是放行到 FastFAT 的结果。成功建柄后才向用户写柄、`Information` 和 `Status`。缺叶 OPEN 仍调已订阅的 post，`0` 是内核计数；解析器退 FO、原设备和 VPB。此错误和前述拒绝都不交新柄，不回写用户柄槽或 IOSB；警告另有写回分支（`fastfat/create.c:341–394,1790–1842,1947–1977,3350–3352,3710,4532–4533,4728–4736,6149–6150`、`file.c:1301–1341,3467–3503,3529–3570`）。

只有 CREATE 行时，不依赖 CLOSE 观察记录，也不订阅 CLEANUP/CLOSE；没有相应层时结束请求仍送往 FastFAT（`Interface.c:297–355`）。下面的双开对照解释这些内部路径，**Dev102 也不能公开登记那组结束行**。

### 同一文件的两次用户打开

从这里到“为何 post-CREATE 能先于句柄查名”之前均按累计 **Dev101** 推演。设用户两次用 `NtOpenFile` 以完整设备路径打开同一固定 FAT32 卷的 `\A.TXT`。文件已存在、非分页、支持缓存；访问 `FILE_READ_DATA | SYNCHRONIZE`，共享读、写、删除，`FILE_OPEN`，无相对 FO、EA、设备提示、重解析或取消。A 未关时独立打开 B，两者可共用 FCB（文件控制块），各有 FO 和 CCB（本次打开的控制块）。**Dev101 公开入口下，两次都可打开成功，客户操作回调均为零。**

为看出差别，按 Dev99 内部规则假设已有持续可选的实例：上下文表为空，只登记 CLEANUP 和 CLOSE 的 pre，均直接放行。全帧没有 CREATE 行，也未设柄槽。假定原线程、栈、挂载、资源、用户输出、末柄和删除检查均通过。下表只数这一个实例的回调，**Dev101 无法公开登记这组行**。

| 用户传入的打开选项 | 到 FastFAT 的结果 | pre-CLEANUP / pre-CLOSE |
|---|---|---|
| A：同步非警醒加 `FILE_NON_DIRECTORY_FILE`，`0x60`，顶槽 `0x01000060` | 首轮解析合格，内联返回 `STATUS_SUCCESS / FILE_OPENED`。保留原柄复制一柄，另持一份内核 FO 引用 | 首关 `0/0`，关剩下的柄累计 `1/0`，还末引用后 `1/1` |
| B：仅同步非警醒，`0x20`，顶槽 `0x01000020` | FastFAT 仍可打开普通文件。解析器因缺 `0x40` 走普通派发，事后看 FO 或设槽都补不出来源 | 关唯一柄、还尽引用后 `1/0`，仍向文件系统发普通 CLOSE |

核对 `file.c:354–365,4751–4773`、`fastfat/create.c:735–789,1391–1461,1790–1842,3693–3713,4728–4737`。若 `FILE_OPEN` 找不到末级文件，返回 `STATUS_OBJECT_NAME_NOT_FOUND`，没有成功打开可记。A 的下层若先挂起，结果还取决于有没有 CREATE 层。

### 谁负责第一次下发

1. **解析器先取引用。** `IopCheckVpbMounted` 给已挂载的原 VPB 加一；若由本轮挂载提交给出这一份，不重复加。此时还没有打开后的 FO。VPB 锁内核原盘和原块，引用 FastFAT 卷设备 `Lower`；另在 I/O 数据库锁下引用栈顶 `Frame`。裸卷同址也两取两还。五处早退或发送汇合（含等挂起完成）后先退 Frame 再退 Lower。稳定同归属成功时原 VPB 随 FO 保留；普通失败退原账，换归属另走重关联（`volume.c:76–150,339–369,746–758`、`file.c:351–384,808–837,848,928,942,1044,1178,1284–1286,1319–1345,1448–1464`）。
2. **进首槽前由 IOP 决定。** 限首次真实 UserMode 普通打开，OPEN/CREATE/OPEN_IF，必有 `0x20 | 0x40`，另外只容许顺序或随机访问提示。复核原线程、PASSIVE、特殊 APC 可用、无顶层 IRP、余栈至少 `0x2000`、空白 FO、内核 IOSB、安全上下文及未用首槽。零等待取 `DeviceLock` 查挂载，第三参 NULL 不增 VPB。再分别锁验原块、深度、双向独占直连和[路由表](#跨组件兼容性)。未进槽而拒绝，IOP 普通 `IoCallDriver` 一次（`file.c:390–457,1199–1206`、`volume.c:290–319`）。
3. **进槽后由帧负责。** `FromParse(Frame, Irp, File, Lower, ParseVpb)` 的第五参是原 VPB。调用即消费首发权，失败和 `STATUS_PENDING` 也不重发。`FltpCreateFromParse` 尝试激活，只在既有卷已发布、非 `DiskSawMount` 且未解附时尝试接管。拒接则帧跳栈向传入的 Lower 发一次。普通 `FltpCreate` 保留激活和转发，不再选层。Dev100 只把专用入口记录进程 ID 的格式从 `%lu` 改为 `%p`（`Interface.c:358–438`、`DiskLifecycle.c:90–99`）。通用转发的 `Interface.c:424` 仍用 `%lu` 打印 HANDLE，AMD64 有截断风险；可同样改用 `%p`。Dev101 的实编尝试在首个 `CL` 前已停止，这一风险来自源码检查。

### 零层只观察，有层才截留

`DiskLifecycle.c:4291–4443` 在共享锁内按高度扫两遍。`Count` 只数本次 CREATE 层；另有可选 CLOSE pre 且空白 FO 和绑定合格才置 `ObserveClose`。仅 CLEANUP 不置位。这个位只记打开时的需要，不保留 CLOSE 行或实例。两者皆无就透传。先取帧的 `DiskCreateOwners`，再分配非分页前缀和恰好 Count 层，每层另取实例 `CreateOwners`。

**分流前先绑定原 VPB。** `BindParsedCreate` 核帧扩展、当前槽、Lower 及解附状态。有层从首实例的卷取盘；零层仅凭观察位从受保护的 `Edge->DiskStorage` 取盘，不能读 `Layer[0]`。两路都要与边和原 FO 同盘。锁内比传入的 ParseVpb 与当前指针、RealDevice、挂载及禁用位、引用、Lower 和深度，只存原值 `ULONG_PTR`。同一卷设备换了 VPB 也拒绝，进入名字作用域时不重采。失配退快照再透传；纯观察取保护或分配失败也透传，必需层选择的非 `STATUS_NOT_FOUND` 错误则本地完成（`CreateOwner.c:1480–1536,2746–2786`、`fltmgrint.h:405–410`）。

**零层且要观察。** 发前见取消或进程不符，退前缀交帧转发。否则复制栈位，成功、失败、取消都调 `ObserveCreateCompletion`。下发后只由它释放前缀，即使早完，发送方也只交派发状态。`PendingReturned` 为真只向上标挂；否则限原线程、PASSIVE、精确成功才尝试记录。随后继续完成，无客户窗口、查名、post 或帧内等待。栈深 N 限 2–125，完成先回到 N，仍可取帧设备，最终到 N+2（`CreateOwner.c:2694–2731,2762–2778`、`irp.c:1388–1457`）。

**有层。** `CreateOwner.c:139–165,1249–1354,2417–2439,2614–2687,2780–2822` 另引请求进程并建立名字作用域。普通回调逐层另取 `CreateCalls`，未获准的 pre 跳过。列表锁不跨回调、下发或等待。

1. `Descend` 逐层浅拷贝入参，各层共用首槽回调数据（CBD）、参数块（IOPB）和回复锁。pre 标 Dirty 才提交合法的处置、属性、共享和分配大小修改，拒换 FO、实例、安全上下文或改低 24 位选项。决定后清 Dirty。
2. NO_CALLBACK 放行；WITH_CALLBACK 和直接 SYNCHRONIZE 留 post 与完成上下文，仅 post 行用 NULL。pre COMPLETE 只准本地失败。截停或拒绝改参仍逆序通知上层。
3. `SendCreate` 至多发一次。`CaptureLower` 置事件并返 `STATUS_MORE_PROCESSING_REQUIRED`，截住完成，不向顶槽标挂。内联或发后取消也等事件再读 I/O 状态块（IOSB）。只有实际下发并汇合才记真实成功结果和 FCB/CCB。
4. `RunPosts` 只导入一次终态。post 见本层入参副本和当前 IOSB。改结果无需 Dirty；仅 `NT_SUCCESS` 分类不变、未写 PENDING 且前后均非 `STATUS_REPARSE`、`STATUS_REPARSE_OBJECT` 才接纳，否则整对回滚。post 间保留 Dirty。
5. 若快照有观察位、最终结果和实包仍等于真实成功结果、FCB/CCB 未变，才再试记录。弹出作用域、退进程引用，原线程写回终态，调一次 `IoCompleteRequest` 续完原顶槽。逆还实例、释放快照，最后退帧保护（`DiskLifecycle.c:4164–4174`）。

**同样是下层先挂起、后来成功**：零层观察把挂起向上传，IOP 在等待前已把 `InlineSuccess` 记为假，等到成功也不能补记解析。此时 A 只有 `1/0`。若另有 CREATE 层放行，原线程截留后可向 IOP 返回精确成功；post 保持结果且其余条件齐备时 A 仍可 `1/1`。`file.c:1207–1226,1492–1501` 查的是顶层派发与最终结果。此例假设下层遵守挂起协议，不断言该文件一定挂起。

**客户挂起另算**：pre PENDING 和 post MORE 分别由 `FltCompletePendedPreOperation`、`FltCompletePendedPostOperation` 交还。按本轮 CBD、种类和窗口只收首答。回调退出、归还 `CreateCalls` 后，原线程在同锁下确认早答或在锁外等迟答；直接返回不采用抢先答复。同址跨轮迟答无法辨认。发前可本地取消；发后须等真实完成。取消位和退组都不能代答，失答可无限等。`IoCancelFileOpen` 另发清理（`CreateOwner.c:1108–1183,1269–1321,2669–2672`、`file.c:4396–4455`）。

**退役**：已有终态且失去普通准入，才等 `CreateStartDone`，调 `DrainCompletionNode` 一次。Dev58 起副本 `Flags=0xC0000`，`STATUS_FLT_POST_OPERATION_CLEANUP / 0`，线程空，无原包或 `Query`。第三参保留，第四参 `1`，不可挂起。Ctx 因状态跳过查名。已进普通 post 不补发；不在下层完成前主动排空。

### 为何 post-CREATE 能先于句柄查名

[CtxPreCreate](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L39-L143) 返回 WITH_CALLBACK。post 见 `NT_SUCCESS` 才用 `NORMALIZED | QUERY_DEFAULT` 查名，此时未置 `FO_HANDLE_CREATED`。

Dev101 `CreateOwner.c:2417–2487,2522–2594` 只认真实下层 `STATUS_SUCCESS` 且全宽 `Information` 为 `FILE_OPENED` 或 `FILE_CREATED`。核原线程、进程、实例、IRP、IOPB、双 IOSB、FO、FCB/CCB、挂载和取消。仅最内层未答的普通 post 可借，查名须原 CBD，禁止重借。可无柄 Get/Set FILE、STREAM、STREAMHANDLE，不开放按目标 Delete 或 Unsafe 查名。柄表依赖新导出 `FsRtlRosGetFatHandleListForCreate`。这些是每次调用的借用条件。Dev102 新准入的客户没有相应上下文登记，不能由查名资格推出能分配或安装 Ctx 的上下文。

同层暂改计数后恢复可再验；下一普通 post 开始时已接纳的结果若偏离原值，Dev101 `CreateOwner.c:2652–2654` 清 `OpenedForNames`。即使 `Information` 从 1 改为 2 再改回 1，也不恢复这项授权。

**历史误拒**：115 至 Dev56 普通 CREATE 为 `0x1 → 0x80001`。Dev57 据 Windows 和 FAT16 记录补 `SYSTEM_BUFFER`，无 EA 也为 `0x9 → 0x80009`，IRP 标志仍为 `0x884`。Dev63 共用 CBD 后，下层 post 留 Dirty，上层可见 `0x80080009`，精确比较误拒查名和三类借用。Dev64 仅在比较时屏蔽 bit 31（Dev90 `CreateOwner.c:2400`，Dev101 为 2465）。

### 规范名和缓冲区

115 `Misc.c` 的普通、Unsafe、目的名查询返 `STATUS_NOT_IMPLEMENTED`，Release 为空，Parse 只拆已有记录。开发版仍无目的名查询。

* `Misc.c:239–364` 只收 NORMALIZED 配 DEFAULT、CACHE_ONLY、FILESYSTEM_ONLY 或 ALWAYS_ALLOW_CACHE_LOOKUP，可加 DO_NOT_CACHE。无缓存，合格 CACHE_ONLY 报未命中；拒绝 CLEANUP、CLOSE 和排空副本。
* 稳定带柄打开走 `IoQueryFileInformation` 全栈。无柄 post 在原线程另建 IRP，排除会跳过的查询回调和名称提供者后直发 FastFAT。只查类 48，不走 `@218` 或类 9。115 的类 48 限于 Vista，类 9 可返回短名；开发版 SP1 调 `FatQueryNameInfo(..., TRUE, ...)`（`fileinfo.c:558–563`）。
* `InstanceContext.c:1805–2058` 先给 512 B，头 4 B 报卷内名全长 N。仅溢出且恰填满、N 偶数且大于 508、前缀和总长合法才按 `4+N` 重试一次；再溢出返 `STATUS_RETRY`。成功须实收 `4+N` 和绝对卷内名，拼卷设备名、复验后交独立分页对象，至多 65534 B，无尾零保证。取得和增引（`@221`）各配一次 Release。

`FltCheckAndGrowNameControl @222` 在 ON/OFF 均有。只为管理器登记的独占活对象扩容。另留 2 B，容量 254 B 时请求 252 不动、254 扩至 1024。失败保留原缓冲；请求 `0xffff` 报 `STATUS_NAME_TOO_LONG`，外部对象需扩容报参数错。尚未接入 `GenerateFileName`。

## 查到名字后，谁拥有哪一份状态

**以下为 Ctx 源码与槽位实现对照。** Dev102 的单行客户不能充当这个四行样例。[CtxPostCreate](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L175-L401) 先查找或创建 STREAM，锁内增 CreateCount、写名；再替换本 FO 的 STREAMHANDLE 并写名；最后以 `Name.Length - Stream.Length` 查找或创建 FILE，未调 Parse。退出逐项还引用，辅助失败不改 I/O 结果。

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

**截至 Dev102，生产 SET 仍透传**。115 `IopTryNativeReadSet` 只接普通 READ、SET Basic（40 B）和 EOF（8 B）；开发版增同目录单叶 `FileRenameInformation`（类 10），不含 Ex。以下三步的开发版坐标取 Dev90；Dev101 的生产转发位置见[三种改名](#三种改名谁把原包交回-iop)。

1. `NtSetInformationFile` 要求句柄有 `DELETE`，共享删除只解决共享冲突。`nativefatreadset.h:39–69` 核捕获的 1–255 个 WCHAR，无父目标、根句柄、斜杠、冒号、NUL、`.` 或 `..`，替换标志合法且一致。
2. I/O 管理器（IOP）持同步 FO 锁和引用，核原线程、顶槽、VPB 和直连，推进一层，调 `FromProducer(Frame, Irp, File, Lower, SourceMajor)`（`iofunc.c:28–145,3507–3515`）。交接后不重发。
3. 就绪 SET 经 `Interface.c:344–351 → ReadSetCompletion.c:366–372` 调 `FltpForwardReadSet(Lower, Irp, NULL)`，跳过当前栈位下传一次，无完成钩。后三参仅在转发或完成前有效。生产约定仅允许合格 CLEANUP/CLOSE 本地完成（`nativefatreadset.h:8–17`）。

**以下至“停在哪里，谁还持有请求”按 Dev90 私有代码推演，假定已有合格订阅和接手能力。** Dev91–94 的变化单列在后。限当次五参、原进程用户线程原栈、IOP 持锁的已建柄同步缓存文件、PASSIVE、APC 可用、无顶层 IRP。保活打开、挂载、直连关系、设备、原缓冲、替换目标及代码至各自末用或实际退栈。排除附着、重入、并发编辑、取消竞争和残留的下层使用。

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

### Dev91–94：普通改名下发后由谁收尾

本节行号取累计 **Dev94**，仍限上文同目录单叶和原 IOP 锁。`FltpOwnPublishedRename → FltpRunPublishedRename → FltpRunSetRename` 先预留常驻 System 工作者的唯一槽，再选层。`Filter.c:164–167,254–268` 仍拒活动注册；生产中匹配且就绪的 SET 经 `Interface.c:344–351 → ReadSetCompletion.c:366–372` 跳栈下传一次，不经过下列 pre、完成钩或 post。

#### Dev91：没有同步承诺，也没挂过 pre

例如高层 H.pre 直接 WITH，交上下文 c；低层 L 只登记 post。**原线程调 H.pre → 为 L 压入 NULL → 发给 FastFAT → 完成钩截留 → 工作者调 L.post(NULL)、H.post(c) → 恢复完成**。若只选中 L，也由原线程发、工作者回调，不进客户 pre。若后来某层要求同步或挂起，仍按最先发生的决定选线程。

1. 只续办本次 `Unsent / STATUS_NOT_SUPPORTED / Ordinary / Rejected`。复核已尝试到底、实备边界、逆链、原五参、打开、顶槽和余栈。直接 NO/WITH 的 IOSB 等异常在回滚前记下，后层改回也不能发。无欠项且实调过 NO 才能先退组还槽、直发并照交下层返回值；全跳不能直发（`DiskLifecycle.c:2177–2185,3671–3765,3793–3824`）。
2. 有普通 post 则清上下文别名、`Top` 和 `CancelByte`，撤原路。原线程标挂，`FltpSendRetainedSet` 复制下槽、装完成例程、发一次。`RetainedSetCompletion` 保存 **IRP 的 Status 和全宽 Information**，本次固定截停，置 Held、发布 `PostHeld`、唤醒工作者，返 `STATUS_MORE_PROCESSING_REQUIRED`。钩内不等、不调客户。原方只凭局部值交 `SetJoinPostPending → SetOwnerPostPending / STATUS_PENDING`，即使内联也不回看请求（`ReadSetCompletion.c:166–186,277–338,546–573`、`DiskLifecycle.c:3658–3662,3800–3813,3994–3998`）。
3. 工作者在 PASSIVE 直接进 `FltpContinueOrdinaryRename`。正常 post 用原 CBD 的 Thread、UserMode、本层输入和当前结果；实际线程已换。它可能在完成钩甚至下层派发返回前退组，须另证下层已停止使用包和缓冲、各方代码保活到退栈（`ReadSetCompletion.c:449–460`、`DiskLifecycle.c:3592–3663`）。

[Windows 的回调约定](WindowsIo.md#谁继续请求谁收到完成)允许普通 post 换线程、最高到 DISPATCH_LEVEL。据宿主 AMD64 `fltMgr.sys 10.0.26100.9974` 静态推演，同帧普通改名无同步承诺、无先行挂起且有普通 post 时，正常下发也装钩并返挂起，逆序通知；无同步承诺的 pre 挂起后可由交还者续办。这里两种移交共用指定工作者，且没有 Windows 跨帧暂停、恢复名称缓存的任务。Windows 客体（磁盘 `fltMgr.sys 10.0.26100.9278`）实测只覆盖观察器的同步 CREATE 回调。

#### Dev92：先排空 post，再交回完成权

调用处给定预期 `First` 状态，末检再与实际状态比对。要看谁持有哪份传输，不能从 `STATUS_PENDING`、空链或一次事件通知推断。

| 完成权归属 | 状态和传输 | 如何取得结果、消费原包 |
|---|---|---|
| 原线程 | `SetFirstClosed`，`Rename.Transfer` | 合法真错 COMPLETE 只还先前各层，未发、未标挂，直接完成一次。已承诺并实发则等派发返回和截留的 `Done`，导入结果，回卷后清顶槽挂位再 Resume。 |
| 承诺前首个 pre 挂起 | `SetFirstClosed`，`First.Pending` | 原方标挂发布。工作者真等首答、Join 成功才续 pre；拒绝只 Hold，不发，放行才 Send 一次并等派发返回和 `Done`。两路均保留挂位 Resume。 |
| 普通截留 | `SetFirstRetained`，`Ordinary.Transfer` | 原方已发。工作者只取截留结果，无首答 Join、后续 pre、同步层或 `Done` 等待。`Sent=0` 表示工作者没发；保留挂位 Resume，不重发。 |

上述三路中，实发才用 `FltpBeginSetPosts` 导入一次。正常 MORE 要等回调退出和唯一交还，早答也要 Join。沿 `PreviousPost` 逐头退完，未入链的同步义务也须结清。`RenamePostsDone` 后再验所有者、窗口已闭、作用域全退、无 Prepared 或链头；工作者另验指定线程、`SyncOwed=0`、Held 且 Lower 为空。完成或 Resume 成功返回即退组，最终 I/O 可以失败。逆还**全部**选择（含跳层和未走后缀），最后还 `DiskCreateOwners`，不再碰包。未发试退仍可拒绝（`DiskLifecycle.c:1543–1554,3098–3114,3242–3296,3347–3414,3585–3630`）。

普通截留可在复制 `Seed` 前就停在 `SeedStopped`，此时只认 `Ordinary.Transfer.Result`。工作者在 `FinalStopped` 尚未把终值写入传输记录；在 `ResumeStopped` 已更新 `Transfer->Result`，仍持包，尚未写回 IRP（`DiskLifecycle.c:3619–3626`、`ReadSetCompletion.c:255–270`）。旧 `Retained` 接手槽可空，与仍必需的 `SetFirstRetained` 分开。`Unsent`、`Stopped`、`Worker` 均须能真正接手，现无通用实现；等答、等完成或等 Start 时还没到 `Receive`，不能改作透传（`SetSnapshot.h:757–784`）。

#### Dev93–94：强制通知、摘链和 Start 分开判断

* **Dev93**：强制卸载在回调前置 `FLTFL_MANDATORY_UNLOAD_IN_PROGRESS`（1），已启动过滤器的 `Flags` 从 2 变 3。父过滤器和子实例仍在册时，已有同步 post 在 2、3 都可另借 `SetOwners` 正常调用；普通层借 `SetCalls`。已获准的头即使到调用时 Start 已返回，仍走正常路径，不改作清理。单有强制位不能证明已注销或已标删（`Unload.c:165–171,213–230,271–283`、`DiskLifecycle.c:2657–2695`）。每种位宽的有限模型中，**Dev93** 使原先因强制位被拒的 77 个同步准入点改走正常路径。在准入后各个合法时刻插入一次调用，共得 754 种时序，每条只调一次。
* **Dev94**：仅私有 lower-pre 回卷。父已置 `Base` 排空位、移出已注册过滤器链表，选中的子仍在链且未标删，这段间隔也允许等；子已同时标 `INSFL_DELETING` 和 Base 排空时，父仍在册或已摘均可。保留选择，不加短借用，锁外只等**本实例** `CreateStartDone`。Start 回调返回或为空才置位。等后复核线程、文件和栈，锁内再核原快照、未认领的同一头、保存视图、SET 行、卷、子双标及事件。解锁才认领，用隔离副本调 post，第三参保留原上下文，第四参为 1。须直接返回 FINISHED、成功弹出作用域并通过后验才退头。别的实例先通知、借用失败、撤卷或已停住均不能补调（`DiskLifecycle.c:2633–2653,2802–2837,2883–2923`）。

[Windows 宿主注销](WindowsIo.md#正常卸载强制卸载与注销)也分开强制位、父排空和子标删，按普通或强制原因 2、4 逐实例拆，可在下层完成前清理合格节点。这里到安全回卷点才处理；父批先逐个 Start 再逐个 Complete，手动先摘走的实例由摘走者负责。Complete 仍等本次选择，不能反等它。Build 前须保证退役线程、Base 借用者和前序 Start 能独立推进，不依赖原 FO 解锁或同一执行槽（`DiskLifecycle.c:383–406,826–878,914–940,960–1011`）。

**能调 post 仍未必能查名或查取消。** 专用查名仍限原线程常规直接同步层、非警醒、下层精确成功、未采到取消且结果和视图持续相符；强制位也会挡查名。`FltIsIoCanceled` 只准派发已返且真等到 `Done` 的原线程实发正常 post（含续发）或首挂 Send 的非同步正常 post，在本轮期限内读取消字节。普通截留、本地拒绝、Hold 和清理均无这两项权限（`InstanceContext.c:1641–1651,1732–1765`、`SetSnapshot.h:397–417`）。

### 三种改名，谁把原包交回 IOP

以下行号取累计 **Dev101**。生产 SET 在 `Interface.c:345–354` 仍跳栈透传。下表限定私有入口、单层、无改参、无 pre 挂起，打开、直连和完成协议稳定，各项复核通过。只有第一行是 Ctx 的改名决定。`FltpRunSetRename` 对 NO、WITH 和仅 post 都可先返回 `Unsent / STATUS_NOT_SUPPORTED / Ordinary / Rejected`，须由紧邻的外层继续判断，不能把这个状态交给用户。

| 本次决定 | 谁下发，谁最后接触原包 | 谁释放选择和请求记录 |
|---|---|---|
| 直接 `SYNCHRONIZE` | 余层复核至 `SendReady`，原线程从 `DiskLifecycle.c:3426` 发一次。钩置 `Done` 截停；派发已返且实际等得 `WAIT_0`，才取整对结果并调 post，内联也要等 | 末检通过，原线程清顶槽挂位、Resume 一次，退组还槽、释放外块。`Released → SetOwnerConsumed` 照交终值，含错误（`:3444–3453,4071–4074`、`ReadSetCompletion.c:49–131`） |
| 实调过且全为 NO，无 post | 原线程先退组、还槽，趁 IOP 两份设备引用仍在，跳栈直发一次。调用下层即末用，无钩、不补完 | 原方只再释放独立外块。`SetOwnerForwarded` 照交下层返回值，含挂起；全跳过不算（`DiskLifecycle.c:3751–3803,3854–3863,4047–4054`） |
| WITH 或仅 post | 原线程先标顶槽挂起再下发。钩存整对结果、置 Held、发布后截停。原方只凭局部值交 `SetOwnerPostPending / STATUS_PENDING`，不再看包或 Request | System 工作者无需等派发返回或 `Done`。还完 post、末验 FO 和缓冲后，以 `Ordinary.Transfer` 保留挂位 Resume 一次，退组、释放外块，返回后还槽（`DiskLifecycle.c:3631–3670,3839–3852,3892–3909`、`ReadSetCompletion.c:255–338,449–460`） |

直接 COMPLETE 真错且末检通过则零下发：只还先前欠项，原线程本地完成一次、零 Resume，再退组。单层拒绝自身没有 post。首个 pre 挂起另用 `First.Pending`。只有 `SetOwnerReturnInputs` 才把首发权交回；停在 Unsent、Stopped 或 Worker 仍缺实际接手者（`DiskLifecycle.c:3259–3275,3386–3399,4002–4088`、`SetSnapshot.h:757–789`）。

**三种寿命分开算（Dev99 的 3A80 复核，坐标取 Dev101）。** `IopTryNativeReadSet` 交给 `FromProducer` 的五参中，末项是 `SourceMajor`。只有原生产者的当次首发能交这五参；Busy、栈形和保存的主码不能重建这次调用。派发一返就退 Frame、Lower；选择另保设备，退组时还进程、线程和各层 `SetOwners`，最后还 `DiskCreateOwners`。FO 和发送缓冲是借用，名字副本只供比对。Resume 后管理器不能再访问原包或缓冲；工作者甚至可在派发返回前恢复完成（`iofunc.c:94–145,3507–3515`、`DiskLifecycle.c:1582–1594,1701–1756,1829–1874,1984–2013,3145–3153`）。

IOP 负责释放系统缓冲、IRP 和随包的 FO 引用。非挂起由系统服务直接收尾；挂起由原线程内核 APC 完成，服务等 FO 事件取终值。原线程最后才解 Busy 并退锁所持的另一份 FO 引用；工作者不接锁，不另扣打开时的 VPB（`iofunc.c:3267–3299,3347–3401,3536–3629`、`irp.c:328–359,474–575,1571–1637`、`internal/io_x.h:12–45`）。

在上述稳定路径，截留者独占尚未交还的原包，无须另引 FO、另扣 VPB、复制发送缓冲或延长 IOP 的设备引用。工作者可先于派发返回恢复完成，原线程也可能在工作者退组前解锁。置事件、还槽均不能证明下层已退栈。若另排 FastFAT 的 FSP，完成后仍可用卷设备取溢出队列；要覆盖撤卷竞争，FastFAT 须保住该设备至末次访问，另证 oplock、重排和取消都已结束（`fastfat/fileinfo.c:928–959,997–1023,3430–3442`、`fspdisp.c:83–105,239–242,381–443,452–482`）。

因此接入 SET 还须修订 `nativefatreadset.h:8–17` 的首发约定，落实未发、截留与工作者停点的接手、取消仲裁和独立进展。不能仅把 `Interface.c:352` 换成私有调用，或按返回码决定重发。

### 本地完成能证明改名吗

**不能。** 累计 Dev102 的 `DiskLifecycle.c:3233–3255` 仍要求原始真错。另有独立候选 `SetLocalComplete.patch`（546C，基于 Dev94，复核 952F），只放宽私有首段直接完成，未并入 Dev102。下列行号取该候选后像，仍限原五参、同目录单叶类 10、同步缓存文件、原线程和稳定挂载。

* **准许开始回卷。** 实际 pre 直接 `COMPLETE / NULL`，无同步承诺、挂答或抢答，保存规整前的 `DirectComplete`。原请求及视图须复验，原始状态和全宽计数须与当前 CBD 相同。原有合法 `NT_ERROR` 之外，唯一新增的是 `STATUS_SUCCESS / 0`，还要求先前普通层没有被记录的编辑、完成层关联对象和输入完整。成功带非零计数、警告、`PENDING`、`REPARSE`、−1 均不因此获准。先前改动即便回滚，`OrdinaryChanged` 仍可挡住成功；仅凭两个零也无法证明客户写过终态（`CreateOwner.c:1879–1917`、`DiskLifecycle.c:2175–2214,2776–2796,3146–3224`）。
* **还清后才消费。** 例如 `WITH(X) → 仅 post → COMPLETE`，不走更低层，依次调第 1 层 `(NULL)`、第 0 层 `(X)`，跳过完成层。普通 post 可改整对结果；三个非法值 `0x103 / 0x104 / 0xFFFFFFFF` 令该轮整对回滚。清理副本不能改共享结果。全数交还且末检通过，才用最后有效整对在原线程 `IoCompleteRequest` 一次。原 SET 零下发、零 Begin、零 Resume；没有向 FastFAT 提交改名。资格失败留 `Unsent`，回卷或末检失败可留 `LocalStopped`，即使 `Posts=Done` 也可能尚未消费，不能重调、改作透传或把内部停点当终值（`DiskLifecycle.c:2558–2613,2841–3040,3226–3303,3349–3368,4025–4056`、`ReadSetCompletion.c:145–162`）。
* **区分末槽错误记录和向下发包。** FltMgr 未为下发复制、布置下一栈位。IOP 的 `IofCompleteRequest` 却会在 `!NT_SUCCESS` 且代码变化时，给当前槽和末槽置 `SL_ERROR_RETURNED`，并写 `LastStackPtr->Parameters.Others.Argument4`，警告也可触发。它另从各槽的 `SL_PENDING_RETURNED` 重取挂位。此处顶槽未挂，`0x830` 不含 `IRP_INPUT_OPERATION`，内核终错仍可保留全宽计数。`NtSetInformationFile` 直接做一次延迟收尾：原生同步 FO、用户区稳定可写时，非 `NT_ERROR`（含警告）写用户 IOSB 并通知 FO；即时真错不写用户终值、不置 FO 事件或更新 `FinalStatus`（`irp.c:377–389,432–436,515–575,1373–1410,1572–1586`、`iofunc.c:3595–3629`）。

此处的成功只表示客户给出的结果。既无实发成功所需的专用查名和取消查询资格，也未实现 Windows 名称缓存的暂停、清除和恢复。参见 [Windows 对成功截停的检查](WindowsIo.md#成功截停改名与-verifier)；不能用本地返回值证明磁盘名称、缓存或 Verifier 结果。

### 同一取消错误，为什么等句柄的结果不同

**3458 对照（ReactOS 静态）**。同目录类 10 改名，同步非警醒 FO，句柄有 `DELETE`、`SYNCHRONIZE`。设终态 `STATUS_CANCELLED / 0`，原线程和 APC 正常、用户区稳定，无其他事件操作。`IoCancelIrp` 置 `Cancel` 并尝试交给取消例程，不能据此认领完成权或断定终态。仅假设某层未发、已解除取消例程且有独占完成权，才由它写原 IRP、调一次 `IoCompleteRequest` 并返回同一错误；生产 SET 没有这项本地例外。

`NtSetInformationFile` 先清 `FO->Event`。下列两路系统调用均返 `0xC0000120`，**用户 IOSB 两项均保留原值**，例如仍为 `0x11223344 / 37`。原句柄有效，随即用 `NtWaitForSingleObject(h, FALSE, &zero)` 作零超时等待：

| 最外层交给 IOP 的结果 | 谁收尾 | FO 与等待结果 |
|---|---|---|
| 同值错误，顶槽未标挂；含内联完成或截留后清位恢复 | 延迟完成，系统服务直接调 `IopCompleteRequest` | 不写 `FinalStatus`，事件仍清，`STATUS_TIMEOUT`（`0x102`） |
| `STATUS_PENDING`，顶槽标挂；完成可早于派发返回 | 原线程的内核 APC 写 `FinalStatus` 后置事件，服务等 FO 取终值 | 事件有信号，`STATUS_WAIT_0`（0） |

`IsIrpSynchronous` 认 `IRP_SYNCHRONOUS_API` 或 FO 的 `FO_SYNCHRONOUS_IO`；本包 `0x830` 靠后者（115 `internal/io.h:130–133`，Dev90 为 `131–134`）。异步 FO 对照：服务另设前者，真挂起后等局部事件，从内核 IOSB 复制错误和零，不置 FO 事件；即时错误仍不写用户结果（Dev90 `iofunc.c:3348–3361,3537–3629`、`irp.c:377–389,521–549,1133–1171,1397–1455,1572–1637`）。

解锁只清 Busy、有等待者才发 `Lock`，并退 FO 引用（`internal/io_x.h:36–45`）。文件类型把 `Event` 偏移存入 `DefaultObject`，句柄等待核 `SYNCHRONIZE` 后按偏移等这个完成事件（`iomgr.c:312–328`、`oblife.c:1316–1333`、`obwait.c:397–425`、`ke/wait.c:501–523`）。不能靠无限等句柄补取即时错误。

## 清理和关闭：句柄、文件对象和流何时结束

[CtxPreCleanup 和 CtxPreClose](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L405-L645) 只取已有 STREAM，锁内增加 CleanupCount、CloseCount，释放引用并返回 NO_CALLBACK。以下有关结束回调和提前完成的分析以已有相应订阅为前提，Dev102 的 CREATE 准入没有开放这些行。

1. **末柄**：115 由 `IopCloseFile` 发 CLEANUP。开发版（Native ON、内核 SP4）中，对象管理器核实 `ExDestroyHandle` 成功、递减前进程和系统句柄数均为 1、对象类型和关闭过程匹配后，直接把非零的 `HandleEntryDestroyed` 传给 `IopCloseFileWithSource`（`ntoskrnl/ob/obhandle.c:650–661`）。包装函数 `IopCloseFile` 传 `FALSE`。建柄回滚、删除补送或仅见 `FO_HANDLE_CREATED` 均不足。持 FO 锁交接，无需柄槽；仅加锁返回 `STATUS_SUCCESS` 才配对解锁。
2. **末引用**：`IopDeleteFile` 扣 VPB 引用后发 CLOSE。115 下层完成后清 FO 表，开发版可提前摘槽，容器留到完成后。
3. **拆流**：FastFAT 可延迟关闭。`FatDeleteFcb` 才调 `FsRtlTeardownPerStreamContexts`（`strucsup.c:2055`），余下 STREAM 和模拟 FILE 脱链，载荷等末引用释放。

### 没有客户柄槽，怎样证明是这次打开

Dev90 依靠无柄 post 首建 FO 上下文容器（FOCX），解析和删除都要看见非空柄表。**Dev98 起，打开记录独立于客户槽。** 以下取累计 Dev101。零层完成观察、有层 post 后的观察，或合法未答 post-CREATE 中首次建表，都须有真实下层打开。FsRtl 再核原线程和进程、原顶槽、安全上下文、无柄真 FO、缓存和段指针、支持过滤的非分页文件流头、无取消及取消例程。只认精确 `STATUS_SUCCESS` 和全宽 `Information` 为 `FILE_OPENED`（1）或 `FILE_CREATED`（2）。观察失败不改 I/O 结果，也不抹去先前已发布的记录（`fsrtl/filtrctx.c:187–333`、`CreateOwner.c:2547–2567,2694–2714,2790–2801`）。

| 时点 | OPENED / CREATED，十六进制 | 检查与变化（下列 `filtrctx.c` 在 `ntoskrnl/fsrtl`） |
|---|---|---|
| 无柄首建 | `01 / 02` | 非分页 FOCX 先填原盘、VPB、FCB、CCB 四个指针值和结果，再以比较交换（CAS）发布 `ContextOnly`，输家释放自己的分配。空表自带 FO 持有的一份表引用，不增 FO、VPB 或客户引用。晚建的零记录不能补种（`filtrctx.c:24–61,67–138`） |
| 原解析确认 | `05 / 06` | 首轮、同 FO、原设备及 VPB 仍匹配，最终归属未换、顶层和 IOSB 精确成功、结果一致且未清理，才从原值 CAS 加 `04`（`file.c:1448–1502`、`filtrctx.c:342–414`） |
| 输出全部完成 | `0D / 0E` | 真建柄后依次写出柄、Information、Status，三写全成且状态匹配才加 `08`。探测、部分写入和 `FO_HANDLE_CREATED` 都不足，不拿可能复用的柄值回查（`file.c:3529–3568`、`filtrctx.c:419–430`） |
| 真末柄 | `1D / 1E` | 同进程保留源柄复制 A，仍是同一 FO，首关递减前 `2/2` 不记。真销柄且递减前 `1/1`、进程非空、同步锁精确成功、尚未清理才加 `10`（`ob/obhandle.c:650–668,807–817,2697–2770`、`file.c:2727–2739,2841–2855`、`filtrctx.c:433–439`） |
| 末引用删除 | `00` | 指针计数为零、已清理、四项身份仍符，才可将恰为 `1D` 或 `1E` 的记录一次 CAS 清零。不重引待删 FO，不再读已复用的柄计数。随后路由否决也不重试（`file.c:1712–1726`、`filtrctx.c:355–378,444–463`） |

`04` 后的输出和末柄可交换，先关会经过 `15 / 16`。**CLEANUP 不要求 FOCX 或输出位；CLOSE 不要求曾调 pre-CLEANUP。** 输出不全可只见前者；若清理走普通路径但 FastFAT 已置 `FO_CLEANUP_COMPLETE`，其余条件齐备仍可见后者。额外 FO 引用只推迟删除。

两次结束都先从原 VPB 取盘、Lower 和栈顶的独立设备引用。CLOSE 在 `file.c:1899` 准备，`1902` 已扣该 FO 的 VPB 引用，`1915` 才试首发。之后从所持盘检查当前挂载，仍需其他引用，不沿旧 VPB 寻卷。两次各自复核深度、直连、路由，等下层挂起完成再还设备（`file.c:1632–1674,1749–1812,1894–1922,1952–1972,2888–2921`）。

**结束 pre**：Dev55 起有专路。累计 Dev101 `Interface.c:298–343` 至多 APC_LEVEL 接收，仅 PASSIVE 按当时的实例重新选层并逐层准入。先拒未知位，再跳过 `SKIP_NON_DASD_IO`。其余只准 pre，带 post 或同类上下文有多个尺寸则拒整批（`DiskLifecycle.c:4259–4283,4453–4488`）。共享 CBD `Flags=1`，保留原线程、模式、IOSB 和栈标志，参数清零。先弹本层作用域、退执行保护，再处理 PENDING 首答；取消不能代答。

专用 CLOSE 在 pre 和交还结束后、转发或本地完成前尝试摘本 FO 各实例的柄槽，无层也尝试。与实例退役竞争时仅摘得者归还，锁外排 `ReturnWork`。CLEANUP 和普通 CLOSE 透传不做这次早摘；原 CLOSE 完成后 FsRtl 退余槽和 FO 的表引用。只有 COMPLETE、空上下文、`STATUS_SUCCESS / 0` 可截停，跳过 FastFAT 后的责任见下（Dev101 `CreateOwner.c:1552–1702`、`InstanceContext.c:2845–2903`、`filtrctx.c:478–543`）。

**Dev61** 起，真实末柄 pre-CLEANUP 或删除 pre-CLOSE 中，原线程最内层未答窗口可对本层实例、原 FO 调 `FltGetStreamContext`。前后验流头、FCB/CCB、挂载和窗口，命中另得引用。删除期不循已扣引用的 VPB 找卷。挂起等待无借用，不授予 Set、Delete 或查名。

**Dev70** 把 `@158/@162` 接到同一窗口（`InstanceContext.c:832–851,2540–2602,2904–2907`）。命中原 FO 后只走专路。PASSIVE、特殊 APC 可用、无顶层 IRP 时只试一次独占 `FilterListLock`；验当前层、打开、清理位和窗口，在自旋锁外读一次 `Flags2 & 0x02` 后复验。锁忙或失配返 FALSE，不回退、不发包。结果仅为布尔值。须排除未登记重入。Ctx 实际调 Get，未直接调支持查询。

**Dev99 增加 pre-CLOSE 的 `FltGetStreamHandleContext @164 / #138`。** 取累计 Dev101，回到 A 和 B。若 A 正在关闭，当前线程最内层已登记作用域的私有主码为 CLOSE、`OriginalFile` 就是 A，查 A 只能走专路。须在本实例尚未答复的 pre 内，PASSIVE、特殊 APC 可用、无顶层 IRP。锁内核进程、卷、清理位、FCB/CCB 和流头，`Create=FALSE` 只借现表。命中和正常缺失都复验窗口。命中增一份客户引用，须 `FltReleaseContext`；上例空表返回 `STATUS_NOT_FOUND`、NULL，零增引。错层、已答或失准都不回落到普通路径（`CreateOwner.c:1422–1445`、`InstanceContext.c:2542–2573,2912–2998,3148–3156`）。

复制柄仍指 A。**独立打开的 B 即使同流，也按 B 自己的打开、实例、卷和柄槽检查**；无柄 B 须有自己的真实 post-CREATE。改写公开目标不能改变 A 的分流。未给 Set、Delete、其他线程或挂答等待期新增权限。仍须排除未登记的同线程普通内核 APC 重入：其 NormalRoutine 可在 PASSIVE 看见外层窗口（`InstanceContext.c:2749–2759,2999–3068`、`ke/apc.c:422–434`）。

### FastFAT 收不到结束请求时会漏掉什么

* 普通文件的 `FatCommonCleanup` 解本 FO 和请求进程的字节锁，按条件更新目录项、截断或执行删除，减 `UncleanCount`，撤缓存映射和共享登记，处理 oplock，置 `FO_CLEANUP_COMPLETE`。CCB 和打开计数留给 CLOSE（`cleanup.c:680–738,747–950,979–1079`）。
* `FatCommonClose` 才减 FCB 的 `OpenCount`、VCB 的 `OpenFileCount` 及适用的只读数，释放 CCB，最后一次关闭可删 FCB。`FatFsdClose` 可把 CCB 内的关闭记录排队，随即完成 IRP。队列中的工作由 `FatFspClose` 执行，IRP 完成时计数可能还未扣回（`close.c:220–294,500–509,1093–1131`）。

[Windows 宿主静态路径](WindowsIo.md#同一文件的两次打开何时撤掉上下文)在 RVA `8520` 按 FO 和实例取已有 STREAMHANDLE，放行或提前完成都摘本帧本 FO 的柄槽；其他 FO 和已有引用另计。项目 Dev90 的结束窗口只证实 STREAM，Dev99 才补上述柄查询。若客户提前 COMPLETE，Dev101 `Interface.c:310–325` 的摘槽及成功完成不代办上述 FastFAT 工作。截住 CLEANUP 还会缺清理位，使专用 CLOSE 不合格；已置 `FO_HANDLE_CREATED` 时删除路径不补发 CLEANUP，仍会走普通 CLOSE。截住 CLOSE 则连 FastFAT 的排队机会也没有（Dev90 `file.c:1559–1563,1703–1707,1736–1759`）。这些责任如何补齐仍未解决。

## 实例拆卸时，哪些请求仍能继续

手动控制请求和内核调用都走 `FltDetachVolume`。无 `InstanceQueryTeardown` 返 `STATUS_FLT_DO_NOT_DETACH`。询问借 Base，锁外通知，获准且成功摘链才拆。转工作线程也等事件。[Windows 宿主](WindowsIo.md) 的内核入口不等工作项完成。

标删、摘链后停止准入。Dev56 在 TeardownStart 前等调用，可挡住同批其他 Start。Dev62 起活动实例按下列次序退役（`DiskLifecycle.c:320–405,839–858,1474–1489`）：

1. 等 Base，调可选 TeardownStart，置 `CreateStartDone`。已准入回调可能尚未进入客户。被动实例仍在 Start 前等 Calls。
2. 同批先发完 Start，撤卷另等 `Edge->DiskCreateOwners`，批间无全局顺序。
3. 等 `CreateCalls`、`SetCalls`、`CreateOwners`、`SetOwners`，再通知 TeardownComplete。仅有 SET 行才等 SET 保护。再等通用工作、还所有者引用。

115 被动路径在 Start 前清流和柄。Dev90 内部路径中的合格活动实例在 Complete 后仍可有引用；末引用才清剩余关联和父对象引用。注销等保护归零后清操作表和高度视图，内嵌行随过滤器最后一个指针引用释放（`Filter.c:629–656`）。快照不能阻止撤边或重挂。

**执行器另有寿命**。这里的管理器没有 `DriverUnload`，未接 Stop。私有 Stop 遇空槽自行唤醒，遇占槽由最后归还者唤醒，须等线程退出、关柄成功才撤驱动引用，不能重启。回交或 Start 依赖同一槽、原 FO 解锁或等待线程时可无限等待。事件置位不证明发信者已退栈（`ReadSetCompletion.c:427–473,507–513`）。

### Dev102 注销时谁在等

1. 客户可直接 `FltUnregisterFilter`，无需卸载回调。首个注销者标记过滤器排空、移出注册链，锁内把剩余实例标删摘链，锁外先通知整批 TeardownStart，再逐实例 Complete。已获准的调用可跨 Start；未获准的 pre 跳过。已有结果且欠 post、却失去普通准入时，等本实例 `CreateStartDone`，仅发一次独立 DRAINING 清理副本，保留完成上下文，不能编辑正常结果或再挂起（`Unload.c:129–179`、`DiskLifecycle.c:382–454,868–916,4099–4112`、`CreateOwner.c:2599–2645`）。
2. Complete 前等 `CreateCalls` 和 `CreateOwners`。原线程回卷、完成顶槽后逆还各层，最后还绑定保护。通用工作结束、末个实例指针归还后才释放双亲。过滤器等 rundown 结束才清操作视图，按卸载状态恢复策略并置 `Unregistered`。回调等自身注销、挂起不交还或客户持实例引用等注销，都可能无法前进（`CreateOwner.c:2790–2822`、`DiskLifecycle.c:266–334,4164–4174`、`Filter.c:700–728`）。
3. **手动拆实例和卸载另判。** 手动拆须 `InstanceQueryTeardown` 同意。按需经 `NtLoadDriver` 装入、无设备和 `AddDevice` 的文件系统客户，`FltUnloadFilter` 无卸载回调或回调成功却不注销时返 `STATUS_FLT_DO_NOT_DETACH`，回调也可否决。服务停止桥要求有回调且注册位 `0x1` 未置；强制通知不接受否决，必要时补注销（`DiskLifecycle.c:919–982`、`Unload.c:72–100,213–334,365–404`）。对照 [Windows 的逐实例注销](WindowsIo.md#正常卸载强制卸载与注销)。

### 换了 VPB，旧卷何时才删

以下按 **115**。`FatCheckForDismount` 对好卷且 `Force=FALSE` 直接返回 FALSE。显式 `FSCTL_DISMOUNT_VOLUME` 成功时，先刷新，给卷打开记 `CCB_FLAG_COMPLETE_DISMOUNT`，再标坏卷。该打开的 CLEANUP 传 TRUE，此时打开数仍含自己，只尝试把原盘切到备用 VPB，返回 FALSE。旧 VCB 和已有 FO 仍指旧块。卷 CLOSE 才扣直接打开数和总打开数。符合条件的顶层 CLOSE 撤掉临时加的一笔后传 FALSE 复查（`fsctrl.c:3800–3830`、`cleanup.c:462–468`、`close.c:975,1004–1008,1193–1262`）。

1. **换块可早于拆卷。** 在 VPB 锁内查 `OpenFileCount=0` 且旧 VPB 引用数等于 `ResidualOpenCount`。条件未齐时，只有强制检查会尝试换块，两路都不拆卷。条件齐备时，两路都调用 `FatSwapVpb`（已换则不再换），清旧块的挂载、锁定和直接写入许可位，保留 `DeviceObject` 供 CLOSE 回送。锁外拆内部流，处理本卷排队的 CLOSE。
2. **删除另查两项计数。** 再入锁，旧 VPB 引用和 `InternalOpenCount` 都归零才清旧块的 `DeviceObject`，锁外删 VCB、调 `IoDeleteDevice`，返回 TRUE。FALSE 仍留 VCB，已换块或已做的清理不回滚（`strucsup.c:2730–2839,2884–3017`）。

释放根目录内部 FO 后，直到 `FatDeleteVcb → FatDeleteFcb(RootDcb)` 才拆根流上下文。观察项仍在时，`FreeRootWatch` 触发解附：`IoDetachDevice → 排 RetireFrame → 置 Detached`，只等解附，不等实例退完（`strucsup.c:684–768,895,2055`、`VolumeDetach.c:108–141,175–202`）。

**累计 Dev101：在途打开挡住哪一步。** 设只有虚拟卷流和根目录内部流各一份残余引用，`ResidualOpenCount=2`。A 单独解析后原 VPB 计数为 3，成功后 `OpenFileCount=1`。CLEANUP 不减两数；删除 FO 先扣 VPB，真正执行 `FatCommonClose` 才扣打开数。计数不齐时，普通拆卷检查返回 FALSE 留待复查。好卷非强制更早返回，关最后一个文件不会自动卸卷（`strucsup.c:476–493,2884–3017`、`cachesup.c:894–927`、`create.c:4796–4802`、`close.c:224–294,1093–1097,1204–1263`）。

1. **FastFAT 拆流。** 通过第一道计数检查后，依次处理虚拟卷流、EA 和根目录内部 FO，排空延迟关闭。`strucsup.c:727` 拆的是虚拟卷头。通过删除检查后，旧 VPB 按标志甚至可先释放；到 `895 → 2055` 删除根 DCB 才撤根观察项。FsRtl 锁内摘项，放锁后回调（`strucsup.c:717–767,827–895`、`fsrtl/filtrctx.c:866–895`）。
2. **先断设备连接。** `FreeRootWatch` 与独立解附可争先。首个置 `Detaching` 者直接或交线程执行 `IoDetachDevice`，清路由并断双向链，排 `RetireFrame`，置 `Detached`。根回调只等这个事件；返回后 FastFAT 可清零 VCB、请求删除 Lower，工作项可与之并行（`VolumeDetach.c:125–154,192–217`、`device.c:1399–1419`、`strucsup.c:981,2980–2987`）。
3. **工作项退卷。** 置 `DiskClosed`，等发布保护 `DiskAdmission`，标卷排空，摘卷、卷上下文和剩余实例。全批 Start → 等 `DiskCreateOwners` → 逐实例等调用和持有者再 Complete → 还卷上下文、等卷保护 → 退卷和绑定引用，最后请求删除 Frame。注销可先摘走实例；零层观察不会留住原 CLOSE 实例（`DiskLifecycle.c:382–455,884–916,1499–1538,4585–4598`）。

[Windows 宿主静态对照](WindowsIo.md#卷设备脱离时谁拆实例)：原因 8 的卷清理在 RVA `757C5` 争排空权。取得者先逐实例拆并等卷保护；已置位者退引用退出该函数。回到设备清理函数，有下层才解附，再请求删除本层设备。宿主还可提前清理合格完成节点；这里的 CREATE 须等实际回卷。

**还有两项未证。** 强制断开或主动失效能先换块，同介质重挂又能复用旧 VCB/VPB。设备引用只保对象存储，各次比较相等不能证明跨 pre、等待和发送一直是同一次挂载。还缺换挂前协调在途请求的保证。另一路若由 FastFAT 排入 FSP，CREATE 完成后仍可能用原卷设备取溢出队列；须保到最后一次访问，并核 oplock、重排和取消都已退出（`fsctrl.c:1510–1564,3800–3830,4477–4540`、`workque.c:222,260–262`、`fspdisp.c:83–105,153–156,381–443,452–482`）。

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

Dev64 的生成查询持 Base，可挡住 TeardownStart。Dev65 起按操作表选保护（`Volume.c:873–928`）：被动借 Base，Start 前等齐；非空且首项非 END 借 `CreateOwners`，Start 可先到，Complete 前等齐。Dev90 的活动路径仍受注册限制；Dev102 可登记的活动行仅限普通 CREATE。类 48 和手动裁决另走原路径。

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

Dev68 增加 `FltOpenVolume(Instance, VolumeHandle, VolumeFileObject)`（`@224 / #177`）。OFF 通过基础检查后返不支持。截至 Dev101，公开注册只能得到被动实例。开卷要求实例已发布，下方各层也须被动（`Object.c:573–696`、`Volume.c:1005–1159`、`VolumeName.c:113–139`）。

1. 先清可用输出。柄槽必填，FO 槽可选，须独立可写。PASSIVE、APC 可用，排除顶层 IRP、待验证设备和同过滤器重入，余栈至少 `0x2000`。卷 `Flags & 1` 非零返参数错。另持 Base、Edge、存储栈顶和 Lower。
2. 用 `\Device\HarddiskVolume` 加十进制卷号，向 `IoCreateFileSpecifyDeviceObjectHint` 提示真实 FastFAT 卷设备。访问 `0x100180`、共享 `7`、`FILE_OPEN`、选项 `0x20`。属性 `0x640` 比 Windows 的 `0x240` 多强制访问检查。空剩余名经 `FatOpenVolume` 建 `UserVolumeOpen`。
3. 核内核柄、精确授权、创建和 IOSB 双成功、`FILE_OPENED`、卷 FO 和原挂载才交付。失败退引用、关私柄；只取柄时内部还临时 FO。保护不随柄转交。客户关柄一次，若取 FO 再 `ObDereferenceObject` 一次。

内联扩展使内核提前结束共享记账。本次权限子集无读写删占用，首开须有合法空表。复核无法冻结重挂，预检后遇 `VPB_LOCKED` 仍有设备计数未配对风险。普通 `FltCreateFile[Ex]` 仍拒卷。

### Dev102 下层实例为何挡住开卷

设同卷高处是被动实例 P，下方新挂只登记 CREATE 的 A。P 原先能开卷，现调 `FltOpenVolume` 可在创建卷柄前返回 `STATUS_NOT_SUPPORTED`，**A 即使只有 post 也一样**。`FltQueryVolumeInformation` 先开临时卷柄，因而也会在查询前失败。即使 P 自身的操作表未变，也会受到影响。

一般查询检查允许下方有 CREATE。带设备提示的开卷却会在该次打开的整个寿命内跳过本帧，`FltpSnapshotVolumeOpen` 要求以下全被动。另用卷 FO 做六参查询时 `ForQuery=TRUE`，才额外检查发起实例自身。依赖前两项的 P 可放到所有活动层下方或另用卷，保留防绕过检查。纯被动组合未发现这项新增拒绝（Dev102 `Volume.c:648–707,728–751,1057–1085`、`Object.c:573–579,609–617,673–696,705–715`、`InstanceContext.c:1357`）。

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

**私有布局**（i386 / AMD64）：Dev56 到 Dev64 的 ON `SET_REPLY` 虽仍为 92 / 168 B，锁偏移已变。SET 层组含头上限 64 KiB，可容 809 / 475 层，快照另计。Dev79 引入 `CompleteStatus` 时 `FLTP_SET_PRE_RUN`、`FLTP_SET_RENAME_RUN` 为 120 / 216、144 / 264 B；Dev90 静算分别为 136 / 248、160 / 296 B。发布记录从 Dev85 的 208 / 360 B 增至 Dev88–90 的 216 / 368 B，Dev90 连尾部工作者接手指针共 220 / 376 B。Dev91–94 推算发布记录为 268 / 464 B，含尾指针为 272 / 472 B。私有头及使用者须同版。

**Dev97 的路由表和设备扩展**（累计 Dev101，默认对齐，以下均为 i386 / AMD64 字节数）。`ROS_FAT_PARSE_ROUTE` 的首成员 `ReadSet` 保留 `Ordinary / FromProducer` 两指针，仍供 READ、SET、CLEANUP、CLOSE 使用；尾加 `OrdinaryCreate / FromParse`，表由 8 / 16 增至 16 / 32。设备扩展 `EXTENDED_DEVOBJ_EXTENSION` 在原空隙偏移 62 / 114 放 `USHORT NativeFatRouteBytes`，原表指针偏移 64 / 120、扩展大小 68 / 128 不变（`nativefatreadset.h:19–61`、`sdk/include/ndk/iotypes.h:1090–1136`）。

附着前写长度和首成员地址，失败或解附清指针。新核只在指针有效且长度恰符时读尾；指定旧帧的空隙原为零，新核走普通派发，旧帧仍可能有旧行为。旧核只认前缀，配新帧不会走新解析入口。长度不协商 FOCX 语义，须配套重建。解析和打开记录两端限同宽 MSVC、有符号 `char`，排除 clang、Intel、ARM64EC；帧 SP1、核 SP4。不能由单个执行器宏推出全部条件（`VolumeDetach.c:33–67`、`device.c:1411–1415`、`file.c:433–455`、`nativefathandle.h:4–15`）。

## 如何复验，什么才算通过

**仅限 115**：按[构建说明](../README.md#build-and-check) 在独立检出依次核 verify、Configure、Build、MakeISO。Win32、x64 分开；仅 Configure 接受 `--native-fat`。OFF 须不定义 `FLTMGR_NATIVE_FAT_VOLUME`，定义为 0 仍算 ON。`DLL_EXPORT_VERSION=0x600` 只选导出级。内核、驱动、私有头和导入库不可混装。

115 四版各 125 名、218 槽、93 洞。OEM ISO 已构建并安装到桌面。每架构 `@218` 宿主桩的用例/委托/复制数（OFF `1441/0/0`、ON `2937/2180/722`）取自源码断言，运行不输出统计。

### 开发版证据

**原包静审发现的编译阻断**。Dev90 的 `FLTP_REPLY_SET` 只在 `CreateOwner.c:66` 定义为 2。Dev85 `CreateOwner.c:64` 的同一宏已被 Dev85 `DiskLifecycle.c:2884` 用于首段拒绝检查；Dev90 `DiskLifecycle.c:3107,3550` 用于首段拒绝和全 NO 直发检查。`CMakeLists.txt:11–16,54–59` 将两者分作不同编译单元，共享头没有该定义。目标配置启用 `FLTP_SET_SYNC_LOWER_PRE` 时，后一个编译单元看不到该宏。这是源码检查结果，未取得这些版本的编译器诊断。

Dev85 的独立最小修正 D17C（结果树 `baf38f1e2fbdb35598f1a178640bce67e3bc83aa`）只把 `#define FLTP_REPLY_SET    2` 从 `CreateOwner.c:64` 移到共享头 `SetSnapshot.h:72`，未改动 Dev85 和 Dev90 原包，也未重跑 OEM。

**Dev90 源码重放的范围**。基于 `a0d177cac3b2025e0e26ae5dc8742c446800d568` 的 115，限首次 x64 Debug 原生 FAT 配置成功后、首次 Build 前的独立副本。保留配置、锁文件、原 Series 和 010。该副本只用于隔离还原、静核与逆撤。各版的编译记录另列。

Dev90 源码包以根目录的 `series` 为唯一重放顺序，逐项对照同目录的 `trees.tsv`。第 1 至 90 件各用一次，63 后紧接 64，不叠加分支、子序列或归档件。逐件核路径、双侧 LF blob、绝对坐标、上下文、增删和前后树。仅从已核连续末态逆撤。LF、CRLF 各正逆 90 件，34 文件、219 段、819 块，末树 `9f6ba1f114bd9e0f9e5e37e3bd8027a039ee831e`。

Dev91–94 在 Dev90 后依次接 99B4 的 `SetOrdinaryPost.patch`、`SetRenameRetire.patch` 和 8F14 的 `SetPostNotify.patch`、`SetPostFilter.patch`，末树 `d94bd04c5c33fd8d65ea7cae3bc5d81ecc7f8fba`。Dev91 自行把宏移到 `SetSnapshot.h:75`（Dev94 为 78），不叠加 D17C。**Dev94 只有源码证据。**

Dev95–99 按序为 `CreateNoContext`、`EndNoContext`、`CreateParseProducer`、`CloseOpenRecord`、`CloseHandleGetV2`，Dev99 根 `2136cf1f048d5abefaf6f486461231ae6633db60`。再接 `CreateLogPtr`（Dev100）、`RegCreateRows`（Dev101）。从指定 115 源文件按 `series` 复核 101 件，36 个变动文件、249 段、965 块，LF、CRLF 各正逆还原。`FLTP_REPLY_SET` 仍在 `SetSnapshot.h:78`，未叠 D17C。

**Dev101 实编尝试：0/92。** 外层 Job 在构建入口的 `outer_job(1)` 检查时已有额外 PID，检查结果为 STOP，尚未调用 `CL`。额外进程身份未定，不能据此判断源码能否编译。没有这轮的对象、链接、装载或客测结论。

**Dev102 的源码范围。** 以 1B65 复核的实际树为准：Dev101 `6b8fc6a81f65160afb3f54320c47367ac8834821` 原样加 `CreateReady.patch`（0BB3），得到 `efcdef663c726b9b41da1fd44e1ddb975842bf43`。只改 `Filter.c` 和 `VolumeDetach.c`，6 块，+52/−2；累计 102 件、36 文件、251 段、971 块。树号引自该记录，逐件复核涉及的文件和两处后像。原补丁在其他基线的试叠次序和行号不适用于此树。

**Dev102 普通 CREATE 的源码条件。** Native FAT 默认仍为 OFF。启用这条路径要求同树同宽、配置一致的原生 MSVC i386 或 AMD64、默认有符号 `char`，管理器 SP1、内核 SP4，排除 `/J`、clang、Intel 和 ARM64EC。`FLTP_SET_FIRST_EXECUTOR` 包含操作捕获，另须帧端 `ROS_FAT_PARSE_FRAME` 和内核端 `ROS_FAT_PARSE_KERNEL` 配套（根 `CMakeLists.txt:68–74,258–273`、管理器 `CMakeLists.txt:11–31,54–59`、`ReadSetCompletion.h:225–229`、`nativefatreadset.h:36–61`、`ntoskrnl/ntos.cmake:12`）。在这些条件下，可以从源码追踪公开注册、普通打开和注销。对象编译的范围见[Dev102 编译记录](#dev102-管理器的对象编译)；历史对象和余栈推算只适用于各自版本。

**私有 SET 路径的时序勘误**。静审以源码为准：仅 post 在归还调用保护前入链；首挂层的早答不能早于本层准入。等待首答时只数已入链各层。例如仅 post、WITH、挂起、同步四层，等第三层首答时只欠第 1、0 层（从 0 编号），第四层尚未进入。有限模型不证明实际调度或等待一定结束。

**退役模型勘误（D29B，每种位宽）**：卷 `Base.Flags=0x04000001` 已满足 `VolumeLeaving`，Dev93 手动拆卸复核也拒绝，故可调用样例由 17 改为 16，Dev94 仍为 0。父批和手动查询落败后归父批两例中，准入时仅同伴已通知各有 8 种；只要求同伴先于本实例通知则分别有 21、25 种。

**早期导出数（静算）。** `fltmgr.spec:202–208` 依次增 `@224/225/226`。Dev68、Dev69、Dev78 的 `0x502` 名数为 122、123、124，`0x600` 为 137、138、139；Dev79–90 沿用 Dev78，保留旧号。

**Dev64 的管理器对象记录**：四组 MSVC `/c` 共 92 次（含 4 个 PCH）均返 0，250 条警告。两组 ON 核过 Dirty 比较。`0x600` 各组有 135/136 个定义，缺 `FltGetRoutineAddress` 生成表。未含内核、FastFAT、链接、装载或客户运行。

**Dev68 与正式 115 的 OEM 构建记录**。Dev68 的 Build 中，只确认 `devenv.com` 返回 `4294967295`，未见 `built.json` 或 ISO。旧日志不足以确定原因。随后在正式 115 的独立副本上执行 Configure（x64 Debug，Native FAT ON），根命令和监督程序均返回 `0`，Job 自然归空。事后核实，2,515 个 `.rule` 都是 24 B 的 CMake 占位文件，创建和最后写入时间均在 2001 年，元数据变更时间均在该次配置期间。另有一个进程未能辨认，一个工具映像也缺少当时的文件绑定记录。外部验收结果仍为 **STOP**，未进入 Dev85 修正版的 Build。

### Dev102 管理器的对象编译

**2026-12-30，原始 Dev102 的四组 MSVC Debug 编译均完成。** 源码树为 `efcdef663c726b9b41da1fd44e1ddb975842bf43`，只对 FltMgr 运行 `CL /c`。四组均用 `NTDDI_VERSION=NTDDI_WS03SP1`、`DBG=1`、`DLL_EXPORT_VERSION=0x600`。ON 定义 `FLTMGR_NATIVE_FAT_VOLUME`，OFF 不定义。每次调用都返回 0，合计生成 **92 个 COFF 对象和 4 个预编译头（PCH）**。

| 架构 | Native FAT | 成功 / 调用 | OBJ | PCH | 包含行 / 逐次去重后合计 | C4100 | C4152 | C4201 | C4324 | 警告合计 |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| i386 | ON | 24/24 | 24 | 1 | 204 / 166 | 18 | 3 | 4 | 2 | 27 |
| i386 | OFF | 22/22 | 22 | 1 | 172 / 136 | 18 | 3 | 4 | 2 | 27 |
| AMD64 | ON | 24/24 | 24 | 1 | 200 / 166 | 18 | 3 | 4 | 73 | 98 |
| AMD64 | OFF | 22/22 | 22 | 1 | 168 / 136 | 18 | 3 | 4 | 73 | 98 |
| 合计 | | 92/92 | 92 | 4 | 744 / 604 | 72 | 12 | 16 | 150 | 250 |

**哪些代码进了编译。** 每组创建 PCH 的一次 `/Yc` 已计入调用数，其余共 88 次 `/Yu` 使用各自组的 PCH。每组都编译 `Filter.c` 和 `VolumeDetach.c`；ON 比 OFF 多编 `ReadSetCompletion.c` 和 `NativeVolume.c`。两组 ON 的 `CreateOwner.c`、`DiskLifecycle.c` 都能编译，`FLTP_REPLY_SET` 的共享定义在 `SetSnapshot.h:78`，没有另叠 D17C。

**头文件怎样计数。** `/showIncludes` 共列 744 行，在每次调用内按路径去重再相加为 604。四组创建 PCH 时都读到 `sdk/include/ndk/iotypes.h`，仅两组 ON 经该头第 28 行读到 `nativefatreadset.h`。该头第 2 行有 `#pragma once`，`Filter.c:26–29` 在 ON 下再次包含它时，跟踪中没有重复列出。

**警告仍有 250 条。** 按原始诊断逐次计数。C4100 是 `Dispatch.c`、`Lib.c`、`Messaging.c` 的未引用参数；C4152 是 `Unload.c:84,99,193` 的函数指针与数据指针转换；C4201 来自 `ntdef.h` 的匿名结构或联合。C4324 提示对齐填充，四组都有 `InstanceContext.c:91,98`，两组 AMD64 还各有 71 条来自头文件。四次编译 `Interface.c` 均未报出第 424 行的格式问题；该行仍用 `%lu` 打印 HANDLE，AMD64 的截断风险仍在。

**证据止于对象编译。** 输入记录含 301 个文件和 90 个目录，共 391 项。供编译的源码和头文件按架构各准备 128 份（各含 9 份生成文件），共 256 份。没有编译生成单元 `RoutineAddress.c`，不能由对象数推定 `FltGetRoutineAddress` 或整张导出表已可用。该批未编内核、FastFAT 或客户，未联合链接、加载或运行。普通 CREATE 的注册、回调、用户结果和注销仍须用同版组件验证。

### Dev85+D17C 的实编和余栈

**以下对象只属 Dev85+D17C 旁支的管理器**。1D36 同批 MSVC Debug `/c`（28D3 复核，WS03 SP1，`0x600`）：i386、AMD64 各 ON 24 次、OFF 22 次，含四次 PCH，92/92 正常退出 0。无错误，250 条既有警告（i386 每组 27 条，AMD64 每组 98 条）。两组 ON 的 `FltpFirstDenyOwner` 均实际比较 `ReplyKind` 与 2。每组 139 个声明中 138 个有对象定义，缺生成单元的 `FltGetRoutineAddress`。未编内核、FastFAT 或 Ctx，未链接、装载或客测。

**03E2 取同批两组 ON 对象推算相对余栈**（以下行号只属 Dev85+D17C，数值依次 i386 / AMD64）。限原线程单层直接同步、正常回卷，栈低界和共同调用帧不变，各阶段返回后恢复栈指针。设低界为 L，`IoGetRemainingStackSize` 的样本为局部变量地址 `&End` 减 L。以 `ReadSetCompletion.c:18` 的 Prepare 样本为基准：

| `IoGetRemainingStackSize` 测点 | 比 Prepare 多出的字节 |
|---|---:|
| Build 前 `CreateOwner.c:2151` | 140 / 256 |
| 首 pre 前 `CreateOwner.c:1837` | 28 / 64 |
| 提交前 `DiskLifecycle.c:2415` | 160 / 192 |
| 正常 post 前 `DiskLifecycle.c:2669` | 16 / 48 |

Prepare 样本达到 `0x2000` 即覆盖表中后续检查。若只在 Build 前判断，样本至少要 `0x208C / 0x2100`。提交到 post 两宽都再深 144 B，单看提交处的 `0x2000` 不够。

* 查名从 `FltGetFileNameInformation` 入口到最深测点 `InstanceContext.c:1840` 再深 612 / 1200 B。设 X 是各架构上 SET 客户 post 入口至查名 API 入口的净栈下降量，Prepare 至少需 `0x2258 + X / 0x2440 + X` 才覆盖三处查名检查；i386 缺客户对象，X 仍未知。
* 首挂工作者另用一条栈。若槽目标和栈深关系稳定，启动样本 `ReadSetCompletion.c:443` 要 `0x2140 / 0x2240` 才覆盖到普通 post。此树尚无 Dev91 普通截留的完整调用链。上述差值不预留栈空间，无法给出现场余量、下层及回调峰值；Dev94 须用同版对象重算。

#### 微软原版 Ctx 的 AMD64 回调

BD14 核对了用微软原版 Ctx 源码实编的四个 AMD64 WDM Release 对象（545B，WDK `10.0.22621.0`，MSVC `/c`）。从回调入口到目标入口，按仍在栈上的帧和每次 CALL 的 8 B 返回地址计算。两个 post 各有一处指向 `FltGetFileNameInformation` 的重定位，均传原 CBD 和 `0x101`。

* `CtxPostSetInfo` 要求 CBD 状态和 `FltGetInstanceContext` 的返回值都满足 `NT_SUCCESS`。取实例已退栈，查名时 RSP 净降 **104 + 8 = 112 B**（`operations.obj` 第 9 节 `+0x59`）。
* `CtxPostCreate` 只看 CBD 状态是否满足 `NT_SUCCESS` 就尝试查名，净降 **120 + 8 = 128 B**（第 8 节 `+0x48`）。
* `CtxPreCleanup` 和 `CtxPreClose` 均不查名。两者经 `CtxFindOrCreateStreamContext` 只取已有流，到 `FltGetStreamContext` 入口各降 **56 + 8 + 72 + 8 = 144 B**；退回后直接释放引用时到 `FltReleaseContext` 入口各降 64 B。

**与 Dev85+D17C 的 AMD64 Debug ON 对象合算**。假定回调槽与 API 都按预期绑定、ABI 相符、中间没有额外存活帧，同一栈、低界和祖先帧稳定，各次正常退栈。此时 SET 的 **X = 112 B**。下表只算原线程单层直接同步改名和正常无柄 post-CREATE。须仍在本层未答窗口，原对象、视图和下层成功结果有效，非警醒、未取消，PASSIVE、APC 可用、无顶层 IRP 或重入。三处查名样本各要求至少 `0x2000`，表中下降量均从本行起点算起。

| 路径与起点 | 首检 | 构造查询前 `InstanceContext.c:1894` | 类 48 IRP 下发前 `InstanceContext.c:1840` | 起点所需余栈 |
|---|---:|---:|---:|---:|
| SET：Prepare 样本（`ReadSetCompletion.c:18`） | `InstanceContext.c:2172`，464 B | 912 B | 1200 B | **`0x24B0`** |
| CREATE：`CtxPostCreate` 入口、序言前的 `RSP − L` | `CreateOwner.c:2480`，464 B | 1072 B | 1360 B | **`0x2550`** |

**post 已返回，名字也可能没更新。** 例如 SET 的 Prepare 恰有 `0x2000`，正常 post 前仍有 `0x2030`，但查名首检只剩 `0x1E30`，返回 `STATUS_FLT_INVALID_NAME_REQUEST`。两个 post 查名失败都跳过后续上下文操作，释放已取引用，仍返回 `FLT_POSTOP_FINISHED_PROCESSING`，不改 I/O 结果。即使查名成功，后续分配或写名仍可能失败，更新也可能只做了一部分。

这些下限只覆盖指定测点。CREATE 入口值是推算，现场没有在该处采样。两批对象未一起链接或运行，结果不外推到工作者、Dev90–102 或 Windows。宿主 Windows 的静态路径另有可配置的 `CallbackStackSwapThreshold`（初值 `0x3000`），低于阈值时尝试扩栈；实际阈值和分支未测。

### Dev56 首次 x64 Debug OEM 整编为何停下

版本沿用旧记录，未独核。OEM 投影已写 `media.json`；`cmd` 自然退出 `1`，双流为空，无 `built.json`。VS、MSBuild 或编译器是否启动不明，不能把 `1` 当 VS 退出码或归因于源码。停在 Build，未补标记或进入 MakeISO，**原因未定**。合成校准只证明采集方式影响双流可见性、子退出 `23` 可被父进程转为 `1`，不能解释原失败。

### 仍需运行验证

* **Dev102 普通 CREATE**：先补齐生成单元，配套构建内核、FastFAT、管理器和单行客户，核对导入、链接与加载。再分开记录注册、Start、卷发布、Setup 和实例高度。用已有叶和缺叶分别核放行、拒绝和仅 post 的次数，另记实发、完成、用户输出和注销等待。对照零卷后挂、手动附加、默认 OFF，以及[高处被动实例开卷](#dev102-下层实例为何挡住开卷)。
* **查询**：分记五参、六参、自有 CBD 的状态、计数、实际写入和尾部。测短缓冲、奇数、超限、错长、撤卷、复用、重复发送和卷 FO 类别限制。有限模型不能代替实测。
* **原版 Ctx**：115 缺导入名，可能在 `DriverEntry` 前失败。Dev102 仍拒其混合操作表；下列 Ctx 用例还要求相应注册、派发和退出路径开放。依次核链接、导入、装载、注册和实例发布。[旧客体记录](ImplementationStrategy.md) 和 COFF 均不能代替验证。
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
