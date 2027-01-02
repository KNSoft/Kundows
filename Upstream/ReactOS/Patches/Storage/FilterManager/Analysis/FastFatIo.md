# FastFAT 上的 Filter Manager：从一次打开到最后一次关闭

打开 `\d\a.txt`，同目录改名为 `b.txt` 后关闭。按微软 Ctx 源码，若改名、查名和上下文操作都成功，流和本次打开记新名，文件上下文保留原有记录。**原版 Ctx 未运行。** 下文按样例追踪上下文。开发版的注册和收包示例另用受控的观察客户。

* **正式线止于 [115](../Development/Reviews/115-FileStandardQuery.md)**。缺 `FltGetFileContext`、`FltSetFileContext` 两个导入名。下文的 Dev 号指隔离开发版，未合入正式线。
* **沿一次打开读。** [返柄后谁还持有文件对象](#单开返柄后谁还持有文件对象) → [原包实际下发后的成功与重名](#dev117-的一次成功和一次重名) → [单开时的名字和引用](#单开时怎样核对-ctx-的记录) → [末柄清理与最终关闭](#清理和关闭句柄文件对象和流何时结束)。中途若[显式卸卷](#显式卸卷后旧文件还能改名吗)，先分清哪一个请求到了文件系统。
* **改名先看入口。** 可选原型到 Dev128 仍把生产 SET 透传，[私有入口](#dev111-的私有改名入口)没有生产调用方。它还要求有人能接手未发、已停和工作线程上的请求。先看 [Dev118 本地完成](#dev118-首挂成功后哪些层收到-post)、[Dev119 下发条件](#dev119-原包带取消位怎样下发)、[Dev120 原线程查名](#dev120-真实完成后在原线程查名)和 [Dev121 预约归还](#预约归还与原包消费)。再看[准备前取消](#dev122-第一次准备前谁还能下发)、[只标脏的同步改名](#dev123-只标脏再直接要求同步)、[承诺后未发](#dev123-答应同步后仍未发出的改名)、[直接拒绝](#dev124-标脏后直接拒绝改名)和 [Dev125 的调用次序](#dev125-同步改名何时少一层调用)。重名后看 [Dev126 由谁释放请求](#dev126-重名后谁释放请求外块)，首挂后看 [Dev127 的早答和晚答](#dev127-首挂拒绝时谁完成原包)。
* **哪些客户可以登记。** 同版 Native FAT ON 下，Dev102 开始接受[单独普通 CREATE](#dev102-从初始化到实例发布) 和空上下文，见[打开的四种走法](#dev102-普通打开的四种走法)。Dev104、105 补[关闭记录的来源](#哪些打开能留下关闭记录)，Dev106 接受有条件的结束 pre，Dev107 再接受[四类定长上下文](#dev106-和-dev107-怎样登记两张表)。[Dev128 能识别含 SET 的组合](#dev128-为什么仍拒绝原版-ctx)，仍拒绝原版 Ctx 的整张表。默认 OFF 仍拒绝活动表。
* **证据范围。** Dev108–128 的私有改名路径和各旁支均按源码推演，未实测 ReactOS SET。Dev127、Dev128 只做了给定条件下的静态核对；没有 Dev125–128 的编译、运行或功能验收结论。对照 [Windows 宿主静态路径](WindowsIo.md#取消位会阻止改名下发吗)时，另看[客体实际记录](WindowsIo.md#windows-客体实际记录了什么)：只观察了 CREATE。

**行号读法。** 登记讲到 Dev128。改名从原 Dev111 讲到 Dev127，旁支各用自己的行号，最后回看早期机制。Dev115 与正式 115 分属两条线。未另标版本的开发版行为和行号沿用 Dev90；[开发版证据](#开发版证据)列明适用范围。行号从 1 起，路径相对 ReactOS `Source`，管理器在 `drivers/filters/fltmgr`，FastFAT 在 `drivers/filesystems/fastfat`，内核在 `ntoskrnl`（`file.c`、`iofunc.c`、`irp.c`、`volume.c` 在 `io/iomgr`），原生私有头在 `sdk/include/reactos/drivers`。`@` 为项目导出序号，`#` 为 [Windows 序号](WindowsIo.md)。

## 先有卷和实例，才有可选的层

Native FAT 默认 **OFF**：可管理被动过滤器，不发布原生卷。下文原生路径限 ON、同版 MSVC i386 / AMD64、默认有符号 `char`、FltMgr 和 FastFAT 精确 WS03 SP1、配套内核 SP4。只考虑稳定挂载的本地固定非热插拔分区，单帧独占直连。

115 `Interface.c:DriverEntry` 登记文件系统通知，`DiskSource.c` 记控制设备。`NativeVolume.c:ReplayVolume` 只读开根，核存储设备、卷设备和卷参数块（VPB）。`VolumeDetach.c` 直连，`DiskLifecycle.c` 发布卷并提供实例，根流的 FsRtl 上下文通知撤销。入口和允许自动附加的 Start 扫描已挂卷，不保证持续发现或截住触发挂载的首个 CREATE。

Ctx 的[操作和上下文表][tables]为 CREATE、SET 登记 pre/post，为 CLEANUP、CLOSE 只登记 pre，四个操作的 Flags 均为 `0x01`（跳过分页 I/O）。四类定长上下文的 Flags 均为 0，共用清理函数 `CtxContextCleanup`。[DriverEntry](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/CtxInit.c#L273-L291) 先注册再 Start，启动失败则注销。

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

[CtxInstanceSetup](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/CtxInit.c#L754-L885) 申请非分页 INSTANCE，先探长再取卷名（`CtxInit.c:775,811`，`FltGetVolumeName`，项目预测 `@17`，Windows `#152`）。KEEP 成功后仍须还分配引用。长度不含 NUL，成功也写非空第三参。115 `Volume.c:821–865` 调 `RtlCopyUnicodeString`，余 1 B 也写一个 WCHAR；Dev90 `Volume.c:1598–1647` 把临时容量向下取偶，避免越界。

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

### Dev106 和 Dev107 怎样登记两张表

**先验操作表。** 配套 Native FAT ON 下，Dev106 保留单独普通 CREATE；也可登记 CLEANUP、CLOSE 中的一项或两项，只许 pre，至少一项能选中，可带合格 CREATE。主码不能重复，末尾须有完整 END。操作 Flags 中的 `0x04` 排除普通文件：`CLEANUP(04) + CLOSE(01)` 只选 CLOSE；`CREATE(01) + CLEANUP(04)` 整表拒绝，跳过的行仍占一行。此版活动上下文只收 NULL 或首项 END。

捕获时和核对非分页副本时都查实际派发。即使只订 CLOSE，也要有同一张 Fast I/O 表、解附函数和完整的 CREATE 路由。对能选中的结束行，另核 `FromProducer` 及相应普通槽。注册后仍须 Start、成功附加，发包时按本卷在链实例重选（Dev106 `Filter.c:96–233,314–340,372–400`、`VolumeDetach.c:43–62`、`DiskLifecycle.c:130–233,749–863,4257–4285,4318–4343`）。

**Dev107 再验上下文表。** 仍可为空；非空只取 [INSTANCE、FILE、STREAM、STREAMHANDLE](#查到名字后谁拥有哪一份状态) 的任意子集。每行指定的载荷净长为 1–65535 B，Flags 为 0 或 `FLTFL_CONTEXT_REGISTRATION_NO_EXACT_SIZE_MATCH`，标签非零且不能是受保护标签或 `' GIB'`，不收自定义分配、释放或非空保留指针。单独 CREATE 每类至多 3 种不同定长，共至多 12 行；有可选结束 pre 时每类至多 1 行，共至多 4 行。后者选层时还会检查同类有无后继。同类同尺寸重复报 `C01C0017`，有结束 pre 的表在行数上限内遇到同类第二种不同尺寸报 `C00000BB`（Dev107 `Filter.c:174–248`、`Context.c:35–115`、`DiskLifecycle.c:203–210,4281`）。

* **受控客户**：设合法 `0x0203` 注册头（i386 / AMD64 为 60 / 112 B），CREATE 双回调、CLEANUP 和 CLOSE 各一条 pre，操作 Flags 均为 `0x01`，接完整 END。按 Ctx 的四个类型各登记一行，得到 `Count=4`、`Types=0x001E`。i386 / AMD64 每行 28 / 56 B，末项仅读两字节的类型 `0xFFFF`，共读 `114 / 226` B。首个实项才分配分页临时表，再由过滤器持有非分页登记块；`Next` 沿输入顺序，`NextBySize` 在同类内升序。复核行值、链和操作副本后才发布，临时表随注册调用结束释放。常规失败路径撤销已建的登记，不调用客户对象清理（Dev107 `Filter.c:438–508,701–787`、`Context.c:121–204`）。
* **原版 Ctx**：同样的外层条件下，`CtxInit.c:137–160,195–208` 还登记了 SET_INFORMATION。`FltRegisterFilter` 先经 `FltpCaptureRegistration` 取得上下文指针（`Filter.c:348`）。SET 执行器未就绪时，第 395 行就拒绝；就绪也过不了 `FltpActiveRowsReady`（第 278、396–397 行）。两路都在第 400 行调用 `FltpCaptureActiveContexts` 前返回 `STATUS_NOT_SUPPORTED`（`C00000BB`），`*RetFilter=NULL`，上下文表读 **0 B**，连首行类型也没读。客户不会调用 Start（`Filter.c:619–626`、`CtxInit.c:273–291`）。`FltSetFileContext` 等关联对象的接口与登记 SET 回调互不替代（Dev107 `Filter.c:250–292,385–403`）。

**Dev107 从客户表读多少。** 只算通过操作检查后的 `ContextRegistration`，按 i386 / AMD64 列字节数。NULL 读 0，首项即 END 读 2，两者都不分配临时表。每行先读两字节类型；满额后下一项只读类型，非 END 即报 `C01C0017`。因此合法非空表读 `行数 × 行宽 + 2`。临时表按上限多留一整行补 END；常驻块只按实项数分配，每项 36 / 72 B（`Filter.c:200–247`、`fltmgrint.h:37–44`、`Context.c:147–203`）。

| 活动操作表 | 满额实项 | 客户表读取 | 分页暂存 | 非分页登记块 |
|---|---:|---:|---:|---:|
| 有可选 CLEANUP 或 CLOSE pre，可带 CREATE | 4 | 114 / 226 | 140 / 280 | 144 / 288 |
| 只登记 CREATE | 12 | 338 / 674 | 364 / 728 | 432 / 864 |

**登记失败时谁释放。** 首行读完才申请暂存，申请失败只读了 28 / 56 B。常驻块分配失败则依次退列表资源、过滤器和暂存。两处都报 `STATUS_INSUFFICIENT_RESOURCES`（`C000009A`）。常驻块已交给过滤器且块首指针仍在时，复验失败先整块释放，再退上述三项。`Next` 和各类型链只供查找；释放入口只取 `SupportedContextsListHead`（`Filter.c:443–508,637–678,701–786`、`Context.c:124–132,165–184`）。`lost-head` 模型只记了复验拒绝和预期的释放顺序，没说明丢的是检查视图还是这个所有者字段。若字段本身丢失，不能据该例认定常驻块已释放。

### Dev128 为什么仍拒绝原版 Ctx

正式 115 见首行是活动操作就拒绝（`Filter.c:136–141,327–332`）。以下只看[配套开启 Native FAT 的可选原型](#开发版证据)。假定能调到 `FltRegisterFilter`，管理器已开放注册，注册头合格，客户表可读、稳定。

[Ctx 的原表][tables]依次是 **CREATE → CLEANUP → CLOSE → SET_INFORMATION → END**。CREATE 和 SET 各有 pre、post，两个结束操作只有 pre。四行操作 `Flags` 都是 `0x01`，跳过分页 I/O，普通非分页文件仍选中四行。把 SET 移到最前，改成 **SET → CREATE → CLEANUP → CLOSE → END**，结果也一样。沿这两张表看：

1. **捕获并查启动。** `FltpCaptureRegistration` 取到 `ContextRegistration` 的指针值，先把操作行读进管理器的暂存副本。至多四个互异主码，末尾的 END 也要整行验。`FltpCheckOperation` 逐行预检保留字段、标志和回调。操作行的 `Flags` 只允许用低四位；若保留字段为零而 `Flags` 带未知位，这一步就返回 `STATUS_NOT_SUPPORTED`。逐行通过且含 SET 才查执行器：引导柄已关闭、System 工作者启动成功才算就绪。这一步不预约槽；未就绪直接拒绝，不做分类（Dev128 `Filter.c:102–169,393–394,430–445,541–542`、`Interface.c:1642–1651`）。
2. **按普通文件分类。** `FltpClassifyActiveRows` 在逐行预检通过的副本上分类。对普通非分页文件，它只用 `Flags` 的 `0x04` 位判断是否跳过该行。这里 `0x02`、`0x08` 对应的读写限制不起作用。含 SET 的候选要求 SET 和 CREATE 都能选中，SET 须有双回调，CREATE 至少有一个。扫完才核有没有 CREATE，所以 SET 可排在它前面。给 SET 加 `0x04` 则连候选也不合格（`Filter.c:159–165,260–309,322,440–442,541–547`）。
3. **决定能否投递。** `FltpActiveRowsReady` 见需要 SET 就拒绝。执行器未就绪和已就绪两路，注册都返 `STATUS_NOT_SUPPORTED`（`C00000BB`）。含 END 的五行操作在 i386 / AMD64 各读 `100 / 160` B，活动上下文表读 **0 B**：连首行类型也没取。此时尚未分配过滤器，输出仍为 NULL，Ctx 也走不到 `FltStartFiltering`（`Filter.c:315–335,440–447,664–690`）。

**换一张不含 SET 的表。** 取 Ctx 原表中的 CREATE、CLEANUP、CLOSE，接 END。三行回调不变，`Flags` 依次为 `0x01`、`0x05`、`0x01`。这样只跳过 CLEANUP，仍选 CREATE 和 CLOSE。先核管理器、Fast I/O 表、解附和公共 CREATE 解析路径；结束操作只须再核 CLOSE 槽和共用结束路径。通过后才检查活动上下文（`VolumeDetach.c:43–61`、`Filter.c:273–305,329–331,441–447`）。

**何时才有第二份副本？** 分配过滤器并处理上下文后，`FltpHoldOperations` 把暂存行复制到过滤器自己的非分页区，不重读客户表。逐行复验、核 END 位置和有无 SET，再用这份副本分类、核路由和上下文，全部通过才保存操作表指针。原版 Ctx 在捕获时就已被拒；单独拿它的副本复验也会在比较上下文前被拒，不写 `Operations` 或 `SetOperation`（`Filter.c:528–552,689–691,752–763`）。

## 打开：原线程如何取回一个完成中的 IRP

`iomgr/file.c:IopParseDevice` 构造 CREATE 请求包（IRP），持文件对象（FO）和安全上下文。Dev90 从普通 `Interface.c:FltpCreate` 转 `CreateOwner.c:FltpDispatchOwnedCreate`。Dev97 起，目标配置下只在原解析的首次派发尝试接管。先分清两笔保护：解析器持有本次打开的 VPB 引用，帧另外保护选中的卷和实例。

**115 的 VPB 引用**。从原盘打开已挂载、未锁定卷上的普通文件，`IopParseDevice` 先给原设备计数加一，`IopCheckVpbMounted` 在锁内给当前 VPB 加一。`FatSetFileObject` 把同一 VPB 写入 FO，未再加数。若相关设备与派发目标相同，解析器也不换账。`FILE_OPEN` 正常缺叶时清 FO 的设备指针，退 FO、原设备和 VPB，不发 CLEANUP/CLOSE；成功则末柄清理不扣 VPB，删除 FO 时先扣 VPB 再发 CLOSE，原设备体的打开计数只减一次，带 `DO_NEVER_LAST_DEVICE` 在发送前减，否则在删除尾部减（115 `file.c:141–169,413,667–688,1121–1159,1266–1281,1423–1425,1476–1488,1539`、`volume.c:134–151`、`filobsup.c:126–162`）。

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

只有 CREATE 行时，不依赖 CLOSE 观察记录，也不订阅 CLEANUP/CLOSE；没有相应层时结束请求仍送往 FastFAT（`Interface.c:297–355`）。**Dev102 不能公开登记下面例子中的结束行。**

### 哪些打开能留下关闭记录

**同一次打开中，CREATE 可以没有客户回调，最终却有 pre-CLOSE。** Dev104、105 补的是记录来源，当时还得假设已有结束订阅。下面改用 Dev106 可登记的空上下文客户，行号取 Dev106；Dev107 未改这些收发路径。

沿用上例的卷和线程条件。用 `NtOpenFile` 首次解析已有普通缓存文件，`FILE_OPEN`，原始和当前选项相同。`0x20` 为同步非警醒，`0x60` 多了非目录位 `0x40`。一个实例订阅两项结束 pre，均放行；同卷至多一条 CREATE，若命中则 pre 要求 post，结果保持 `STATUS_SUCCESS / FILE_OPENED`。不另建柄槽，假定输出、末柄、清理、删除和各次复核均正常。标挂指下层标记并返回 `STATUS_PENDING` 后成功。等待数只计函数调用，事件可能已经有信号。

| 选项 | 同卷有 CREATE 行 | 下层 CREATE | CREATE pre / 下发 / post | 等 `LowerDone` / 等 FO 事件 | pre-CLEANUP / pre-CLOSE |
|---|---|---|---|---|---|
| `0x60` | 有 | 内联或标挂 | `1/1/1` | `1/0` | `1/1` |
| `0x60` | 无 | 标挂 | `0/1/0` | `0/1` | `1/1` |
| `0x60` 或 `0x20` | 无 | 内联 | `0/1/0` | `0/0` | `1/1` |
| `0x20` | 无 | 标挂 | `0/1/0` | `0/1` | `1/0` |
| `0x20` | 有 | 内联 / 标挂 | `0/1/0` | `0/0` 或 `0/1` | `1/0` |

1. **谁下发。** IOP 持原 VPB，并分别引用下层卷设备和帧。未进首槽可普通派发；进 `FromParse` 后由帧负责，IOP 不再发第二次。既无 CREATE 层又无 CLOSE 订阅时直接透传，单订 CLEANUP 不触发打开观察。有 CREATE 层的 `0x60` 由帧截住下层完成，原线程等 `LowerDone`、逆序调 post，复核真实结果和文件身份后尝试记录，再完成顶槽。IOP 直接取终值。缺叶 OPEN 可有失败 post，却没有新柄和后续两包（`file.c:355–479,1254–1293,1373–1412`、`CreateOwner.c:1341–1370,2832–2848,2881–2923`）。
2. **Dev104 增加的 `0x20` 看解析后的完整选项。** 例如备份意图被清除后 `0x4020 → 0x20`。只许 `FILE_OPEN`、零 CREATE 层、已有可选 CLOSE，且同卷在链操作表只能为空或仅含结束行。另一卷的 CREATE 无影响。此路不调 CREATE 客户；须原线程内联成功、未标挂、无已有扩展，核到普通文件 FCB（`0x0502`）和 CCB 才能记。打开目录或等回成功都补不出这条记录（`file.c:362–369,640–650,875–877`、`DiskLifecycle.c:4347–4373`、`fsrtl/filtrctx.c:241–290,318–381`）。
3. **Dev105 的零层挂起观察另看原值。** 首轮 `FILE_OPEN` 的原始选项在特权处理前恰为 `0x60`，当前顶槽 `0x01000060`、完整选项仍为 `0x60` 才可给观察输出槽。`0x4060 → 0x60` 仍可内联观察，却没有该挂起路径。满足这些条件、零 CREATE 层且有可选 CLOSE 时，帧持绑定保护，下发前把观察记录交给完成例程和 IOP 各持一份。帧不等；完成例程趁 IRP 还在，核身份、取消、精确成功和全宽 `Information=1`，合格才记 FCB、CCB 地址，见挂即向上传播。原线程等 FO 事件，复核内核 IOSB、原盘、VPB 和打开身份，从空指针首次发布 FO 上下文容器（FOCX）。不再读可能已释放的 IRP。观察引用 `2 → 1 → 0`，最后一份归还时才释放前缀和绑定保护；观察失败不改打开结果（`file.c:387–393,465–509,567–569,1268–1292,1355–1358`、`CreateOwner.c:2732–2812,2847–2878`、`fsrtl/filtrctx.c:291–316`）。

**再复制一柄，另留一份 FO 引用。** 取表中第二行，复制不再 CREATE。首关、末柄、退尽引用时累计结束 pre 为 `0/0 → 1/0 → 1/1`。打开时只记来源，不预留接收 CLOSE 的实例。[原解析、三项输出和真末柄](#没有客户柄槽怎样证明是这次打开)齐备后，删除还要有清理位和相同的盘、VPB、FCB、CCB。记录 `01 → 05 → 0D → 1D → 00`，最后一次比较交换已消费它，随后撤层或路由失准也不重投。CLEANUP 独立选层，不要求这份记录。表中 `1/0` 的两例仍各向 FastFAT 送一次 CLEANUP 和普通 CLOSE（`file.c:1563–1570,1788–1797,1965–2001,2893–2991,3595–3635`、`fsrtl/filtrctx.c:411–540`）。

### 单开返柄后谁还持有文件对象

取本文的 `\d\a.txt`。在已挂载的固定盘上用完整设备路径 `NtOpenFile`，已有普通缓存文件，`FILE_OPEN`，同步非警醒、非目录，访问 `DELETE | SYNCHRONIZE`，共享读、写、删除。打开内联成功，单柄，无额外持有。按 Dev124 配套 Native FAT ON（内核 WS03 SP4，帧 SP1），设挂载与直接附加关系保持不变。**同一柄改名，仍是同一次打开，却要另取这次请求的设备引用。**

`FO.DeviceObject` 指原盘，等于卷参数块 `VPB.RealDevice`；`FO.Vpb` 指本次打开的 VPB。`VPB.DeviceObject` 是 FastFAT 卷设备 Lower，正上方为帧设备 Frame。`FatSetFileObject` 把文件控制块 FCB、本次打开专用的 CCB 分别放入 `FsContext`、`FsContext2`；由 FCB 找到卷控制块 VCB。下表只计本次打开和请求的贡献，挂载、附加、根流观察和卷发布原有的引用另计。

| 观察处 | FO 对象头 `PointerCount / HandleCount` | 原盘设备体与 VPB 的 `ReferenceCount` | 本次请求临时引用的 Lower、Frame | FastFAT |
|---|---|---|---|---|
| 用户刚收到柄 | `1 / 1` | 各 `+1` | 各 0 | 一个 CCB；`FCB.OpenCount`、`FCB.UncleanCount`、`VCB.OpenFileCount` 各 `+1` |
| 同柄 SET 即将推进首槽（`iofunc.c:136` 前） | `3 / 1`，`Busy=TRUE` | 仍各 `+1` | 各 `+1` | 沿用上述打开和共享登记 |

1. `IopParseDevice` 成功交出 FO 时，初始引用和名字查找交出的一份并存。建柄沿用后者；`IopCreateFile` 写出结果后还初始份。解析用的 Lower、Frame 已由 `IopReleaseFatParseTarget` 归还。可选关闭记录存的地址只用来核身份（`file.c:160–186,344–392,864–896,1270–1284,1355–1358,1520–1535,1556–1573,3526–3532,3600–3643`、`volume.c:135–150`、`ob/obhandle.c:1587–1596,1651–1662,2698–2729,2754–2768`、`CreateOwner.c:2680–2694,2965–2976`）。
2. 已有 FCB 和新建 FCB 两路都只为这次打开加一次数。`NtSetInformationFile` 查柄和 `IopLockFileObject` 各多持一份 FO 指针。`IoGetRelatedDeviceObject` 先找栈顶；`IopTryNativeReadSet` 在 VPB 锁内核挂载并引用 Lower，放锁后在 I/O 数据库锁内核直连和路由、引用 Frame。随后才交[原五参](#同目录改名同步-post-的结果从哪里来)（`create.c:3698–3712,3824–3837,4728–4737,4791–4810`、`filobsup.c:133–162,241–242,288–297`、`iofunc.c:92–145,3267–3299,3508–3515`、`include/internal/io_x.h:12–45`）。[归还的时点](#清理和关闭句柄文件对象和流何时结束)各不相同。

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
3. **进槽后由帧负责。** `FromParse(Frame, Irp, File, Lower, ParseVpb)` 的第五参是原 VPB。调用即消费首发权，失败和 `STATUS_PENDING` 也不重发。`FltpCreateFromParse` 尝试激活，只在既有卷已发布、非 `DiskSawMount` 且未解附时尝试接管。拒接则帧跳栈向传入的 Lower 发一次。普通 `FltpCreate` 保留激活和转发，不再选层。Dev100 只把专用入口记录进程 ID 的格式从 `%lu` 改为 `%p`（`Interface.c:358–438`、`DiskLifecycle.c:90–99`）。Dev101 的通用转发 `Interface.c:424` 仍用 `%lu` 打印 HANDLE，AMD64 有截断风险。Dev101 的实编尝试在首个 `CL` 前已停止，这一风险来自源码检查。

### 零层只观察，有层才截留

`DiskLifecycle.c:4291–4443` 在共享锁内按高度扫两遍。`Count` 只数本次 CREATE 层；另有可选 CLOSE pre 且空白 FO 和绑定合格才置 `ObserveClose`。仅 CLEANUP 不置位。这个位只记打开时的需要，不保留 CLOSE 行或实例。两者皆无就透传。先取帧的 `DiskCreateOwners`，再分配非分页前缀和恰好 Count 层，每层另取实例 `CreateOwners`。

**分流前先绑定原 VPB。** `BindParsedCreate` 核帧扩展、当前槽、Lower 及解附状态。有层从首实例的卷取盘；零层仅凭观察位从受保护的 `Edge->DiskStorage` 取盘，不能读 `Layer[0]`。两路都要与边和原 FO 同盘。锁内比传入的 ParseVpb 与当前指针、RealDevice、挂载及禁用位、引用、Lower 和深度，只存原值 `ULONG_PTR`。同一卷设备换了 VPB 也拒绝，进入名字作用域时不重采。失配退快照再透传；纯观察取保护或分配失败也透传，必需层选择的非 `STATUS_NOT_FOUND` 错误则本地完成（`CreateOwner.c:1480–1536,2746–2786`、`fltmgrint.h:405–410`）。

**零层且要观察。** 发前见取消或进程不符，退前缀交帧转发。否则复制栈位，成功、失败、取消都调 `ObserveCreateCompletion`。下发后只由它释放前缀，即使早完，发送方也只交派发状态。`PendingReturned` 为真只向上标挂；否则限原线程、PASSIVE、精确成功才尝试记录。随后继续完成，无客户窗口、查名、post 或帧内等待。栈深 N 限 2–125，完成先回到 N，仍可取帧设备，最终到 N+2（`CreateOwner.c:2694–2731,2762–2778`、`irp.c:1388–1457`）。

**有层。** `CreateOwner.c:139–165,1249–1354,2417–2439,2614–2687,2780–2822` 另引请求进程并建立名字作用域。普通回调逐层另取 `CreateCalls`，未获准的 pre 跳过。列表锁不跨回调、下发或等待。

1. `Descend` 逐层浅拷贝入参，各层共用首槽回调数据（CBD）、参数块（IOPB）和回复锁。pre 标 Dirty 才提交合法的处置、属性、共享和分配大小修改，拒换 FO、实例、安全上下文或改低 24 位选项。决定后清 Dirty。
2. NO_CALLBACK 放行；WITH_CALLBACK 和直接 SYNCHRONIZE 留 post 与完成上下文，仅 post 行用 NULL。pre COMPLETE 只准本地失败。截停或拒绝改参仍逆序通知上层。
3. `SendCreate` 至多发一次。`CaptureLower` 置事件并返 `STATUS_MORE_PROCESSING_REQUIRED`，截住完成，不向顶槽标挂。内联或发后取消也等事件再读 I/O 状态块（IOSB）。只有实际下发并汇合才记真实成功结果和 FCB/CCB。
4. `RunPosts` 只导入一次终态。post 见本层入参副本和当前 IOSB。本版仅在 `NT_SUCCESS` 分类不变、未写 PENDING 且前后均非 `STATUS_REPARSE`、`STATUS_REPARSE_OBJECT` 才接纳，否则整对回滚。post 间保留 Dirty。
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

**以下为 Ctx 源码与槽位实现对照。** 下表净字节按 Ctx 源码默认对齐推算，类型、标签和结构见 `CtxInit.c:162–189`、`CtxStruc.h:28–31,66–178`。[CtxPostCreate](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L175-L401) 先查找或创建 STREAM，锁内增 CreateCount、写名；再替换本 FO 的 STREAMHANDLE 并写名；最后以 `Name.Length - Stream.Length` 查找或创建 FILE，未调 Parse。退出逐项还引用，辅助失败不改 I/O 结果。

| 上下文 | Ctx 净字节（i386 / AMD64）、标签和申请点 | 查找键和存储位置（`InstanceContext.c`） | 自动解除关联的边界 |
| --- | --- | --- | --- |
| VOLUME | 未登记 | 过滤器 + 卷，节点挂两侧链表 | 任一侧退役时摘走，锁外还引用 |
| INSTANCE | 16 / 32，`'cIxC'`，`CtxInit.c:754` | 实例的单槽，`InstanceContextLock` 保护 | 实例最终释放；[TeardownComplete](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/CtxInit.c#L1030-L1059) 仍要 Get/Release |
| STREAM | 24 / 40，`'cSxC'`，`context.c:489` | 实例地址作 OwnerId，挂在 V0 FCB/DCB 的 FsRtl 流表 | 文件系统拆流或实例清退，同流不同 FO 共享 |
| FILE | 8 / 16，`'cFxC'`，`context.c:248` | 115 无存储；开发版在单流 FastFAT 同一张表用 `&Instance->DiskStreamLinks` 作不同 OwnerId | 随流或实例清退；不随单次关闭消失 |
| STREAMHANDLE | 12 / 24，`'cHxC'`，`context.c:795` | 实例 + FO，内核私有 FO 上下文容器（FOCX）内的表 | 本 FO 的 CLOSE 或实例清退；复制句柄仍是同一 FO |

**支持查询不建槽**。`FltSupportsStreamContexts @158`、`FltSupportsStreamHandleContexts @162` 同查 `Flags2 & 0x02`（Windows `#259/#260`），分页文件清此位。`FltSupportsFileContexts` 查 V1 及以上原生指针；Ex（`@258`，`0x600+`）有合格实例才可能回退 V0 模拟。FILE 的 Get/Set/Delete 为 `@111/240/220`。

* `FltAllocateContext @96` 给客户一份引用。开发版 ON 拒绝超过 65535 B 的请求；普通非分页定长载荷清零，不能推及 Ctx 三个分页类型。
* [FILE][filekeep]、[STREAM][streamkeep] 的 Get 命中增引，仅未找到且允许创建才分配。KEEP 成功另加槽引用，竞争输家释放新值、接用取回的旧值。[柄槽 REPLACE][replace] 转交旧槽引用，不接收则锁外释放。
* 115 的 `Used` 阻止重装。开发版仍链接时报 `STATUS_FLT_CONTEXT_ALREADY_LINKED`；解绑不消费客户引用，持引用可重装到同一过滤器的合格槽。旧链接只还自己的引用。
* 末次释放触发 [Ctx 清理][cleanup]，可转工作项。分页对象须在至多 APC_LEVEL 释放。[文件名分配失败分支](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/context.c#L270-L279) 仍可返回 `STATUS_SUCCESS`，须核实际内容。

**Dev107：分配、关联和命中分三步。** 注册成功后、Start 前就可按类型申请。单独 CREATE 客户若为 STREAM 登记 64、16、32 B，只有 32 允许较小请求，则按 `16 → 32 → 64` 查，申请 24 得 32，33 无匹配（`C01C0016`）。分配失败不改选，命中行决定标签和清理函数；同一流的 Get 不按尺寸区分。对照 [Windows 的定长选择](WindowsIo.md#登记以后怎样选尺寸)。把 Ctx 的四行用于合格的操作表，各自按表中净长申请都能选中，分别少 1 B 都无匹配（Dev107 `InstanceContext.c:241–272,317–437`）。

**分配失败要看哪一步。** Dev107 每个新对象有 56 / 96 B 的非分页头，成功分配才交出一份调用者引用。按样例的池选择，INSTANCE 的载荷紧随头部；FILE、STREAM、STREAMHANDLE 另配分页载荷。再取只登记 CREATE 的客户，改让 16、32、64 B 三行都允许较小请求，申请 24 B 选中 32 B。头分配失败只还已取的过滤器保护；分页载荷失败还要先释放头。两者均报 `C000009A`、输出 NULL，不重试 64 B，也不调客户清理（Dev107 `InstanceContext.c:75–102,274–315,388–436`）。

样例已拿到对象后，内部申请还可能失败。STREAM 或 STREAMHANDLE 的资源分配失败，样例放掉未绑定的对象（`context.c:507–519,814–826`）。若 INSTANCE 的卷名分配失败，释放对象仍可进入 `CtxContextCleanup`，其中 `CtxFreeUnicodeString` 要求 `Buffer` 非空，却可能收到 NULL。引用数归零不能证明清理回调正常返回（`CtxInit.c:571–587,793–804,877–885`、`support.c:66–79,84–113`）。

以登记四类的独立观察客户为例。Setup 成功关联 INSTANCE。`0x60` 打开在 FastFAT 成功，当前实例在原线程未答的 post-CREATE 内查名，给新流装 STREAM，再装本 FO 的 STREAMHANDLE 和模拟 FILE。原 FO、FCB、CCB、挂载和结果均须仍匹配。结束 pre 只能在各自有效窗口取已有流，挂答线程不能沿用。若成功建流、两次都命中并分别计数，CREATE / CLEANUP / CLOSE 增量为 `1/1/1`；若首次查名就失败、全程无流槽，两次结束 pre 仍可各到一次，Get 返回 `STATUS_NOT_FOUND`，增量 `0/0/0`（Dev107 `CreateOwner.c:1638–1670,2433–2502,2533–2584`、`InstanceContext.c:612–662,2190–2309,2418–2534,2617–2692,3000–3156`）。

只算该 STREAM：分配、KEEP、还调用者引用为 `1 → 2 → 1`，两次 Get / Release 各为 `1 → 2 → 1`。若无其他引用，拆流或实例清退实际归还槽引用时才到 0。最后清理可延后；先调非空清理函数、还存储，再放过滤器保护，注销等保护退尽才清登记块（Dev107 `InstanceContext.c:456–531,2337–2393,2797–2899`、`DiskLifecycle.c:250–344,378–457`、`Filter.c:791–818`）。

### 首次打开有几份上下文引用

**按微软样例的统一出口计算，峰值为 7，退出 post-CREATE 后剩 4，常规退役后为 0。** 仍取上面的 Dev107 观察客户，假设按 Ctx 源码的次序操作。首次打开已有文件，流上尚无本实例的上下文，查名、分配、关联都成功，无竞争或额外引用，回调正常返回。记 INSTANCE、FILE、STREAM、STREAMHANDLE 为 I、F、S、H。每个对象各持一份过滤器保护；下表只统计调用者引用、槽引用和已摘待还的槽引用，名称信息和 FOCX 另计。

| 时点 | 引用归谁 | 四类合计 |
|---|---|---:|
| Setup 结束 | I 经分配、KEEP、Release 后只留实例槽（`CtxInit.c:754,839,885`） | `1 → 2 → 1` |
| post-CREATE 依次装 S、H、F | 每装一项都留下调用者和槽各一份；装完 F 时四个槽加三份调用者引用（`operations.c:143,230,315`、`context.c:378,653,137`） | `1 → 3 → 5 → 7` |
| `CtxPostCreateCleanup` | 先放名称信息，再依次还 F、S、H 的调用者引用（`operations.c:354–378`） | `7 → 6 → 5 → 4` |
| 两次结束 pre 都命中 S | CLEANUP、CLOSE 各 Get 再 Release（`operations.c:431,509,555,631`） | 各 `4 → 5 → 4` |
| CLOSE 摘 H 后排队 | 槽引用随链接交给工作者，工作者归还时才减一（Dev107 `Interface.c:313–315`、`InstanceContext.c:2827–2837,2861–2872`） | `4 → 4 → 3` |
| 实例退出 | TeardownComplete 取还 I；本例再依次退 S、F、I（`CtxInit.c:1030–1059`，Dev107 `DiskLifecycle.c:252–276`、`InstanceContext.c:570–579,2373–2392`） | `3 → 4 → 3 → 2 → 1 → 0` |

若每次 Set 后立刻 Release，峰值只有 5。样例在统一出口归还已取得的引用，中途失败也不会撤销已经装好的槽。表中取 H 工作者先还链接所持的 FOCX 引用，`IopDeleteFile` 在 CLOSE IRP 完成后经 FsRtl 再还 FO 所持的初始一份，容器引用数为 `2 → 1 → 0`。IOP 不等工作项，两份也可倒过来还。本例取 FastFAT 延迟关闭，FCB 留到实例退出。若先拆流、仍有外借或工作项未完，释放次序和归零时点都可能改变（Dev107 `file.c:1985–2033`、`fsrtl/filtrctx.c:49–58,547–600`、`nativefathandle.h:59–79`、`close.c:589–596,1093–1131`、`InstanceContext.c:2313–2392,2798–2900`）。

## 同目录改名：同步 post 的结果从哪里来

[CtxPreSetInfo](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L649-L739) 只为 Rename（类 10）和 RenameEx（类 65）直接返回 `FLT_PREOP_SYNCHRONIZE`，要求正常非排空的 IRP post 在**执行本层 pre 的线程**、至多 APC_LEVEL 运行。它不写完成上下文；项目私有路径预置 NULL（Dev111 `CreateOwner.c:1933–1944`），仍须调 post。这对样例回调不改 IOPB 或 `IoStatus`，也不调用三个 Dirty 接口。其他 SET 直接放行，不要 post。同步 FO、同步 post 和下层内联完成各有独立条件。

**先分开登记和收包。** 115 的原生 READ/SET 路由只接普通 READ、SET Basic（40 B）和 EOF（8 B）。开发版增加同目录单叶 `FileRenameInformation`（类 10），不含 Ex。Dev111 至 Dev128，能暂存 SET 行、就绪线程能收包，都不能让[原版 Ctx 的操作表](#dev106-和-dev107-怎样登记两张表)通过。Dev125–127 的 `FltpActiveRowsReady`（`Filter.c:256–286,391–400,499–506`）在捕获和复核时筛选，原表在读取首行上下文类型前就报 `STATUS_NOT_SUPPORTED`。[Dev128 改了分类](#dev128-为什么仍拒绝原版-ctx)，拒绝结果不变。假设已登记并附加，只要生产 SET 仍透传，改名 pre、post 都是 0 次。即使改名成功，打开时存下的流名和柄名也不会随之更新。

**[WDK 约定](WindowsIo.md#每层留下什么)**：pre 返回 NO、WITH、SYNCHRONIZE 或 PENDING 都不得改 `IoStatus.Status` 或 `Information`。只有即将 COMPLETE 的 pre 或即将 FINISHED 的正常 post 可以改 `IoStatus`，仅改这一项无需标脏。下文的差异检测和回滚是项目处理异常输入的办法。

**生产调用顺序（Dev111 至 Dev128，行号取 Dev117，另注者除外）。** 以同目录 `a.txt → b.txt` 为例：

1. 用户态调用 `NtSetInformationFile` 做类 10 改名，句柄须有 `DELETE`。共享删除只解决共享冲突，前面双开例中的读权限不够（`iofunc.c:3267–3274`、`ntoskrnl/include/internal/io_i.h:161–173`）。I/O 管理器（IOP）锁同步文件对象（FO），清完成事件，捕获输入到系统缓冲。类 10 且无目标父目录打开时才尝试原生改名。叶名限 1–255 个 WCHAR，无根句柄、斜杠、反斜杠、冒号、NUL、`.` 或 `..`，替换位合法且一致。文件系统仍要裁决名称（`iofunc.c:3291–3300,3348–3401,3491–3515`、`nativefatreadset.h:126–157`）。`FileNameLength` 不计尾零。只改成一个 WCHAR 时，头和名字合计 14 / 22 B，整份 `Length` 仍至少要 16 / 24 B（i386 / AMD64），否则 IOP 在派发前就报 `STATUS_INFO_LENGTH_MISMATCH`（`iofunc.c:3210–3238`、`ntoskrnl/include/internal/io_i.h:69–81`、`sdk/include/xdk/iotypes.h:5887–5892`）。
2. `IopTryNativeReadSet` 核原用户线程、包形、挂载和直连，取 Lower、Frame 引用，推进顶槽，直调路由表中的 `FromProducer(Frame, Irp, File, Lower, SourceMajor)`。末参是主码。表头是普通派发和这个五参入口；全表另有三个打开相关指针（`iofunc.c:43–145`、`VolumeDetach.c:43–46`、`nativefatreadset.h:55–117`）。
3. `FltpDispatchNativeReadSet` 分出 CLEANUP/CLOSE 后，就绪 SET 在 `Interface.c:397` 直达 `FltpForwardReadSet(Lower, Irp, NULL)`，跳栈下传一次，不建 SET 快照，无私有 pre、完成钩或 post。失配走普通派发。派发一返，IOP 先还 Frame、再还 Lower 的临时引用。`iofunc.c:138–145` 把派发实值写入 `SendStatus`，**`IopTryNativeReadSet` 返回 TRUE** 表示已派发，报错或挂起都不再发（`Interface.c:377–399`、Dev111 `ReadSetCompletion.c:366–372`，Dev117 为 `396–401`，Dev120–122 均为 `472–478`，Dev123–126 均为 `492–498`）。到 Dev125，`FltpDispatchReadyRename` 仍只在 `Interface.c:340–371` 定义、`SetSnapshot.h:1121–1134` 声明，三种接手责任见 `SetSnapshot.h:1093–1114`。Dev126 的声明和接手约定分别在 `SetSnapshot.h:1130–1143,1102–1123`。若按私有约定标挂并发布，续办方沿用[原快照](#三种改名谁把原包交回-iop)，不接手 IOP 的这两份引用。

### 单开时怎样核对 Ctx 的记录

**两例各从首次打开开始。** 按[微软 Ctx][tables] 和 Dev123 私有源码推演，假设登记、附加、首发及接手都已接通。沿用[单开例](#单开返柄后谁还持有文件对象)的条件，单实例，FILE、STREAM 槽起初为空。把 `\d\a.txt` 改为同目录的 `b.txt`，根柄为空，不覆盖。叶名 5 个 WCHAR、10 B，不含尾零。加 `FileName` 前的 12 / 20 B，整份声明恰为 22 / 30 B（i386 / AMD64）。无取消、编辑、额外引用或 post 改报，所需的查名及上下文操作均成功。原版 `CtxPreSetInfo` 直接答 `SYNC / NULL`，**不标脏**。各次 post 都在原线程调用一次，后两参为 NULL、0，返回 FINISHED。

| 本次操作 | pre 决定；正常 post 入口的 `Status / Information` | post 内直接调用 Flt 接口次数；另发类 48 次数 | post 返回后仍关联的对象 |
|---|---|---|---|
| 打开已有的 `a.txt` | WITH_CALLBACK；`0 / FILE_OPENED (1)` | 13；1 | 实例记卷名；新建的 FILE、STREAM 和柄槽 H₀ 各存旧名 |
| 目标空闲，实际更名成功 | SYNC；`0 / 0` | 12；1 | 实例和 FILE 不变；原 STREAM 改存新名，H₀ 引用归零，新 H₁ 存新名 |
| 已有另一个 `b.txt` | SYNC；`C0000035 / 0` | 0；0 | `operations.c:757` 见失败即转出口。四个对象和内容均不变 |

**先认原包。** 这里假设第 3 步在透传前改走私有同步路径。顶槽 `FileObject` 和 IOPB 的 `TargetFileObject` 都是源 FO；`SetFile.FileObject` 和 `ParentOfTarget` 则都为空。沿用原父目录，覆盖位从栈取，名字从原系统缓冲取。令 `N=StackCount`，从槽 0 数，`CurrentLocation / 当前槽` 在帧、FastFAT、同包截停处依次是 `N / N−1 → N−1 / N−2 → N / N−1`。已退的下槽部分字段已清；重名还在槽 0 留错，顶槽仍保留原参数。恢复完成才清顶槽。两例均取内联完成、顶槽未挂，重名也要交 post，用户 IOSB 却可仍是原值，见[系统服务的收尾](#同步文件怎样收到改名结果)（Dev123 `iofunc.c:134–145,3367–3369,3465–3515`、`DiskLifecycle.c:1683–1691,2464–2471,2810–2838,3800–3814,4399–4421`、`ReadSetCompletion.c:73–97,139–150,178–194,238–257`、`irp.c:1290–1333,1373–1457`）。

**再认文件。** 真正改名成功，源目录项消失，目标指向原文件。`FatSetRenameInfo` 更新同一 FCB 的目录偏移和名称，置 `FO_FILE_MODIFIED` 和同一 CCB 的 `CCB_FLAG_USER_SET_LAST_WRITE`。管理器复核 FCB、CCB 和挂载身份，允许这些内容变化。源 `FO.FileName` 在这条路径未改写。重名在这些写入前返回，两项不动。对照[两种结果的下行与恢复](#dev117-的一次成功和一次重名)（Dev123 `fileinfo.c:2935–2944,3106–3132,3375–3379,3506–3509,3746–3796,3892–3921`、`DiskLifecycle.c:1951–1980,2050–2056,2412–2433`）。

**最后认查名包。** 设父目录缓存为 `\d`、无异名隧道，按实际大小写取名。`FatConstructNamesInFcb → FatSetFullNameInFcb` 重建现名；父前缀未缓存时通知或查询还可逐级补建。打开和改名成功各用当次原 CBD、同一 FO、`0x101` 查一次。SET 的正常 post 在原线程最内层窗口命中 `FltpTryPostRenameName`，此时同步 FO 仍忙。`QueryPostNameInformation` 另建 KernelMode 类 48 QUERY（主次码 `05/C0`），直发固定的 Lower，等自己的事件、读自己的 IOSB。`FatQueryNameInfo(..., TRUE, ...)` 给出的卷内名 `\d\b.txt` 长 `4+2+10=16` B，首缓冲 512 B，剩 492 B，**查询包交 `0 / 20`**（含 4 B 头）。原 SET 的 `0 / 0` 不变。重名时没有这次 QUERY，也没有它的返回值（Dev123 `create.c:6766–6825`、`namesup.c:258–282,428–495,557–613`、`fatprocs.h:2169–2187`、`fileinfo.c:534–564,664–695,1572–1653`、`InstanceContext.c:1691–1794,1816–1883,1930–1952,2006–2048,2114–2195`）。

调用次数含样例辅助函数里的 Get、分配、Set 和释放，不计 Setup 或管理器内部调用。成功的 `CtxPostSetInfo` 先取实例、查名、取流，锁内改名；再分配 H₁，REPLACE 交出 H₀ 的旧引用，样例先还 H₀ 再写 H₁，最后只取已有 FILE。上下文引用合计从 4 份增至峰值 8 份，出口还实例、文件、流、H₁ 后各留 1 份，最后还名称。例如卷名 `\Device\HarddiskVolume1` 占 46 B，两个完整名都占 62 B，首个不同字节在偏移 52。流和 H₁ 各有独立副本，按长度读，不依赖尾零。两种 SET 都不改变流的 Create / Cleanup / Close 计数 `1 / 0 / 0`（`filesys/miniFilter/ctx` 下 `operations.c:68–401,649–703,757–824,852–995,1029–1078`、`context.c:78–210,248–279,319–451,489–519,558–575,618–756,795–826,866–883`、`support.c:64–82`；Dev123 `InstanceContext.c:2662–2711,3090–3105,3146–3186`、`sdk/lib/rtl/unicode.c:2271–2296`）。

### Dev111 的私有改名入口

Dev107 之后依次加入首发入口（108）、尾层拒入后的有限续办（109）、直接完成成功（110）和首次挂起后答复成功（111）。以下至独立对照前，行号均取这条累计线的原 Dev111。**假设在第 3 步仍独占首发时改走私有入口。** 透传后已经没有这次选择权。`FltpDispatchReadyRename` 只有定义和声明，未加入路由表。其第六参是按值传入的四槽结构 `FLTP_RENAME_TAKERS`，和 `FromParse` 的观察记录出参无关（`Interface.c:340–371`、`SetSnapshot.h:786–819`）。

要求同版 ON、原进程用户线程、PASSIVE、APC 可用、无顶层 IRP、已建柄的同步缓存文件和稳定直连。假定已有合格订阅，原包、缓冲、打开、设备和代码各自保活至末用，余栈充足，只有一次交还，无重入、竞争写或取消竞争；各等待都能独立推进。现实中尚缺能兑现以下责任的接手者。

**栈位数是前提。** 只复核完整、分配足够的包，默认有符号 `CHAR`，`2 ≤ N = Irp->StackCount ≤ 125`。派发前 `CurrentLocation=N+1`，完成循环最后可到 `N+2`。N=126 时前者 127 可表示，后者 128 越界。Dev111 的首挂成功在 Hold 前和 Resume 前都验上限、类型、大小下界和空辅助缓冲；**Dev109 的尾层续发和 Dev110 的直接成功均未自行检查这个上限**。接入前须在第一个 pre 前确保可完成；这里没有实际栈深观测（`iofunc.c:54`、`irp.c:1388–1397`、`DiskLifecycle.c:3207,3482–3514,3667–3670,3767–3770`）。

**Dev108：原线程怎样交出首发权。** `FltpDispatchReadyRename → FltpOwnPublishedRename → FltpRunPublishedRename → FltpRunSetRename → FltpRunSetRenamePre`。先分配独立的非分页请求记录，预留唯一的 System 工作者槽，再由 `FltpBuildSetLayers` 按高度从高到低选择实例。`SetOwners` 保住各层；`SetCalls` 只保护本次调用。`FltpRunFirstSetPre` 先尝试进入，再准备该层。只有 post 的层在准备时就留下一个待调 post，上下文为 NULL（`DiskLifecycle.c:1682–1763,3376–3393,3916–3937,4126–4155`、`ReadSetCompletion.c:524–533`、`CreateOwner.c:1879–1944,2271–2323`）。

| 原方拿到的动作 | 还能做什么 |
|---|---|
| `ReturnInputs` | 输入确实未用，原调用方可跳栈发一次。入前复核不合而尚未交给所有者时也只走一次原路。 |
| `Forwarded` | 已退层、归槽并下发，照交下层实返，含 `STATUS_PENDING`。 |
| `Consumed` | 包已结清，交实际终值，含错误。 |
| `Published` | 首个 pre 挂起，原包已移交。原方固定返 `STATUS_PENDING`。 |
| `PostPending` | 只有普通 post 待调，原方已标挂并下发。完成钩截留后交工作者回卷，无首答会合。原方也固定返 `STATUS_PENDING`。 |

首步入前失配要退回输入，须仍在初始或仅跳层的状态，尝试未尽、实际准备数为零，无编辑、承诺、待调 post 或移交，原线程及包的关系仍合，且已取得的层组能退还。实调过 NO 也已准备过，不能退成未用。四个函数槽中有三个必填：未发或本地完成停住交 `Unsent`，已持包或归属冲突交 `Stopped`，发布后未结清交 `Worker`。旧槽 `Retained` 可为 NULL，填了也不调用。等不到答复或下层交还，甚至到不了接手点。`STATUS_NOT_SUPPORTED` 可能是中间诊断、下层实返或最终错误，单看它不能重发（`DiskLifecycle.c:3941–3972,4001–4048,4081–4122,4136,4150,4156–4212`）。

### 首次挂起后谁持有原包

**先直接承诺同步，后面的挂起仍由原线程等。** 以下取尚无承诺时的首次 `PENDING`。客户可在 pre 返回前就以 `FltCompletePendedPreOperation` 交还本次答复。客户须在交还前结束对数据的访问。答复置 `Replied`，回调返回挂起置 `Pended`，同锁下后到者通知 `Ready`。即使早答，原方也要撤销原发送权，清 `Top`，把唯一的 IRP、Lower 移到 `First.Pending`，清原指针，标挂并发布。发布后不回看请求；工作者可能先于原方返回而完成并释放它（`CreateOwner.c:1028–1044,1113–1123,1973–1980`、`ReadSetCompletion.c:176–186,546–559`）。

指定工作者走 `FltpJoinFirstSetPre → JoinSetTurn`，锁外真等到 `STATUS_WAIT_0`，锁内重验双位并关窗。**在 Join 成功后、Finish 规整结果前取样**：COMPLETE 保存 `JoinedComplete`；两层中第 0 层答 NO 且两处上下文为空时，先记 IOSB 是否变过。Finish 接受决定后才可继续。事件、两个零或同一 CBD 地址都不能证明本轮真实交还，也不能重建客户曾改后复原的值（`ReadSetCompletion.c:450–460`、`CreateOwner.c:1059–1070,1992–2026`）。

**Dev109：仅在这组条件下，工作者遇到尾层拒入还能继续。** 恰选两层，第 0 层首挂答 `NO / NULL`，无改动、承诺或待调 post。第 1 层有 pre，工作者确实尝试 `FltpEnterSetCall` 且被拒，没到 Prepare。还要在 `FilterListLock` 共享侧按摘链规则核实：同卷不同实例，仅尾实例标删、排空并已摘链，未在查询拆卸，过滤器和卷仍在，上下层 SET 行仍合。只有 post、过滤器退出、未证实摘链或首答曾违规改 IOSB 均不能走这条例外（`CreateOwner.c:2196–2217`、`DiskLifecycle.c:3596–3644`）。

`First.Next / NextPre` 分别表示下次尝试位置和已准备边界。复核时为 `1/1`，随后只把前者推进到末尾，成为 `2/1`。工作者调用一次 `FltpSendPendingSet`，由完成钩保存真实结果。派发已返回且真等到 `Done` 才置 `Held`。`FltpBeginSetPosts` 导入实值，再验 `2/1` 和空链，跳过 post 遍历，末检通过后保留标挂、Resume 一次。这里没有本地 Hold。仍须保留两层选择，消费后逆退，不能先等依赖本次 `SetOwners` 的 TeardownComplete（`DiskLifecycle.c:3661–3679,3715–3777`、`ReadSetCompletion.c:206–239,255–269`）。

### 本地完成能证明改名吗

**不能。** 同样是 `COMPLETE / NULL` 和 `STATUS_SUCCESS / 0`，下列两路都不向 FastFAT 发送原 SET，也不调用 `FltpBeginSetPosts`。表中的成功是允许开始回卷的原答；所有者仍须核实原包、取消、视图、当前层和最后结果。

| 比较点 | Dev110：直接答复 | Dev111：首次挂起的实际答复 |
|---|---|---|
| 何时取原值 | 原线程未标挂、未承诺同步、没有挂起史或抢答。直接关窗后、Finish 前存 `DirectComplete` | 已标挂，指定工作者首次 Join 后存 `JoinedComplete`。须仍是首次处理、`WorkerStart` 对应本次位置，尚未调用下一层、未发包 |
| 上层能否有待调 post | 可以。`WITH(X) → 仅 post → COMPLETE` 依次调中层 `(NULL)`、高层 `(X)`，不调完成层及其下方 | 不可以。此前可以只有跳层或未改的 NO，首挂层未必是第 0 层。若先有 WITH，即使两个零也停住 |
| 谁完成 | 原线程等先前各层交还，取回卷后的整对终值，调用一次 `FltpCompleteUnpendedSet`，无 Resume。上层可将成功改报拒绝 | Finish 已开始回卷，不试尾层。工作者以 `FltpHoldPendingSetComplete` 留住未发的标挂包一次，复验后 `FltpResumePendingSet` 一次。原方仍返 `STATUS_PENDING` |

两路都要求原答和当前 CBD 的 `Status`、全宽 `Information` 精确相同，只新增成功且计数为零这一组。记录过的普通层改动即使回滚也挡住成功。首挂另验两处直接上下文为空、`Before` 仍同原输入，无同步欠项。后续工作轮即使重写了 `JoinedComplete` 也不能再用首次资格（`CreateOwner.c:1960–1969,2012–2026`、`DiskLifecycle.c:2219–2239,2359–2362,3194–3287,3398–3411,3564–3588,3665–3707,3767–3775`）。

**旧的错误分支看修正前的状态。** 原 Dev111 的 `FltpValidSetStatus` 只排除 `STATUS_PENDING`、`(NTSTATUS)-1` 和 `STATUS_REPARSE`。即使 Finish 把这三种原答修成 `STATUS_INVALID_PARAMETER / 0`，也不能用修正值通过原答检查。已有原线程同步承诺时，低层本地 COMPLETE 只收错误：交还后、Finish 前取的原 `Status` 须通过上述检查、满足 `NT_ERROR` 且与当前 CBD 的 `Status` 相等，不另比原 `Information`。直接和首挂的旧错误分支还要比对全宽 `Information`（`DiskLifecycle.c:1826–1829,2233–2239,2359–2362,2424–2443,3251–3267,3567–3571`、`ReadSetCompletion.c:138–142`）。

**原 Dev111 的检查没有覆盖所有客户禁值。** 例如原答和当前值都是 `STATUS_FLT_DISALLOW_FAST_IO / 0`。该状态 `0xC01C0004` 的高两位均为 1，满足 `NT_ERROR`，又不在三个排除值中（`sdk/include/psdk/ntstatus.h:1813`、`ntdef.h:715`）。其余条件满足时，这个原答能通过三条旧错误分支各自的状态检查。按 WDK 约定，客户直接或挂起后交 COMPLETE 时，完成上下文须空，状态不得填 `STATUS_PENDING` 或 `STATUS_FLT_DISALLOW_FAST_IO`。这个反例与 Dev110、111 新增的成功分支无关。下文“真错”仅指通过项目检查的原始错误状态。

**交回 IOP。** 直接完成时顶槽未挂，服务走延迟收尾；首挂的 Hold 只把结果存入传输记录，Resume 才清持有权、写原包并恢复完成。正常无取消时，标挂顶槽使 IOP 排原线程内核 APC，服务等 FO 事件取 `FinalStatus`，完成可以早于派发返回。末检失败仍可能持包。系统调用返回和用户 IOSB 是否更新要分别核实，见[同一错误的两种收尾](#同一取消错误为什么等句柄的结果不同)（`ReadSetCompletion.c:145–162,243–269`、`irp.c:1397,1572–1609`、`iofunc.c:3576–3629`）。

**怎样证明物理更名。** 下发一次只能证明尝试。直连示例中要追到同一原包的 `FatCommonSetInformation → FatSetRenameInfo`，核同一父目录、原目标、替换条件和实际目录项变更，再对照完成后的目录及同一文件的新旧名称。已有不同目标且不允许替换可报 `STATUS_OBJECT_NAME_COLLISION`。同目录内新旧名完全相同可直接返回成功，仅大小写不同则另行处理。须分记文件系统原结果、每层 post 改报、服务返回和用户 IOSB；上层改报失败不会自动撤销已发生的更名，Ctx 缓存里的名字也不能代替目录证据（`fastfat/fileinfo.c:997–1024,3106–3133,3189–3202,3210–3215,3330–3379,3571–3585,3693–3703,3958–3994`、`fatdata.c:910–926`）。这里没有实测的物理更名或落盘证据。另见 [Windows 对成功截停的检查](WindowsIo.md#成功截停改名与-verifier)。

### 同步改名遇到取消

先取原 Dev111 私有路径，单层直接答复，除取消外原包和视图均未改。`FltpSameRenameRequest` 在取消锁下检查 `Cancel` 和 `CancelRoutine`，两者任一存在就不通过。若在进入 pre 前已发现，首轮输入检查就可拒入。若在 pre 交还时才见 `Cancel=1`，有两种未发停点（`CreateOwner.c:1855–1858,2317–2374`、`DiskLifecycle.c:2331–2355`）：

* **SYNC** 已留下同步 post。即使是末层，也先在 `DiskLifecycle.c:2493` 复核，再看遍历是否结束。失败保留承诺，停在 `SetDriveLowerStopped`。通过后到第 2526 行发送前还要再核。
* **NO** 没有本层 post。直接走完时仍要过普通发送检查，第 3908 行可挡住跳栈下传。两种停点都保留未发包，不能把内部诊断当成 `STATUS_CANCELLED` 交给 IOP。

**已发的 SYNC** 复制下槽，装成功、错误和取消都通知的完成钩。下层返挂起，原线程先以 UserMode 等 `Done`；若遇 `STATUS_USER_APC` 或 `STATUS_ALERTED` 且事件尚未通知，才尝试 `IoCancelIrp`。未等到 `WAIT_0` 还要转内核非警醒等待；内联完成也要等。截留会合后取实际 IOSB，锁下另采 `CancelledAtJoin`，它可撤销专用查名资格，不能代替下层结果。客户的 `FltIsIoCanceled` 另读活包的当前字节，受[访问期限](#哪些-post-可以查取消或新名)限制（`ReadSetCompletion.c:49–108`、`DiskLifecycle.c:2537–2549`）。对照 [Windows 的发前判定和发后等待](WindowsIo.md#取消位会阻止改名下发吗)。

### 两个独立的源码对照

下列是早期两件的各自起点。它们都没有生产入口或实编记录。累计线在 Dev113、114 依次采用单层 NO 和同步发送检查，行号见[六步改动](#dev112-至-dev117-的六步改动)。

* **`SetSendState`** 的父本是 Dev102 加最初的 `SetProducerEntry`。原 Dev111 仍无阶段查询。对这三份源码取单层直接 SYNC，内联完成和先报挂起均只下发一次，重名错误也欠 post。post 返 MORE 另等一次交还，不重调。该件的两个字节占原传输记录尾垫，i386 / AMD64 偏移为 `26、27 / 42、43`，长度仍为 `28 / 48 B`，仅为同构型布局推算（该件 `ReadSetCompletion.h:6–38`、`ReadSetCompletion.c:53–139`、`DiskLifecycle.c:2516–2594,3139–3176`；原 Dev111 `DiskLifecycle.c:2997–3084,3118–3136,3439–3466`）。
* **`SetDirtyNo`** 的父本是原 Dev111。Dev102 和原 Dev111 在同次 Set → Clear 且输入不变时可再验直发，仅 Set 后答 `NO / NULL` 则停在 `Changed`。该件只放宽后一种答复，未移植 [Windows 的同值写回和名称缓存处理](WindowsIo.md#只标-dirty-就返回-no会怎样)（该件 `CreateOwner.c:1960–1978`、`DiskLifecycle.c:2218–2263,2899–2963,3983–4043,4071–4100`）。

### Dev112 至 Dev117 的六步改动

从原 Dev111 顺次累计。从本节到[交还原包时 FSP 退出了吗](#交还原包时-fsp-退出了吗)为止，项目源码的行号均取 **Dev117**。沿用[私有首发的前提](#dev111-的私有改名入口)，在 IOP 仍持同步文件锁、尚未透传时推演。`FltpDispatchReadyRename` 仍只有定义和声明（`Interface.c:340–371`、`SetSnapshot.h:919`）。

1. **Dev112 先查 pre 原答。** 首段、原线程承诺后的余层和首挂工作者的余层，各有直接和挂答两路。直接 WITH 取本次输出 X；PENDING 后交 WITH 取答复 Y，原 X 必须为空。即使 `X=Y≠NULL`，也可能已经压入 Y、推进游标才因 X 停下，不能把这一层再压一次。挂答不能交 SYNC。改名 COMPLETE 的 `C01C0004` 在修正或回卷前就被挡住，补上[原 Dev111 的缺口](#本地完成能证明改名吗)；下层和 post 的同码不受这项 pre 检查。将 `103`、`104`、`FFFFFFFF` 修成 `C000000D / 0` 也不能替代真实原答（`CreateOwner.c:1879–1895,1981–2055`、`DiskLifecycle.c:2176–2223,2275–2279,2491–2494,2554–2561,3991–4017,4113–4145`）。
2. **Dev113 只放行同值的单层 NO。** 唯一入选的第 0 层确实调用，直接 `NO / NULL`、无抢答、无待调 post。回滚前只许公开 Dirty 位有别，记 `DirtyNo`；Finish 留 `PreDirty`、清公开位，直发前再核原绑定、IOPB、相关对象、完整 IOSB 和原系统缓冲声明全长。声明须恰到名字末尾，`new.txt` 为 26 / 34 B，多两个零也不合。通过后先退层、归槽，再跳栈一次，照交下层实返。旧归槽函数无返回值，不能由调用它推出预约必已归还。多层只调到一层、WITH、挂答或 SYNC 均不得借用（`CreateOwner.c:1981–1991`、`DiskLifecycle.c:2134–2137,2281–2297,2994–3079,4356–4365,4416–4424`）。
3. **Dev114 分开尝试和交还。** 只看原线程已承诺、顶槽未标挂的同步传输。`FltpQueryRenameSend` 在独占的活记录上区分 `Unsent`、`Outstanding`、`Joined`、`Resumed` 和 `Unknown`。`Calling` 只说明已尝试，缺同包截留或会合凭据时保留 `Busy`，不读输出。即使已 `Joined`，若 `FltpBeginSetPosts` 不能导入独立有效的结果，仍停在 `Recovery`，须另有合法失败结果才能收尾。查询不给重发权（`ReadSetCompletion.c:41–69,86–137`、`DiskLifecycle.c:2333–2341,2569–2646`）。
4. **Dev115 把栈位检查提前。** 在选择、快照和首个 pre 前核 `2 ≤ StackCount ≤ 125`、`Size ≥ IoSizeOfIrp(N)`、当前位置 N 和真正的第 `N−1` 槽（从 0 起）。小包即使多配了槽也不移动顶槽；126 会在完成末尾走到 128。这里拒绝可得 `BuildFailed`，还须核接收者、状态和空 Run 才能交还未用输入。不能据此保证深栈普通转发可完成。包的槽数与线程可用内核栈分开检查（`DiskLifecycle.c:1794–1825,1971–1978,4527–4533,4634–4643`、`CreateOwner.c:2330–2350`）。
5. **Dev116 让发送助手先返回。** 原方仍握顶槽、未回卷，且尚未承诺或尚未撤权时，在回滚前比较整块 IOSB 和相关对象的大小、事务字段。`OrdinaryChanged` 一经置位就保留，覆盖首次直接 SYNC 及未撤权的直接余层。先分出挂答或尾段拒入的受限续发；有原始差异的 `SendReady` 仍走旧包装。其余才由 `FltpSendForIssuerPosts` 从未发开始，须本次实返和现场均为 `Posts`、查询为 `Joined`，返回后原线程才进第一次 post 回卷。仍查 `0x2000` 余栈，未测节省了多少栈（`DiskLifecycle.c:2245–2298,2612–2621,3746–3792,3833–3868`）。
6. **Dev117 逐层核交还。** 仅跟踪已发的原线程回卷，含上面三路。本地完成和工作者用各自的交还条件。`IssuerWalk` 记整条链，`PostStep`、`PostExit` 记本层走到哪一步、怎样退出。见[挂答后的逆序](#挂答以后按哪条链回卷)（`SetSnapshot.h:118–180`、`DiskLifecycle.c:3124–3154,3446–3455`）。

**同样只调一次 Set，若改答 SYNC 呢？** Dev117 先留下同步 post，随后因 `PreDirty` 停在 `SetDriveChanged`，尚未下发。IOPB 另存浅副本，原缓冲另比头部到叶名末尾的字节。只改 IOPB 的覆盖位会留下 `IopbChanged`；只在原址改最后一个 WCHAR，即使未标脏也可由 `Buffer.PreChanged` 截住。三例均不能丢掉已欠的 post 或改走透传（`DiskLifecycle.c:1848–1894,2098–2114,2211–2248,2281–2297`、`CreateOwner.c:1883–1893,2354–2362`）。只标脏的一例到 [Dev123](#dev123-只标脏再直接要求同步) 才有条件下发。对照 [Windows 的同值写回与原址改字](WindowsIo.md#同步改名只标-dirty-或原址改字)。

### Dev117 的一次成功和一次重名

**只换目标是否存在。** 假设实例已附加，按 Ctx 的 `CtxInstanceSetup` 用 KEEP 装好 INSTANCE，释放申请引用；[打开 A](#首次打开有几份上下文引用) 后已有流、柄和文件上下文。A 指向 `\d\a.txt`，有 `DELETE`，同步非警醒。两次从相同源名分别开始，均给类 10、无根句柄、`ReplaceIfExists=0`、目标叶 `b.txt`（10 B，整份 22 / 30 B）。只有一层，照样例直接答 `SYNC / NULL`，无改参、挂答、取消、oplock 待办、计数写入或 post 改报。只假定这组回调行为，原版 Ctx 仍过不了登记（`CtxInit.c:754–885`、`operations.c:649–703`）。

**共同的下行。** `NtSetInformationFile` 清 FO 事件，捕获输入，`iofunc.c:3488` 把覆盖位抄入 SET 栈。假设上文五参到达首发处后转入私有入口，`FltpRunFirstSetPre` 先准备第 0 层，再调 pre。返回后 `FltpPushSetPost` 记空上下文和前驱，`Promised` 成立。末层仍须复核原包，才有 `SendReady`。`FltpSendForIssuerPosts → FltpSendSetRename → FltpSubmitSetRename → FltpSendSynchronousSet` 清掉传输记录的 Lower，复制下槽，装三种结果都通知的钩，记 `Calling`，向 FastFAT 交一次原 SET（`CreateOwner.c:1941–1998,2387–2418`、`DiskLifecycle.c:2052–2059,2544–2552,2602–2656,3772–3791`、`ReadSetCompletion.c:86–96`）。

1. **目标空闲，改名成功。** `FatFsdSetInformation → FatCommonSetInformation → FatSetRenameInfo`。从栈取覆盖位，从原系统缓冲取叶名，沿源 FCB 的父目录查找。设文件系统各步成功，构造新目录项，弃原 FCB 全名、重建名字，置 `FO_FILE_MODIFIED`。`FatCompleteRequest → IoCompleteRequest → SynchronousSetCompletion` 截住 `STATUS_SUCCESS / 0`。原线程会合后 `FltpBeginSetPosts → FltpRunSetRenamePosts → CtxPostSetInfo`，取实例、[另查规范名](#同步-post-怎样取得新名)，成功才更新；FINISHED 后恢复原 SET。系统调用返 0，IOP 尝试写用户 IOSB `0 / 0`，置 FO 事件并记 `FinalStatus`。
2. **已有另一个普通文件 `b.txt`，不许替换。** 同一路到 `FatSetRenameInfo → FatLocateDirent`，命中已有目标，`fileinfo.c:3375–3379` 在替换前报 `STATUS_OBJECT_NAME_COLLISION`。仍经 `FatCompleteRequest → IoCompleteRequest → SynchronousSetCompletion`。原线程会合，导入 `C0000035 / 0`，撤销专用查名资格，仍到 `CtxPostSetInfo`。样例第 757 行见负状态就转出口，不取 INSTANCE、不查名、不改槽。FINISHED 后同样恢复一次。服务返 `C0000035`；此例顶槽未标挂，IOP 不写用户终值，不置 FO 事件，也不写 `FinalStatus`。用户 IOSB 原填 `0x11223344 / 37` 可两项照旧。

两例取正常内联完成。FastFAT 见 `fatinit.c:165`、`fileinfo.c:327–361,997–1024,1067–1079,2935–2944,3106–3133,3354–3379,3695–3703,3746–3751,3896–3921`、`fatdata.c:910–926`。`Information=0` 来自原包清零且无其他写者；用户 IOSB 只经探测，未拿来初始化原包。此 SET 无 `IRP_INPUT_OPERATION`，不把系统缓冲的名字反抄到用户输入区。换成同名短路也可能交回 `0 / 0`，要证明确有改名，仍须核同一文件和目录项。

**钩与恢复各一次。** 同包钩先记 `Intercepted`，置传输的 `Done`，以 `STATUS_MORE_PROCESSING_REQUIRED` 截停第一次完成。派发返回且真等得 `STATUS_WAIT_0`，复核包、深度和顶槽，才取整对 IOSB、锁内采取消位、记 `Joined`。原值另留 `LowerResult`。post 入口为同一 CBD、本层对象、NULL、第四参 0。末验后 `FltpResumeSetRename → FltpResumeSynchronousSet` 清借用指针、写终对、清顶槽挂位，再调一次 `IoCompleteRequest`。IOP 重取挂位，服务走延迟收尾，只调一次 `IopCompleteRequest` 并解锁。即使下层先返 `103` 且随后合规交还，原方也交终值；另见[真正把顶槽标挂的差别](#同一取消错误为什么等句柄的结果不同)（`ReadSetCompletion.c:56–69,96–161`、`DiskLifecycle.c:2626–2646,3318–3322,3505–3522`、`irp.c:328–389,432–436,521–576,729,1388–1442,1572–1586,1895–1903`、`iofunc.c:3348–3401,3576–3629`）。

### 同步 post 怎样取得新名

**先看客户是否会问。** 本节沿用 Dev117；带取消位的例外见 [Dev120](#dev120-真实完成后在原线程查名)。 [CtxPostSetInfo][setpost] 先验 `NT_SUCCESS`，再对本层 `TargetInstance` 调 `FltGetInstanceContext`。两者通过才在 `operations.c:800` 用同一 CBD 问 `NORMALIZED | QUERY_DEFAULT`，没有先问 `FltIsIoCanceled`。低层 post 把错误改报成功可让上层走到这里，不能补出下层的真实成功。

**再看谁能发。** Dev117 的专用路径只给原线程、非警醒、非本地、非受限的正常同步层。下层须恰为 `STATUS_SUCCESS`，会合未见取消，未撤权；原打开、有效输入和本层视图仍合，`Before`、当前 CBD 与下层的状态和全宽计数均同。只认当前线程最内层作用域、同一 CBD、同一实例和 FO、已打开且未挂未答的 post 窗口。提前交还后，哪怕回调尚未返回，也不再可用。普通层、工作者、本地成功和排空均无此权（`DiskLifecycle.c:2662–2688,3291–3304`、`CreateOwner.c:1735–1749,2452–2459`、`InstanceContext.c:1689–1728`）。

1. `FltpTryPostRenameName` 防同一 CBD 递归。命中后只有 DEFAULT 可另发；CACHE_ONLY 可报未命中，不回普通查询。未匹配时，普通路径也会因这个仍锁定的 FO 忙而拒绝，避免在 `IoQueryFileInformation` 重取同一把锁（`Misc.c:246–323`、`InstanceContext.c:1225–1240,2110–2185`）。
2. PASSIVE、APC 可用、无顶层 IRP、余栈足，核卷、挂接、流头及下方无须经过的查询回调或名称提供者。另引 Lower，`QueryPostNameInformation` 对原 FO 新建 KernelMode QUERY IRP、非分页缓冲和事件，直发类 48。即使内联也等本次事件，取**查询包**自己的结果和长度。其 `Cancel` 非零先按查询取消处理，不重试；若打开或目标复验失败，仍可改报 `STATUS_FLT_INVALID_NAME_REQUEST`。原 SET 的取消位没有传给新包（`Volume.c:648–708,728–827`、`InstanceContext.c:1733–1783,1807–1874,1893–1919`）。
3. FastFAT 按 FCB 取全名，必要时重建。首缓冲 512 B，含 4 B 长度头。例如完整路径长 510 B，首轮只装下 508 B 路径，长度头仍填 510。FastFAT 把剩余量置为 −1，再按溢出交回 `Information=512`。管理器校验后按 514 B 只重查一次。成功须复核本次全宽返回量、完整偶数字节长和绝对路径，拼卷设备名后才交出一份名称引用。没有类 9 回退，也不能把 `b.txt` 或 `FO->FileName` 当作答案（`fileinfo.c:558–564,671–695,1572–1653,1706–1709`、`InstanceContext.c:1785,1893–1943,1975–2057`）。对照 [Windows 缓存命中与独立查询](WindowsIo.md#改名后谁另发查名请求)。

**对上层 Ctx 有什么影响。** 设同一实例、同一流另有独立打开 B。上述查询及后续操作都成功时，锁内改已有 `STREAM.FileName`，替换 A 的 STREAMHANDLE，再给新槽写 `FileName`。B 的柄槽不动；只取已有 FILE，`FILE.FileName` 保留实存值，未必以 `a.txt` 结尾。三个打开、清理、关闭计数在本次 SET 均不递增。查名失败会跳过这些更新，写柄名失败却可能已经换了槽、改了流名。常规出口归还已取的 INSTANCE、FILE、STREAM、STREAMHANDLE 和名称引用，不把辅助错误写回 SET（`operations.c:805–824,852–906,915–995,1029–1078`、`CtxStruc.h:95–178`）。

### 挂答以后按哪条链回卷

**从 0 起，按高度递减。** 设 0 直接 SYNC，1 先 PENDING、后以 `FltCompletePendedPreOperation` 交 `WITH(Y)`，2 只有 post。0 的承诺在先，原线程亲自等 1，早答也要 Join，不发布工作者。1 用 Y 入链，2 在准备时压 NULL。受限续发另验通过，固定 `ContinuedPre=3`，撤销专用查名资格，下发一次。回卷按 `NextPost → PreviousPost` 走 **2(NULL) → 1(Y) → 0**。若 2 已获准排空，则用独立副本只还这一层；它不能拿 1 的旧答位当自己的交还（`DiskLifecycle.c:2052–2059,2419–2495,2538–2561,3210–3265,3746–3764,3850–3855`）。

**以 1 的正常 post 为例。** `FltpRestoreSetPost` 把共享 CBD 的 `Iopb` 指回本层入参，置 POST，当前整对结果存入 `Before`。普通层另借 `SetCalls`，同步层另借 `SetOwners`；回调返回先弹作用域，成功才还本轮保护。下表按 `Pended / Replied` 列两次读数：Return 持锁处理完本轮决定时，以及直接交还或 Join 成功并记入 `PostExit` 后。退出字节取后一时点，用十六进制（`CreateOwner.c:1031–1081`、`SetSnapshot.h:145–151`、`DiskLifecycle.c:2064–2068,2697–2722,2732–2775,2835–2883,3318–3455`）。

| 本层怎样交还 | 锁内 → 交还后 | 交还后 `PostExit` | 能否换头 |
|---|---|---|---|
| 直接 FINISHED，无抢答 | `0/0 → 0/0` | `59` | 仍要验身份、适用视图和 Finish |
| MORE，Return 在锁内已见本轮答复 | `1/1 → 1/1` | `BA` | 真等 `Reply.Ready`、锁内核双位并关窗，Join 成功才到右端；仍须复核 |
| MORE，Return 在锁内尚未见答复 | `1/0 → 1/1` | `9A` | 同上。答复赶在开始等之前也属这一行 |

MORE 只交还一次，不重调本层。所有客户访问须在直接返回或唯一 `FltCompletePendedPostOperation` 入口前结束。正常 FINISHED 改报的合法结果上传；非法的 `103`、`104` 或 `FFFFFFFF` 连计数一起退回本层 `Before`。查名资格在回退前检查，失去后不随结果复原。若上表的 1 返 MORE，0 仍收 post。只有结束编辑、实际换到前驱后才记 `Retired`。弹域失败则头和执行保护仍在，不能跳过 1（`DiskLifecycle.c:2071–2077,2762–2775,3331–3357,3427–3445`、`SetSnapshot.h:475–508`）。

**空头还差一次末验。** 最后一层确已退头才记 `Done`，再核发送、原方、闭窗、作用域和终值。末验失败记 `ReviewStopped`，恢复函数正常返 FALSE 记 `ResumeStopped`，两者仍持包，旧的复制结果和退层检查也不放行。消费后才逆退选层保护。未发或本地未结清需 `Unsent`，持包或归属冲突需 `Stopped`，发布后未结清需 `Worker`。**三者均无真实实现。** 缺完成通知、缺答复或等不到 Start 甚至到不了接手点；同址答窗也无轮次号可排除过期答复（`DiskLifecycle.c:2781–2787,3532–3537,3699–3738,3886–3908,4454–4501,4589–4597,4652–4664`）。

### 交还原包时 FSP 退出了吗

**传输的 `Done` 只供等这一次截留。** 上面的内联例可在 `FatFsdSetInformation` 清顶层 IRP、退出文件系统前就进入完成钩，下调返回才跨过这段尾部。同步普通文件可以等资源，不能从争用推定排队，也不能从 `103` 反推一定用了文件系统工作线程（FSP）。若实际经 `FatFsdPostRequest` 标下槽、排队，`FatFspDispatch` 可在原派发返回前后进入 `FatCommonSetInformation`。须另证 oplock 等待、取消回调、重排都已交清，只剩一次有效的最终完成（`fileinfo.c:327–361,851–960,997–1024`、`workque.c:35–85,131–143,219–268`、`fspdisp.c:81–105,239–242`）。

* **本次包和打开。** `NewName` 还可指向原缓冲。改名结束放掉 FCB、VCB 锁后，`FatCompleteRequest_Real` 仍调用 `FatUnpinRepinnedBcbs`。是否读取 `VcbState` 取决于写穿标志、VCB 指针等条件。随后删除本轮 `IrpContext`、写结果、完成原包。正常末轮此后不再取本次 FO、缓冲或包。完成钩以置事件为最后一次共享访问，等待方可以先于发信方退栈继续（`fileinfo.c:1057–1079,3116–3133,3896–3921`、`fatdata.c:888–926`、`cachesup.c:1476–1507`、`ReadSetCompletion.c:56–69`）。
* **原卷设备和代码。** FSP 入口从下槽保存 `VolDo`。SET 回来后清线程顶层、退临界区，仍用这个指针调 `FatRemoveOverflowEntry`。有项就减溢出数、摘头，换下一份请求沿用原卷设备；无项才减 `PostedRequestCount`。即使减到零，仍要用该设备内的锁到 `fspdisp.c:480` 解锁，再从助手和工作函数返回。续取的 IRP 另算，即使 FO 相同，也须按那次请求保活（`workque.c:308–370`、`fspdisp.c:381–443,452–482`）。

**因此两例用同一条退场条件。** 本次借用全已结束、同一挂载持续有效、卷设备保到最后解锁且各方代码保到各自退出时，FltMgr 可还完 post 并恢复原包，无须等 FSP 处理完别的请求。IOP 的两份设备引用只到派发返回；实例退完、帧已脱离、FO 事件已置，都不能证明 FSP 已退。`VcbGood` 且非强制时卸卷检查早退；强制路径另查 VPB 引用和打开计数，未见等待上述队列或每个 SET 工作项另持卷设备引用。一次挂载检查不能覆盖这段间隔（`iofunc.c:136–145`、`strucsup.c:2884–3017`、`VolumeDetach.c:145–177,213–239`）。

### Dev118 首挂成功后哪些层收到 post

**原 SET 没有发给 FastFAT。** [Dev117](#本地完成能证明改名吗) 在首挂答成功时要求待调链为空（Dev117 `DiskLifecycle.c:4023–4029`）。累计 Dev118 允许还欠较高层的普通 post。从本节到[预约归还](#预约归还与原包消费)各取所标版本，假定[私有首发条件](#dev111-的私有改名入口)成立，Native FAT ON，原生 MSVC i386 或 AMD64、默认有符号 `char`，管理器和 FastFAT 为 WS03 SP1，配套内核为 SP4。

1. 从高到低，0 答 `WITH(H)`，1 只登记 post，2 未获准进入，3 首次 `PENDING`，随后交 `COMPLETE / NULL`、`STATUS_SUCCESS / 0`。即使早答，原线程也要移交唯一原包、标挂、发布，派发返 `STATUS_PENDING`。指定工作者在 `FltpJoinFirstSetPre` 等到真实答复，关窗后、Finish 前保存 `JoinedComplete`（`CreateOwner.c:1935–1955,2002–2009,2040–2055`、`ReadSetCompletion.c:195–217,480–490`）。
2. 只认首次答复，原输入、原答、当前结果均为 `0 / 0`，直接输出和答复上下文都为空，无编辑、同步承诺或发送。`FltpOrdinaryRenameDebts` 从 `NextPre−1` 即 3 开始，先核 3 自己的 NULL，跳过 2，沿真实前驱核 1、0。3 不入链，更低层不再进 pre（`DiskLifecycle.c:4017–4069,4300–4336`）。
3. 工作者对标挂包做一次 `FltpHoldPendingSetComplete`，不再 `FltpBeginSetPosts`。只调 **1(NULL) → 0(H)**，MORE 即使早答也要等交还。末验仍核原标挂包，再以最终整对结果 `FltpResumePendingSet` 一次。0 可改报拒绝；全程没有文件系统改名，也没有专用查名资格（`DiskLifecycle.c:4148–4151,4183–4188,4231–4259,4651–4655`、`CreateOwner.c:2198–2209`、`ReadSetCompletion.c:273–299`）。

### Dev119 原包带取消位怎样下发

**先核五参从哪里来。** `NtSetInformationFile` 仍锁着原同步 FO。`IopTryNativeReadSet` 直接调 `FromProducer(Frame, Irp, File, Lower, SourceMajor)`，末参为 `IRP_MJ_SET_INFORMATION`。生产 `FltpDispatchNativeReadSet` 就绪时仍跳栈透传。私有 `FltpDispatchReadyRename` 只允许在这次首发、尚未回调或下传时原样接五参，另加第六参 `FLTP_RENAME_TAKERS`。它不占路由槽，仍缺 `Unsent`、`Stopped`、`Worker` 接手者（`iofunc.c:134–145,3291–3300,3506–3515`、`nativefatreadset.h:61–73`、`Interface.c:340–371,377–399`、`SetSnapshot.h:933–966`）。

**先有承诺，后查能否发送。** `FirstSetInput` 见取消位或例程就拒绝本次进入。准入后临调 pre 又采一次；此时才见异常仍可调用，但拿不到 `CleanTurn`。只取同步非警醒、确实调用一层、无挂答或抢答、无 Dirty 和编辑、上下文 NULL。Pop、Leave 后核直接交还，回滚前比整块 IOSB，Finish 成功才记 `DirectPre`（`CreateOwner.c:1868–1871,1931–1945,1965–2037`）。

* **直接 `SYNC / NULL`**：Finish 已用 `FltpPushSetPost` 压入第 0 层，置 `Promised` 和 `SetSyncPromised`。即使是末层，`FltpRunSyncLowerSetPre` 仍在遍历末采样，记 `SetReviewedSync` 或 `SetCancelledSync`。`FltpSubmitSetRename` 再查；前次为 1 须仍为 1，前次为 0 可在此首次见 1。通过才保留原位发一次，必须等同包交还并履行 post。Dev119 提交或会合见 1 即撤销专用查名资格，发后清零也不恢复（`DiskLifecycle.c:2219–2254,2593–2614,2677–2719`）。
* **直接 `NO / NULL`**：无承诺、无待调 post。末检通过、退层成功后调用归槽函数，再跳栈一次；原样交出下层派发值，含 `103`。本层不挂完成钩、不等、不 Resume。旧归槽函数没有返回值，另见 [Dev121 的预约回执](#预约归还与原包消费)（`DiskLifecycle.c:4546–4559,4610–4619,4817–4825`）。

两路发前都在取消锁内分读 `Cancel`、`CancelRoutine`，放锁后再审。例程非空或字节为 `02`–`FF` 即拒；放行 `01` 还须即时取得共享锁，核全卷只有这一实例、原 SET 行和设备连接仍合、无名称提供者。多层、挂答、同值 Dirty NO 均不能借用此例外。拒发保留原包及已有义务，不能据此合成 `STATUS_CANCELLED` 或改走透传（`DiskLifecycle.c:2419–2435,3069–3119,4846–4853`）。

### Dev120 真实完成后在原线程查名

**沿用 Dev119 的发送条件，只增加尝试查名的机会。** 取上面的单层直接 `SYNC / NULL`。`FirstSetInput` 已通过，以下四位依次是原 SET 在**临调 pre 前、遍历末、提交、会合**的 `Cancel`。假设无取消竞争，其余检查通过。这些是源码条件，不能据采样确定谁改了位或排除间隙内的变化。

* `0110`、`0010`：带 1 实发，会合已清。提交时的局部值仍在。
* `0111`、`0011`：带 1 实发，会合仍为 1。只能接受精确的 TRUE，例程另验。
* `0001`：直到会合才见 1。提交为 0 时就须补做单层复核，不能事后补证。补查失败本身不拒发。

这五种都还要核下述交还及 post 条件。`0000` 沿用原资格。`010—` 在提交前已清回 0，停在 `RenamePostsUnsent → SetJoinUnsent`，保留同步承诺和 post 头，零发送、零完成，没有会合样点（`DiskLifecycle.c:2425–2441,2600–2620,2684–2718,3090–3164,4107–4111`）。

**同取 `0110`，再做[两次独立的同目录改名](#dev117-的一次成功和一次重名)。** 已打开 `\d\a.txt`，类 10，目标叶 `b.txt`，不替换。假定两次下层均先返 `103`，下槽传回挂位 1，首次等即得事件，post 不改报。`I` 表示原 SET 的全宽 `Information`，例中原包清零且无计数写入时为 0。

1. **目标不存在。** `FatSetRenameInfo` 成功建立新目录项、重建 FCB 名称，原包交回 `STATUS_SUCCESS / I`。原线程 post 可在下述窗口用同一 CBD、同一 FO 另查新名。按 [CtxPostSetInfo][setpost]，查名和更新都成功才看到流和本次柄槽记新名，已有 FILE 保留原记录。还须核同一文件的目录项；原名与目标完全相同也能报成功。
2. **已有另一个 `b.txt`。** `FatSetRenameInfo` 返回 `STATUS_OBJECT_NAME_COLLISION / I`（`C0000035`）。仍调正常 post，样例在 `operations.c:757` 就退出，不取实例上下文，不发查名包。若下层真交 `STATUS_CANCELLED / I`（`C0000120`）也照交。后续改报成功不能补出查名资格（`fastfat/fileinfo.c:3197–3203,3375–3379,3695–3703,3896–3921`）。

**怎样核对同一次完成。** 分开跟踪传输记录的 `SendPhase` 和查名用的 `NameCheck`（`ReadSetCompletion.h:16–40,60–77`）。

1. `FltpSendSynchronousSet` 复制下槽、装成功、失败和取消三种通知，记 `SetSyncCalling`，只发一次。`SynchronousSetCompletion` 核同包才记 `Intercepted`，置本次 `Done`，以 `STATUS_MORE_PROCESSING_REQUIRED` 截停。额外审查从 `SetNameWatching` 开始，钩中还核深度、位置、顶槽地址、设备和精确成功，才到 `SetNameCaught`（`ReadSetCompletion.c:64–92,118–142`）。
2. 下层派发返回后，内联也要真等 `Done`。返 `103` 时若首次 UserMode 等待未得 `STATUS_WAIT_0`，立即放弃附加审查。仅 `STATUS_USER_APC` 或 `STATUS_ALERTED` 且升到 APC_LEVEL 采得事件未置时尝试 `IoCancelIrp`，随后仍须 KernelMode 非警醒等到事件。事件电平或取消调用的返回值都不能替代交还，随后等成也不恢复本次附加资格（`ReadSetCompletion.c:141–180`）。
3. 复核同包、截停、深度和顶槽，才取实际 IOSB，锁内另采 `CancelledAtJoin`，记 `SetSyncJoined`。缺回执停在 `Busy`，不读局部结果；已会合但 `103`、`104`、`FFFFFFFF` 等不能交给 `FltpBeginSetPosts` 的终值进入 `Recovery`。两者均不得重发。合法失败仍带完整计数交给 post（`ReadSetCompletion.c:173–192`、`DiskLifecycle.c:1851–1855,2345–2354,2715–2748`）。
4. **查名另验。** 须同次 `SetNameCaught`、会合精确成功、派发值与下槽传回的 `PendingReturned` 为 `0/0` 或 `103/1`，原槽逐字节、FO、线程、模式、APC 环境、指针及标志都合，才有 `SetNameJoined`。提交或会合见 1 时，原打开仍合且未撤权才记 `SetCancelJoined`。这些检查失败不会覆盖已取得的合法 SET 结果（`ReadSetCompletion.c:186–212`、`DiskLifecycle.c:2732–2748`）。

**查询只在原线程本层调用期间开放。** `FltpSendForIssuerPosts` 返回后，`FltpRunSetRenamePosts` 正常 Restore 成功，才从 `SetCancelJoined` 进 `SetCancelPost`。只在 `SetStepCall`、当前线程最内层、原 CBD 未挂未答时，复核同步头、原打开、卷成员、视图及 `Before`、CBD 与 `LowerResult` 的整对相等。观察到编辑即撤权。`FltIsIoCanceled` 另读绑定的当前字节；`0110` 若未再变化就读 0。客户访问必须在 FINISHED 返回或唯一 `FltCompletePendedPostOperation` 入口前结束，早答也一样（`DiskLifecycle.c:2764–2798,3169–3192,3492–3556,4096–4106`、`CreateOwner.c:274–287,1743–1778,2490–2498`、`SetSnapshot.h:520–540`）。

`FltpTryPostRenameName` 命中后不重取同步 FO 锁。PASSIVE_LEVEL、APC 可用、顶层 IRP 为空、栈和目标均合时，`NORMALIZED | QUERY_DEFAULT` 才可经 `QueryPostNameInformation` 另建 KernelMode 类 48 QUERY，独用缓冲和事件。`CACHE_ONLY` 不发。新包自己的 `Cancel` 可令查询失败；错长、目标复验失败也不给名字。合规溢出至多重查一次，无类 9 回退。样例查名失败跳过更新，不改 SET（`InstanceContext.c:1691–1792,1831–1883,1904–1952,2006–2048,2119–2195`；对照 [Windows 名称缓存和 QUERY](WindowsIo.md#改名后谁另发查名请求)）。

两例均沿用 [Dev117 的逐层交还](#挂答以后按哪条链回卷)：Pop、Leave，直接交还或 MORE 后实际 Join，复验、Finish、退头。合法 post 改报可上传，非法改报整对回滚。终审通过后 `FltpResumeSetRename → FltpResumeSynchronousSet` 只恢复原 SET 一次（Dev120 `DiskLifecycle.c:2863–2885,3567–3694,3739–3756,4124–4146`、`ReadSetCompletion.c:218–238`）。

### 预约归还与原包消费

**原 `SetSlotReceipt` 旁支从 Dev119 分出。** Dev120 没有叠加这份补丁，`FltpReturnFirstSetExecutor` 仍为 `VOID`，调用一次不能证明槽已归还（`ReadSetCompletion.c:641–646`）。累计 Dev121 在 Dev120 上移入归还检查，保留上述取消和查名条件。本节除注明原旁支外，以下行号取 Dev121。

**先看按值返回的 `Result`。** `FltpRunPublishedRename` 遇首挂发布 `SetJoinPublished`，或保留普通 post 发出原包 `SetJoinPostPending`，原方都只凭局部值返 `STATUS_PENDING`。后者由完成路径发布。请求外块可能已经释放，原方不得回看、补记回执或归槽。指定工作者在续办和交接返回后自行 `PutFirstSetSlot`（`DiskLifecycle.c:4671–4698,4940–4955`、`ReadSetCompletion.c:411–443,574–584,727–754`）。

**首挂以后，谁接着处理改名？** 取类 10 改名、同步非警醒文件，低层 L 交 `PENDING / NULL`。客户用原 CBD 调一次 `FltCompletePendedPreOperation`（Windows `#49`，RVA `D1A0`），交 `NO / NULL`，或先填 `STATUS_ACCESS_DENIED / 0` 再交 `COMPLETE / NULL`。两边接口均为 `VOID`，L 都没有 post。卷未开名称缓存，无标脏、改参、其他任务或取消例程。下表先取 `Cancel=0`。若有上层 H，设其 post 正常 FINISHED 且不改报。

| L 挂起时 | [Windows 宿主 AMD64 静态推演](WindowsIo.md#首挂改名由谁续办)（`10.0.26100.9974`） | Dev121 私有源码 |
|---|---|---|
| 只有 L，无同步承诺 | `AD54` 起在 pre 前标挂，`B774` 看调用前快照。原分派不等，返 `103`。答复线程在 `#49` 内经 `D271/D290` 续办：NO 复制栈、退 CBD，在 `BDD1` 送一次，无本帧完成钩；拒绝在 `BFE7` 本地完成一次 | L 返回挂起后才移包、标挂、发布，原分派也返 `103`。答复者只交答。指定 System 工作者等 `Ready` 并 Join；NO 发一次、截停，内联也等 `Done`；拒绝只 Hold。工作者保留挂位，用实收结果或原拒绝 Resume 一次 |
| 同帧先有 H 直接 SYNC | `#49` 在 `D2E7/D2F7` 存决定和上下文，`D303` 通知。原线程在 `B786` 等答，`BE76` 清本栈标记。NO 发一次并截停，下层返 `103` 才到 `C1A0` 再等；拒绝不发。调 H.post 后在 `62C1` 完成，返终值 | 原线程自己 Join，不因 L 标挂或发布。NO 受限续发一次并截停，内联也等完成；拒绝不发。原线程把真实下层结果或原拒绝交 H.post，完成一次并返终值 |

**早答**取判挂前已经交答，项目由 `ReturnSetTurn` 发 `Ready`；**晚答**取第一行原分派已退、第二行原线程已在等答，此时由 `PublishReply` 发信号。第一行早答时可先完成、后返 `103`。已通知的等待可立即满足，项目仍须 Join。客户交还后不得再用 CBD，发布后原方也不得回看包。

若入 L 时 `Cancel=0`，交答时已是 1 并保持，Windows 这两行走法不变。Dev121 第一行在 `FltpMarkedRenamePacket` 复查停为 `SetPublishedReviewStopped → SetWorkerMarked`，未发、未 Hold，派发仍返 `103`。第二行拒绝在本地完成前停于 `SetDriveComplete`，NO 在遍历末停于 `SetDriveLowerStopped`。两者都交 `Unsent`，还欠 H.post，终值未定。两边均不凭这一位合成取消。另见[首挂拒绝的独立改动](#首挂拒绝时取消位已经置位)和[Dev127 的适用条件](#dev127-首挂拒绝时谁完成原包)。

Dev121 `CreateOwner.c:1024–1083,1121–1136,1161–1167,2003–2006,2041–2048,2060–2094`、`DiskLifecycle.c:2435–2443,2527–2548,2601–2631,3853–3864,4058–4083,4126–4148,4194–4197,4255–4271,4380–4389,4421–4446,4484–4497,4796–4799,4995–5008`、`ReadSetCompletion.c:141–182,251–267,288–306,311–375,574–584`。

**未发布且仍独占时，分读 `Sent` 后的三个字节。** `FltpTryReserveRenameSlot` 分开返回是否取到槽和借到的工作者线程。没取到不归还；已经占槽却拿到空线程是故障，不能按忙退出（`ReadSetCompletion.c:651–660`、`DiskLifecycle.c:4656–4674,4700–4725`）。

| 字段 | 记录什么（枚举值省去各自前缀） |
|---|---|
| `SlotReturn`（`SetSlot`） | `NotTried=0` 未试；`Unverified=1` 预约可能仍在；`PutUnverified=2` 已摘本 Run，Put 未证；仅 `Returned=3` 证实两步都已完成。 |
| `IssuerProof`（`SetIssuer`） | `NoSlot` 未取得；`EmptyRun` 未入场或建组失败，归还前整份 Run 为零；`Matched` 在借用有效时核过 `First.Executor` 等于本次预约的线程。`Unchecked` 缺相应证据。 |
| `OrdinaryRetire`（`SetOrdinary`） | 只记普通无 post 直发前的退层：`NotTried`、`Refused`、`Retired`。另传的 `ReleaseRefused` 只记未用层组拒退。 |

**取得预约但未发布，只尝试归还一次。** `FltpReturnRenameSlot` 用原 `&Request->Run.Pre`、预约时取得的线程和 `FltpContinuePublishedRename` 核对 `Reserved`、`Thread` 和 `Continue`，还须 `Held` 或 `Closing` 且 `Posted` 为空。比较交换摘下本 Run 成功才 Put。先清 `Continue`，再把 `Held` 改成 `Idle`，成功即可被下一次预约；若已是 `Closing`，发完 `Wake` 才算归还。Stop 先取到 `Idle` 则自行唤醒，取到 `Held` 则依赖持有者唤醒，另等工作者实退。原方此后不再读槽或旧线程，失败也不重试（`ReadSetCompletion.c:539–548,592–605,638–645,689–712`）。

**相同的 `Unsent`，槽可能还在借。** 单层 pre 直接 `COMPLETE / NULL`，填 `C0000022 / 0` 并标 Dirty，声明比有效名末尾多 2 B。两例都在 Closing，都交出原五参、`ReleaseRefused=FALSE` 和 `SetJoinUnsent / C00000BB / SetDriveComplete / RenamePostsRejected`。续办指针正确时摘本 Run、Put 并唤醒，得 `SetSlotReturned`；仅把 `Continue` 错置 NULL 就是 `SetSlotUnverified`，未摘、未唤醒，Stop 可能一直等。两例均未发包或完成（原旁支 `ReadSetCompletion.c:467–476,617–640`、`DiskLifecycle.c:4636–4643,4900–4921`、`SetSnapshot.h:916–935`）。多出的 2 B 也会挡住 [Dev124 的新路径](#dev124-标脏后直接拒绝改名)。

**交回输入、转发和完成各有条件。** `FltpOwnPublishedRename` 按原包的实际去向处理：

* **输入未用。** 未取槽须为 `NoSlot / NotTried`、`NoEntry / STATUS_DEVICE_BUSY`、未装 `Receive` 且 Run 全零。取过槽须实还，另验接收者、未试普通退层以及相应的 `EmptyRun` 或 `Matched`。仍须通过 `FltpUncalledRename` 的原有检查，有层就要实退，才可释放外块、交回原决定。首次检查见取消而已闭窗撤权，实还也不能交回（`DiskLifecycle.c:4828–4910,4968–4977`）。
* **普通直发。** 无挂答、承诺或待调 post，至少实调一层且均直接 `NO / NULL`。带取消位和同值 Dirty 各按原条件单独审查。`FltpCanSendOrdinaryRename` 先核仍有效的线程绑定，原方保存 `Matched`，`FltpRetireRename` 退层成功才清 `First.Executor`。只有 `Retired` 且 `Returned` 才由 `FltpForwardReadSet` 跳栈一次，原样交下层返回值，含 `103`。退层拒绝则复挂 `Owner`；已退层而归槽未证时层已不在。两者都不发，原包和五参仍交 `Unsent`，原方不重退。已退层不得再退；拒退时保留 `Owner`，接手者没有独立证明不得重试释放（`DiskLifecycle.c:3924–3932,4592–4642,4678–4734,4958–4966`、`ReadSetCompletion.c:472–478`）。
* **已经消费。** 本地完成或同步 Resume 成功、层已释放，才有 `SetJoinReleased`。`Returned` 和 `Matched` 齐全就释放请求；缺任一项则把 `Released` 交给无包参数的 `Stopped`，仅结清余责，保留 `Result.Status`。不得再碰原包、重发、补完成、再 Resume 或再退层。原 Dev119 旁支也这样处理（Dev121 `DiskLifecycle.c:4058–4072,4126–4148,4982–4994`）。

其余 `Unsent / LocalStopped` 带五参交 `Unsent`；`Held / Conflict` 不带包交 `Stopped`，前者仍欠恢复，后者须查清是否提交、谁持有。回执不证明客户已交还，也不授予 CBD 访问权。接手者须在当前栈上独立核清借用、结清责任，恢复线程环境，最后 `Dispose` 一次。缺接手者或独立进展时，派发和 Stop 都没有返回保证（`DiskLifecycle.c:4995–5008`、`SetSnapshot.h:910–960,978–1005`）。

### Dev122 第一次准备前谁还能下发

**已选到层，尚未把数据交给任何客户。** 沿用[私有首发前提](#dev111-的私有改名入口)。`FltpPrepareSynchronousSet` 可以先备好传输；这里的“准备”指 `FltpPrepareSetPre`。[Dev121](#预约归还与原包消费) 在首次检查因取消闭窗后不能交还输入。Dev122 只增加以下一种退路：

1. `FltpRunFirstSetPre` 先置 Closed。`FirstSetInput` 先验结构，再在取消锁下读到 `Cancel / CancelRoutine` 恰为 `1 / NULL`。尚未进入本层且 `NextPre=0` 才记 `CancelBeforePrepare`。失败出口照旧置 Revoked。`First.Next` 未到末尾；此前若有跳层，须每次先见 `0 / NULL`、逐项拒入，另证两次检查间取消方已串行退清。仅 post 或已经答 NO 都算准备过（`ReadSetCompletion.c:28–61`、`CreateOwner.c:1856–1893,1935–1968`、`DiskLifecycle.c:2104–2138`、`SetSnapshot.h:1018–1031`）。
2. 未发布时，原方趁借用有效核对 `First.Executor`，实还预约一次。`FltpUncalledRename` 要求 `Returned / Matched / NotTried`，未开窗，无挂答、编辑、承诺或待调 post。`FltpUnusedCancelledRename` 再核原五参、线程、打开和挂载、包长和顶槽、用户地址值、IOPB、CBD 和两份整块 IOSB。`new.txt` 有效长 26 / 34 B，声明 28 / 36 B 也可，须连尾部逐字节相同；超过 522 / 530 B 无此资格。最后锁内仍须 `1 / NULL`（`DiskLifecycle.c:1864–1916,4727–4734,4841–4919,4943–4955,4983–4995,5013–5035,5074–5078`、`ReadSetCompletion.c:539–549,689–713`）。
3. `FltpOwnPublishedRename` 实退层组、处置外块后才交 `SetOwnerReturnInputs`。`SetDriveFirst / STATUS_INVALID_DEVICE_STATE`（`C0000184`）只供诊断。`FltpDispatchReadyRename` 保留取消位，用原五参中的 Lower 和 Irp 跳栈下传一次，照交下层返回值，含 `103`；本层零回调、不标挂、不完成。缺证明或退层失败仍带五参交 `Unsent`，只有拒退才复挂 Owner、置 `ReleaseRefused`。不能重试归槽（`DiskLifecycle.c:3933–3941,5048–5056,5110–5123,5141–5144`、`Interface.c:354–371`、`ReadSetCompletion.c:472–478`）。

[Windows 的入口对照](WindowsIo.md#取消位会阻止改名下发吗)取已投递的普通路径，入场就为 1 仍可到 `B70E` 调 pre。两边即使都带 1 下传，客户见到的请求数也可能不同。

### Dev123 只标脏再直接要求同步

把[单开例](#单开时怎样核对-ctx-的记录)换成另一个客户。唯一入选的普通实例不提供名称，SET 的 pre、post 都已登记。第 0 层只调 `FltSetCallbackDataDirty`，直接交 `SYNCHRONIZE / NULL`。**复验通过可发一次，已承诺的同步 post 仍须交还。**

1. 临调前核原顶槽和深度 `N=2…125`，锁内见 `0 / NULL` 才暂存 N。实调后弹出作用域、退调用保护、无争议地直接关窗。只有回滚前 `FltpRawDirtySyncMatches` 认定唯一差异为 `Flags: 0x9 → 0x80000009`，才记 `IssuerDepth=N`。Finish 压入第 0 层、记同步承诺，保留 `PreDirty`，把公开 Flags 恢复为 `0x9`。挂答、抢答、非空上下文、多层只调到一层都不合（`CreateOwner.c:294–297,1901–1949,2024–2115`、`DiskLifecycle.c:2146–2165,2183–2192,2270–2309,2342–2359,3514–3526`）。
2. `FltpClosedDirtySyncMatches` 在遍历末、`SendReady` 和实际提交各验一次。原深度、未发状态、实欠的一层、原打开、相关对象、CBD、IOPB、顶槽 SET 联合、整块 IOSB 和原址字节均须相符，取消仍须 `0 / NULL`。**声明恰到叶名末尾**，结合 IOP 的最小长度，只能是 2–255 个 WCHAR。`new.txt` 只收 26 / 34 B；多两个零字节、换同内容地址、改一个字或任一覆盖位都不行。两处覆盖位可同为 0 或同为 1，均须原样保留。拒发不消除已欠的 post。既不能借[单层 NO](#dev112-至-dev117-的六步改动)直传，也不能借 [Dev119 的取消例外](#dev119-原包带取消位怎样下发)（`CreateOwner.c:2528–2544`、`DiskLifecycle.c:2464–2490,2514–2521,2677–2692,2766–2784,3163–3180,3418–3534`）。
3. 通过后，原线程下发同一 SET 一次。`SynchronousSetCompletion` 截住同包，派发返回、实等 `Done` 并核实截停后才取 `LowerResult`。`FltpBeginSetPosts` 导入真实状态和全宽计数；缺交还凭据留 `Busy`，已交但不能导入留 `Recovery`，都不重发。导入后由原线程调一次正常 post，交同一 CBD（Flags `0x80009`）、本层对象、NULL 和 0。重名或实际取消也照交真实失败。post 直接 FINISHED，或答 MORE 后真实 Join（早答也要等）。复验退头、整链走完，才清顶槽挂位、Resume 一次。实退层、确认绑定和归槽后才正常释放外块（`ReadSetCompletion.c:73–99,139–212,238–258`、`DiskLifecycle.c:2803–2838,3790–3966,4014–4032,4371–4421,4994–5001,5401–5413`）。

**查名另验。** 下层派发值与下槽传回挂位须为 `0 / 0` 或 `103 / 1`，后者首次用户等待就须得 `WAIT_0`。失配、等待中断、会合见取消或例程都会清 `IssuerDepth`，留下的 `PreDirty` 使它不能改走未标脏的查名路径。只有真实 `STATUS_SUCCESS`、非警醒、输入仍合，`FltpJoinedDirtySyncOpen` 在 Begin 后核工作 IOPB 和原 `Before`，Restore 后核本层入参、实际 `Before` 和完成整对。仅在原线程实调本层 post（`SetStepCall`）、最内层窗口未挂未答时，可用原 CBD 另试[类 48 查询](#同步-post-怎样取得新名)。查询失败不改 SET。警醒打开仍可能发 SET（`ReadSetCompletion.c:155–212`、`DiskLifecycle.c:2854–2895,3541–3578,3790–3831`、`CreateOwner.c:1741–1756,2578–2586`、`InstanceContext.c:1691–1737,2119–2185`）。

[Windows 宿主的同值写回](WindowsIo.md#同步改名只标-dirty-或原址改字)在 `BCAD → 7070` 仍写参数，原址改字还可能沿同一指针传到下层。Dev123 只多放行未改值的一格，不把工作参数写回原栈，也不授予覆盖权。各检查点相等不能证明两次检查之间没有改后复原。

### Dev123 答应同步后仍未发出的改名

回到[单开的原版样例行为](#单开时怎样核对-ctx-的记录)，只看 Dev123 私有源码。第 0 层直接 `SYNC / NULL`，未标脏，取消位始终为 0，无取消例程。退 `SetCalls` 后，`FinishFirstSetPre` 接受原答，`FltpPushSetPost` 留下唯一的头 0，`First.Next=NextPre=Count=1`。此时已经欠一次同步 post，**原 SET 仍在原线程手里**。没有下一层可以给出拒绝结果（`CreateOwner.c:1926–1951,1999–2019,2055–2115`、`DiskLifecycle.c:2270–2309,2638–2704`）。

**换块打破了首发前提。** 假设另一个有管理权限的卷打开已[显式卸卷](#显式卸卷后旧文件还能改名吗)，它的 CLEANUP 随后换掉原盘上的 VPB，原 FO 仍指旧块。`FltpRenameMount` 在锁内调 `FltpCurrentStreamVpb`，因 `File->Vpb != Disk->Vpb` 取不到原标识，`FltpRenameFileBound` 失配。即使旧设备尚在，也不能改投新卷。下面只改变首次看到失配的时点（`fltmgrint.h:402–410`、`DiskLifecycle.c:1951–1980,2412–2434,2500–2522`）。

| 首次失配 | 原线程的停点（均为 `SetJoinUnsent`） | 代码位置 |
|---|---|---|
| `FltpRunSyncLowerSetPre` 在最后一层后复核 | 撤权，`SetDriveLowerStopped / RenamePostsRejected` | `DiskLifecycle.c:2677–2704,4314–4315,4351–4355`、`CreateOwner.c:2520–2523` |
| 已得 `SetDriveSendReady`，`FltpSubmitSetRename` 末验才失配 | 未调用传输；`FltpQueryRenameSend` 仍能证实 `RenameSendUnsent` 才是 `SetDriveSendReady / RenamePostsUnsent` | `CreateOwner.c:2526–2545`、`DiskLifecycle.c:2719–2747,2761–2784,3981–3994,4284–4305,4358–4386` |

末验时余栈不足 `0x2000` 也能停在第二行。两行的 `STATUS_INVALID_DEVICE_STATE` 分别来自停止分支和尝试前的预置值。原包的 `0 / 0` 来自初始化，`CancelledAtJoin=TRUE` 也是初值。只有本次真实会合才写 `LowerResult`。卸卷成功属于卷请求；若旧文件包确实到达 FastFAT，才另论它的校验错误。**这些值都不能填给本例的同步 post。** 矛盾的传输记录、实发后未证交还或导入失败均不能按未发处理（`irp.c:729,1886–1907`、`ReadSetCompletion.c:48–66,139–153,178–212`、`DiskLifecycle.c:2394–2403,2803–2816,3689–3693,4358–4359,4387–4414`）。

两行到交接时下发、post、完成、退层、释放外块均为 0。原方按[未发布的归还规则](#预约归还与原包消费)尝试还槽一次，连同三项回执保留现场，带原五参、`ReleaseRefused=FALSE` 交 `Unsent` 一次。实还预约也不能重发、补完成或释放带头的层组。接手者须在当前栈上结清全部责任，最后 `Dispose` 一次；这里没有可交回的终值或实际接手者，不能保证这些条件就须在 pre 前拒入（`DiskLifecycle.c:4045–4069,4994–5001,5279–5299,5414–5427`、`SetSnapshot.h:962–1012,1051–1078`、`nativefatreadset.h:19–32`）。

**若只拆实例呢？** 保留原挂载和直连，`SetOwners` 仍挡住 TeardownComplete。只在 pre 准入后摘链，单实例复核失去额外查名资格也不必挡住本例发送。真会合并导入后，已获准就正常 post；若标删先赢且符合清理条件，锁外等本实例 Start，复核后只交一次独立的排空副本。其 `STATUS_FLT_POST_OPERATION_CLEANUP / 0` 只供清理。两路都要退完头、通过末验、恢复原包才退层（`DiskLifecycle.c:427–495,1748–1777,2789–2804,3018–3080,3229–3263,3586–3621,3689–3764,3823–3966,4014–4032,4399–4421`）。[Windows 的下接选择](WindowsIo.md#同步改名何时选定下接设备)也须与[排空通知](WindowsIo.md#哪些完成节点可以直接清理)分读，不能据此去掉项目的挂载复核。

### Dev124 标脏后直接拒绝改名

**这次有客户亲自给出的错误。** 把单开例的 pre 换成另一客户，唯一入选的第 0 层实际被调，在原 CBD 写 `STATUS_ACCESS_DENIED / 0`，额外标 Dirty，直接 `COMPLETE / NULL`。不改 IOPB、覆盖位或缓冲，没挂答、没抢答、没欠任何 post。只改结果[无需标脏](WindowsIo.md#每层留下什么)；多置这一位也不能说明改过参数。原版 Ctx 走 SYNC，不这样答。下文限 Dev124 的[私有首发条件](#dev111-的私有改名入口)。

`FltpOwnPublishedRename → FltpRunPublishedRename` 先为本次 `Run.Pre` 预约执行器。`FLTP_SET_DENIAL` 是独立的栈上记录，建组前记原包深度、大小、APC 环境及两个用户地址，只比地址值。`FltpRunSetRenameCore → FltpRunSetRenamePreCore` 仅在首轮且入选总数为 1 时把记录交给 `RunFirstSetPreCore`。前轮已准备或已调过的请求不能借下一轮失败变成未调用（`SetSnapshot.h:416–438`、`DiskLifecycle.c:4420–4448,5110–5144,5540–5575`、`ReadSetCompletion.c:676–686`、`CreateOwner.c:2459–2529`）。

1. **修正前取原答。** 实调、弹出作用域、退调用保护、无争议关窗后，先存 `DirectComplete`。`FltpRawDirtyDenialMatches` 通过才记错误。只收 `C0000022`、`C000009A`、`C00000BB`、`C000000D`，全宽 `Information=0`。`FltpDirtyDenialIosb` 比较整块 8 / 16 B：输入、`Before`、原包、`LowerResult`、`JoinedComplete` 全零，原答与当前答复只在零底上写该状态，AMD64 联合高四字节仍须为零。内部同码或把 `103/104/FFFFFFFF` 修成参数错都不算（`CreateOwner.c:1038–1062,1977–2030,2050–2121`、`DiskLifecycle.c:1859–1863,2338–2342,4314–4402`）。
2. **接受后绑定。** `FinishFirstSetPre` 接受 COMPLETE，开始回卷，不压本层 post。`First.Next` 从 0 到 1，公开 `Flags` 从 `0x80000009` 回到 `0x9`，`PreDirty` 留 1。确无编辑、无待调头才绑定原 Owner。`FltpSoleDirtyDenial` 再核仍有效的借用。此刻仍是 `SetJoinUnsent / STATUS_NOT_SUPPORTED / SetDriveComplete / RenamePostsRejected`，原 IRP 还没写错（`CreateOwner.c:1902–1952,2135–2144,2533–2545`、`DiskLifecycle.c:2272–2287,2344–2369,4096–4116,4408–4418,4454–4461`）。
3. **先检查，再实还。** 写[三个回执](#预约归还与原包消费)前必须是 `0/0/0`，从 `State` 到末尾全零；原停点、Owner、`Receive`、实借线程都合才在本轮记 `Denied`。筛选失败也仍须按原规则还槽。核原 `Run.Pre`、`Executor`、`FltpContinuePublishedRename`、Held 或 Closing 且未 Posted；`FltpReturnRenameSlot` 只尝试一次，比较交换摘下本 Run 成功才 `PutFirstSetSlot`。Held 回 Idle，或已 Closing 并完成 Wake，才算实还（`DiskLifecycle.c:5152–5161,5205–5219`、`ReadSetCompletion.c:564–574,714–738`）。
4. **归还后独立末验。** 只有本轮通过且实还，`FltpCompleteDirtyDenial` 才复核 `Returned / Matched / NotTried`（`3/3/0`）、其余尾字节含空隙、原五参和同一拒绝。用 `FltpCopySetResult` 复制到独立位置再比原答，不回读旧槽或所借线程。`FltpCompleteUnpendedSet` 成功时先断开传输的 Irp、Lower，保存派发值、写原包整对、调用一次 `IoCompleteRequest`，随后退层和外块各一次。没有下发、标挂、发布、post、查名或 Resume（`DiskLifecycle.c:2988–3000,4249–4253,5067–5107,5211–5219,5617–5632`、`ReadSetCompletion.c:271–289`）。

三次 `FltpDirtyDenialView` 都要核原线程、订阅、打开、挂载、真实顶槽和完整输入。声明恰到叶末，本例 22 / 30 B，多两个零字节也不合。首次、临调、原答、接受后和末验的 `Cancel / CancelRoutine` 均须 `0 / NULL`，各处仍有余栈要求。采样不能排除间隙或末检后的竞争（`CreateOwner.c:1880–1894,2050–2066`、`DiskLifecycle.c:1806–1848,2450–2498,3165–3182,3319–3333,3420–3448,4339–4396`）。

**不能用回执倒推经过。** 假设写前已有 `SlotReturn=3`，后来真还也可留下 `3/3/0`，先前筛选却已失败。反过来，实还后若 `IssuerProof` 从 3 损为 2，末验保留 `3/2/0`，也不能再还。这是两种失配推演。预约未证、仅摘未证 Put 或实还后末验失败，在上述停点均未消费，仍带五参交 `Unsent`，不重试。只有实际完成的拒绝才按[顶槽未挂的错误](#同步文件怎样收到改名结果)收尾：本例系统调用返 `C0000022`，用户 IOSB 和 `FO.FinalStatus` 不动，事件仍清；FastFAT 未收到改名（`DiskLifecycle.c:5082–5099,5154–5160,5205–5219,5432–5500,5633–5636`、`iofunc.c:3595–3629`、`irp.c:377–389,521–576,1572–1585`）。

### Dev125 同步改名何时少一层调用

**少的是调客户时还在执行的一个函数。** 仍取单开例，已实际下发，FastFAT 交回成功或重名。以 `FltpOwnPublishedRename` 为起点，计入入口，不计客户或入口外的调用者。沿箭头各函数都还没返回，括号内为 `DiskLifecycle.c` 调用行。

* Dev124：`FltpOwnPublishedRename`（5575）→ `FltpRunPublishedRename`（5143）→ `FltpRunSetRenameCore`（4506）→ `FltpRunSetRenamePosts`（3830）→ 客户。
* Dev125：`FltpOwnPublishedRename`（5659）→ `FltpRunPublishedRenameInner`（5218）→ `FltpRunSetRenamePosts`（3832）→ 客户。**Core 已先返回。**

**何时可以这样交接？** `FLTP_SET_POST_HANDBACK` 和 `FLTP_SET_DIRTY_DENIAL` 同时启用，只有上述入口传 `DispatchPosts=TRUE`。Inner 将局部 `WalkOwner` 置 NULL，与拒绝记录分开。须本次 pre 驱动恰返 `STATUS_SUCCESS / SetDriveSendReady`，无 `ContinuedPre`、Owner 有效、`OrdinaryChanged` 清。`FltpSendForIssuerPosts` 从未发开始，派发返回、实等 Done、同包截停和栈位复核都过，`FltpBeginSetPosts` 成功导入真实整对，返回和现场均为 `SetRenamePosts` 且查得 `RenameSendJoined`，Core 才写一次 `WalkOwner` 并退回。旧状态、信号或临时返回的冲突码都不授权回卷（Dev125 `CreateOwner.c:2590–2606`、`ReadSetCompletion.c:139–212`、`DiskLifecycle.c:2723–2751,2770–2786,2805–2820,2845–2853,4283–4309,4500–4537,5157–5218,5658–5663`）。

**谁把 post 还完？** 排除已发布后，Inner 用原 Owner、原 `Run.PostScope` 和 `0, NULL, 0` 走一次，与 Core 内走互斥。合格的[只标脏 SYNC](#dev123-只标脏再直接要求同步)也可走这里。重名撤查名资格，正常 post 仍收到错误；直接 FINISHED 或 MORE 后真正 Join，早答也要等。未走完则撤权。`FltpConcludeRenameSend` 按值交回结果，须整链 `SetWalkDone`、末验和 Resume 成功才退层，此后不读 `WalkOwner`。这一步不重发、不重新导入，也不重开回调窗口（Dev125 `DiskLifecycle.c:2829–2842,3642–3659,3693–3696,3828–3835,3898–3969,4018–4035,4251–4255,4536–4596,5211–5223`、`CreateOwner.c:1066–1111`）。

| 分别从下列入口算，Dev124 → Dev125 | 调 `FltpSendSynchronousSet` | 调正常 `PostOperation` | 调 `FltpResumeSynchronousSet` |
|---|---|---|---|
| `FltpOwnPublishedRename`，上述分支 | 6 → 6 | **4 → 3** | 4 → 4 |
| 旧 `FltpRunSetRename` | 5 → 5 | 3 → 3 | 3 → 4 |
| 旧 `FltpRunPublishedRename` | 5 → 6 | 3 → 4 | 3 → 5 |

旧入口分别传 `NULL, NULL` 和 `FALSE`，仍在 Core 内走 post，后者仍有拒绝记录。旧包装和独立收尾函数都可能增加调用层次。从第一行入口看，本地完成通知上层、受限续发和 `OrdinaryChanged` 后备路径调 post 仍分别为 4、5、6 层。不能套用[Dev120 旁支](#原线程调用-post-时还在执行哪些函数)的起点，也不能据此推算机器栈字节或保证 `0x2000` 余栈（Dev124 `DiskLifecycle.c:2806,2850,3830,4031,4299,4480–4563,5143,5575`；Dev125 `DiskLifecycle.c:2808,2852,3832,4000–4014,4033,4301,4478–4544,4578,4599–4609,5201–5202,5306–5312`）。

**原方仍须还预约。** 已取槽、未发布，只按原预约尝试归还一次。[Dirty 拒绝](#dev124-标脏后直接拒绝改名)仍先筛选、实还后末验。再取下层实报重名、post 不改报的同步例。原包已 Resume、层已退（`SetJoinReleased`）。若此时 `First.Executor` 与预约线程失配，仍可按原预约摘槽、Put 成功，留下 `Returned / Unchecked / NotTried`（`3/0/0`）；若绑定相符、摘槽后 Put 未证，则为 `2/3/0`。这两种失配都只把余责交给无包的 `Stopped` 一次，原方仍返 `SetOwnerConsumed / C0000035`，不再完成、退层或释放外块。`SetJoinPublished` 和 `SetJoinPostPending` 则各自立返，原方不回读请求或归槽（Dev125 `DiskLifecycle.c:4565–4595,5114–5154,5211–5233,5256–5258,5271–5292,5665–5676,5705–5720`、`ReadSetCompletion.c:564–574,714–738`、`ReadSetCompletion.h:386`、`SetSnapshot.h:805–806,820–823,1012–1019,1046–1049`）。

### Dev126 重名后谁释放请求外块

**退完层，原方还握有哪份证据？** 仍取上面的同步重名例，假定接手者齐备，原方独占，未发布。原线程发一次，等派发返回并与同包完成钩会合，取实交的 `C0000035 / I`，`I` 是全宽 `Information`。重名撤销查新名的资格，仍调一次同步 post。它直接 FINISHED、不改报。走完链并通过复核，Resume 成功一次，原包已消费。这里无须假定下层派发曾返 `103`（Dev126 `ReadSetCompletion.c:139–213,237–258`、`DiskLifecycle.c:2810–2844,3834,4019–4038,4542–4554,4587–4598,5232–5244`）。

1. **临退层。** `FltpOwnPublishedRename` 在自己栈上把 `MatchedBeforeRelease` 置 FALSE。Resume 返回后，才把 `First.Executor` 与本次预约实借的非空线程指针比较，相同就记 TRUE。随后清 `First.Owner`，还请求进程和线程引用，释放层块，逆还各实例的 `SetOwners`，释放快照，最后还帧的 `DiskCreateOwners`。不再追 `WalkOwner`（`CreateOwner.c:2480–2489,2515–2517`、`DiskLifecycle.c:1611–1624,4056–4065,4252–4257,4425–4431,4609–4615,5681–5683,5711–5712`）。
2. **退层后，归槽前。** 原方再比外块中的 `First.Executor`。两次都只比指针，不追随失配值。仍用原 `Run.Pre`、实借线程和原续办函数尝试归还一次，摘下 `Reserved` 才 Put。随后只看局部值和仍归自己的外块，不回读槽或旧借值。下表依次记归槽、绑定、普通退层；末项 `0` 只表示没走普通直发的退层（`DiskLifecycle.c:5192–5223,5299–5310`、`ReadSetCompletion.c:563–574,675–686,714–738`、`SetSnapshot.h:820–823`）。

| 已消费且已退层 | 回执 | Dev126 原方的最后一步 |
|---|---|---|
| 退层后绑定相符，已实还 | `3/3/0` | 照旧释放，不要求临退记录 |
| 退层后失配，已实还；临退时已失配、缺相符记录或末验未过 | `3/0/0` | 无包交 `Stopped` 一次 |
| 临退相符，退层后仅安装副本失配，已实还且末验全过 | `3/0/0` | **改由原方在原址调 `Take.Dispose` 一次**，不补记 `Matched` |
| 绑定相符，已摘槽，Put 未证 | `2/3/0` | 仍无包交 `Stopped` 一次，不重试 |

新增分支要求临退记录恰为 TRUE，本例为 `SendReady / Released / Done`，终值合法。还要核原 `Receive`、首窗已闭、`Sent / WorkerStart / SyncOwed` 全零，处于 PASSIVE、APC 可用、无顶层 IRP、前模式为 UserMode，当前线程所属进程与当前进程相同。原方先存 `SetOwnerConsumed / C0000035`。交停须由接手者结清并返回，替代状态不用；两路均不再发包、完成或退层（`DiskLifecycle.c:1862–1867,5365–5376,5652–5668,5757–5779`、`SetSnapshot.h:1048–1058`）。

**只改故障处置。** 正常独占借期内没有改写该副本的第二个写者，新增释放分支不会命中。两次比较不能证明全程无改写，其他借用仍须实际结束。本地先完成再退层也可作临退比较；Dirty 拒绝先还槽再完成，不能借用这项记录。首挂发布或保留普通 post 的 `SetJoinPublished / SetJoinPostPending` 只凭局部值立返挂起：工作者可能已释放外块，原方不得回读请求、层或原包，也不归槽、不释放（`DiskLifecycle.c:4490–4510,5149–5174,5232,5266–5279,5311–5317,5708–5728`、`ReadSetCompletion.c:440–463,597–610`）。

### Dev127 首挂拒绝时谁完成原包

**在下述条件下，原分派返 `STATUS_PENDING`（`0x103`），预约的 System 工作者以客户给的 `STATUS_ACCESS_DENIED / 0`（`C0000022 / 0`）完成一次。** 即使此时 `Cancel=1`，也不把拒绝改成取消。以下只推演同目录 `a.txt → b.txt` 的私有路径；生产 SET 仍在 `Interface.c:397` 透传。

**先看入口。** 假定仍独占首发权，[私有入口](#dev111-的私有改名入口)所需的订阅和接手者齐备。同步非警醒打开，类 10，快照只选中一个活动的非名称提供者实例，无在先同步承诺、待调 post、改参或标脏。同卷若另有实例未订阅 SET，它不计入快照，却仍在卷的实例链上。`FltpDispatchReadyRename → FltpOwnPublishedRename → FltpRunPublishedRenameInner` 实际借到工作者槽，指定 `FltpReceiveOwnedRename` 接收结果。单独调用 `FltpRunPublishedRename` 不启用本例的检查（Dev127 `Interface.c:340–371`、`DiskLifecycle.c:1628–1641,1742–1746,1767–1776,5244–5270,5397–5402,5827–5854`）。

**客户只交一次答复。** 临调 pre 时原包是 `0 / 0`，`Cancel=0`，无取消例程。pre 确实返回 `PENDING / NULL`。假定取消方在进入 pre 后、交答前已串行置 1 并结束使用，至末用位值不再变，取消例程始终为空。客户在原 CBD 填 `C0000022 / 0`，用 `FltCompletePendedPreOperation` 交 `COMPLETE / NULL`，随后不再使用 CBD。

| 交答时点 | 谁通知答复已到（`Ready`） |
|---|---|
| 早答：原线程判挂前已交答，可早于 pre 返回 | 答复者先留下决定；原线程在 `ReturnSetTurn` 确认挂起时通知 |
| 晚答：原分派已返回 `0x103` 才交答 | 答复者在 `PublishReply` 看到本轮已经挂起，留下决定并通知 |

**两例都得发布。** 原线程判挂后撤销自己的发送权，移交原包和下接设备，标挂一次并发布，以 `Wake` 唤醒工作者。发布后只凭局部值返挂起，不再回看原包或归槽。工作者收到 `Wake`，仍须等 `Ready` 并核实本轮挂起与答复都已成立，关窗会合。两次等待都须直接得到 `STATUS_WAIT_0`；先通知可以不阻塞。早答时工作者甚至可以先完成，原分派才返回（`CreateOwner.c:1052–1064,1088–1104,2197–2206`、`ReadSetCompletion.c:303–312,656–675,818–830`）。

**四处都要看到同一原包的 `1 / NULL`（取消位 / 取消例程）。** ① 接受唯一答复时，在答复锁内取值；② 工作者真正会合后、整理答复前再取；③ 本地持包（Hold）前；④ 恢复完成（Resume）前。后三次都用取消锁。四次同值不能证明中间一直稳定。**Hold 前和 Resume 前还要各核一次全卷。** 两次都要核对顶槽标挂、原打开、声明长度内的全部字节（含尾部）和原拒绝结果，还须立即取得列表共享锁（`FilterListLock`），确认全卷实例链恰有一项，首尾都指向原选中的实例。原 SET 行、过滤器状态、非名称提供者条件和卷设备连接仍须符合要求。每次都先释放列表锁，再取取消锁采样（`CreateOwner.c:1142–1175,1202–1206,2085–2118,2246–2282`、`DiskLifecycle.c:2431–2434,3241–3271,4653–4716,4905–4907,5005–5009,5515–5567`）。

**零下发、零 post。** `FltpHoldPendingSetComplete` 只保存拒绝，原包仍为 `0 / 0`。末验通过，`FltpResumePendingSet` 才保留挂位、写回原错并完成。退层后，即使已是 `SetPublishedReleased`，接收者仍要复核工作者环境（如处于 PASSIVE、APC 可用、无顶层 IRP）。通过才直接释放请求外块；否则按 `SetWorkerRestore` 交接，须先恢复环境再释放。职责结清、续办返回后，工作者才归槽。对照[Windows 同样的首挂拒绝](WindowsIo.md#首挂改名由谁续办)：宿主在 pre 前标挂，由答复线程在交答调用内完成。派发值、原包终值和[用户 IOSB](#同步文件怎样收到改名结果)要分开核对（`ReadSetCompletion.c:369–395,669–675`、`DiskLifecycle.c:4940–4945,5011–5027,5455–5465,5491–5492`、`SetSnapshot.h:990–995,1121,1126–1135`）。

**范围只到这两例。** 不能立即取得列表共享锁，或卷链上还有别的实例，都会使当次审查失败。首审失败停在 Hold 前（`SetPublishedReviewStopped → SetWorkerMarked`），末审失败则已 Hold、尚未 Resume（`SetPublishedFinalStopped → SetWorkerHeld`）。Dev126 同样带 1 的拒绝停在持包前。Dev127 若改答 NO，带 1 仍交 `SetWorkerMarked`；若已有上层同步承诺，低层挂答拒绝时带 1 仍交 `Unsent`，还欠上层 post。生产调用方和 `Unsent`、`Stopped`、`Worker` 的实际接手者仍缺，不能替它们填终值。

### 三份独立的改名对照

以下均为独立源码，各用本支行号，**没有计入累计 Dev125**。两份以 Dev122 为起点的改动也未相互叠加。Dev126 后来在 Dev125 上采用了第二例的释放条件。第三例与第一例在后续版本中的处理分别见 [Dev127](#dev127-首挂拒绝时谁完成原包) 和 [Dev128](#dev128-为什么仍拒绝原版-ctx)。

#### 含 SET 的混合操作表

`SetRegistrationCopy` 从 Dev121 分出。逐行校验后，`FltpClassifyActiveRows` 要求普通文件能选中 CREATE（pre、post 至少一种）和 SET（两者齐全）。可另有仅 pre 的 CLEANUP、CLOSE。`0x04` 跳过的结束行不需要相应路由；跳过 CREATE 或 SET 则不合。按[原版四行][tables]，24 种顺序都符合这种形态，每类上下文最多一种尺寸。**新增能登记的表为零**：执行器未启动立即拒绝；已启动仍由 `FltpActiveRowsReady` 拒绝 SET，报 `STATUS_NOT_SUPPORTED`，尚未读上下文表。正常走不到 `FltpHoldOperations`；单独复核池内副本也过不了同一检查，不发布两个指针（`Filter.c:99–168,182–194,265–321,429–437,518–543`）。

#### 退层以后才失配

`SetReleasedDispose` 从 Dev122 分出。原方未发布，已本地完成或同步 Resume。退层前核实 `First.Executor` 等于实借线程，退层后再比时仅安装副本失配，随后仍用实借值归还原预约且已确认成功。只有 `Complete / SendReady / Restricted` 之一、`Released`、post 已尽、合法终值、`Returned / Unchecked / NotTried`、原接收者和线程环境都合，`FltpCanDisposeUnmatchedRename` 才允许原方直接 `Dispose` 一次，保留原派发值。**正常借期没有别的写者，新增命中为零。** 若后验失配又缺退前相符或实还的证明，仍交无包的 `Stopped`。不追随失配指针，不补记 Matched，不再归槽、退层或完成（`DiskLifecycle.c:4045–4052,4171–4181,4773–4780,5109–5124,5213–5233`）。

#### 首挂拒绝时取消位已经置位

`SetFirstComplete` 也从 Dev122 分出。[无在先承诺的首挂](#预约归还与原包消费)在累计线上仍须复查取消位（Dev122 `DiskLifecycle.c:4203–4206,4395–4398`；Dev123 为 `4467–4470,4659–4662`）。本支只改这一种拒绝：单实例、非警醒、无编辑、无其他义务，临调见 `0 / NULL`，取消方随后独立置位并结束使用。客户在原 CBD 写 `C0000022 / 0`，交 `COMPLETE / NULL`。按有无在先承诺、早晚、取消位 0 或 1，各比较拒绝和两种放行（下层内联或挂起）。**24 个对照组合中仅两例新增完成**：早答时原方判挂才发 `Ready`；晚答时原分派已返 `103`，答复者发 `Ready`。早答可先于标挂，两例都须原方移包、标挂、发布，固定返 `103`。

答复者在本轮答复锁内取样，不接包续办。交答时、工作者真 Join 后、Hold 前和 Resume 前均须恰为 `1 / NULL`，只在工作者看到 1 不够。`Wake` 和 `Ready` 两次等待都直接得到 `WAIT_0`，后两次复核同一标挂包、完整声明含尾和原拒绝。Hold 只存拒绝，包仍为 `0 / 0`；工作者零下发、零 post，保留挂位 Resume 一次才写回原错，退层、处置外块后归槽。Windows 则由答复者在 `BFE7` 完成。系统调用和用户 IOSB 分开看[同步文件的收尾](#同步文件怎样收到改名结果)。

答 NO 时带 1 仍交 `WorkerMarked`；已有 H 同步承诺且交答时带 1 仍交 `Unsent`。答后才置位、复查见清位、带例程或换成别的错误都无此资格。四次取样不能证明两次之间没有竞争。Join 未证不能假定已交还；Hold 前复查失败仍交 `WorkerMarked`，已持包而末验失败交 `WorkerHeld`，不得代填终值（`CreateOwner.c:1082–1100,1137–1172,1197–1203,2034–2050,2066–2109,2139–2169`、`DiskLifecycle.c:4182–4236,4425–4428,4460–4465,4508–4536,4834–4872,4879–4946,5202–5207`、`ReadSetCompletion.c:272–293,349–375,612–632`）。

### 原线程调用 post 时还在执行哪些函数

**`SetIssuerDispatch` 是另从 Dev120 分出的旁支。** 只改 `DiskLifecycle.c`，未计入 Dev121。后来[累计 Dev125](#dev125-同步改名何时少一层调用) 在 Dev124 上移入原线程交接，保留实还检查。取[原线程同步发送](#dev120-真实完成后在原线程查名)，各项检查结果相同，`STATUS_SUCCESS / SetDriveSendReady`，没有受限续发，`Owner` 有效且 `OrdinaryChanged` 清。下列层数从各行入口单独算起，只数调用目标前仍在执行的源码函数，不计目标本身和入口外的调用者。

| 入口（Dev120 → 旁支） | 调 `FltpSendSynchronousSet` | 调正常 `PostOperation` | 调 `FltpResumeSynchronousSet` |
|---|---|---|---|
| `FltpOwnPublishedRename` | 6 → 6 | **4 → 3** | 4 → 4 |
| 旧 `FltpRunSetRename` | 4 → 5 | 2 → 3 | 2 → 4 |
| 旧 `FltpRunPublishedRename` | 5 → 6 | 3 → 4 | 3 → 5 |

Dev120 调客户时，`FltpOwnPublishedRename → FltpRunPublishedRename → FltpRunSetRename → FltpRunSetRenamePosts` 四层都在（`DiskLifecycle.c:4883,4663,4100,3553`）。旁支只在第一行入口传 `TRUE`。此时 `FltpRunPublishedRenameInner` 把本次局部 `WalkOwner` 置空，把地址交给 `FltpRunSetRenameInner`。从 `Unsent` 开始，本次实发截留、会合并导入结果，返回和现场均为 `SetRenamePosts`、查询为 `RenameSendJoined`，`FltpSendForIssuerPosts` 才返回真。内层写回原层组地址立即退出；旧状态不能触发交接（旁支 `4011–4030,4092–4128,4710–4735,4968–4969`）。

此时 `FltpOwnPublishedRename → FltpRunPublishedRenameInner → FltpRunSetRenamePosts` 在原线程沿本次 `Run.PostScope` 和原 post 头逆序走一次。成功和重名均须还 post，重名撤销查名资格。首次余栈检查和 MORE 的 Join 也少一层；早答仍要真等。走层返回后才进 `FltpConcludeRenameSend`，终审及 Resume 成功才退层。随后仍用 Dev120 的 `VOID` 归槽，不能借用 Dev121 的回执（旁支 `3415,3554,3637,4154–4195,4735–4737,4768`）。

旧入口分别传 `NULL`、`FALSE`，保留包装，仍在内层走 post，恢复时还多经过收尾函数。从第一行入口看，本地 COMPLETE、受限续发、`OrdinaryChanged` 后备路径调 post 时仍分别为 4、5、6 层，后两路同步恢复从 4 层增到 5 层（旁支 `4079,4113,4128–4144,4783`）。`0x2000` 余栈检查仍在。这里只比较源码调用关系，未测机器栈字节数、峰值或实际余量。

以下三节回看原 Dev111 或 Dev114 的独立旁支。即使补丁同名，也各用原父本和本支行号，不能直接当作累计 Dev118–126。

### 首挂成功还欠上层 post

**旁支 `SetMarkedUpper` 只接原 Dev111。** 从高到低：0 直接 WITH(H)，1 只有 post，2 首次 PENDING，随后以原 CBD 交 `COMPLETE / NULL`、`0 / 0`。没有在先的同步承诺。原 Dev111 和累计 Dev117 都因尚欠 1、0 停住（Dev117 `DiskLifecycle.c:4023–4029`）。此旁支允许如下顺序：

1. 即使 2 先答，原方也须移包、标挂、发布，固定返 `103`。指定工作者真等首答、锁内关窗，Finish 前保存 `JoinedComplete`。只认首轮、原输入与原答和当前结果均为 `0 / 0`、直接和答复上下文均空、未改、无同步欠项、未发送也未用普通传输。
2. 从**包含 2** 的准备边界反查实际前驱。先用 2 的 NULL 核完成层，再用 0 自己的 H 核 WITH。2 不入链，后缀不再进 pre。`FltpHoldPendingSetComplete` 一次，不发 SET，不再 Begin。工作者按 **1(NULL) → 0(H)** 回卷；1 若早答 MORE，仍等交还再调 0。无专用查名或原包取消查询权。
3. 末验仍核原标挂包。若 0 在 FINISHED 时改报 `STATUS_ACCESS_DENIED / 0`，原答仍是成功，`FltpResumePendingSet` 则保留顶槽挂位，以拒绝恢复一次。正常由原线程 APC 写 `FinalStatus`、置 FO 事件，服务返 `C0000022`，用户 IOSB 可仍为哨值。这个例子连一次文件系统改名也没有。

行号取该旁支 `CreateOwner.c:1973–2026`、`DiskLifecycle.c:3535–3618,3691–3702,3732–3808,3849–3885`、`ReadSetCompletion.c:166–186,243–269`。后轮才答成功、已有原方 SYNC 均不能借用。它没有 Dev112 的全套原答检查。

### 第一次准备前就见到取消

**旁支 `SetUncalledRetire` 只接 Dev114。** 传输记录已备好、层已选，`FirstSetInput` 在取消锁内读到恰为 `1 / NULL` 的 `Cancel / CancelRoutine`，本次还没进入当前层。累计 Dev117 此处留下 `Closed`、`Revoked`，过不了退还检查（`CreateOwner.c:1866–1869,1926–1931`、`DiskLifecycle.c:4534–4563`）。旁支才有以下未用输入的退路：

1. `First.Next < Count` 且 `NextPre=0`，此前至多连续拒入，尚无一次 `FltpPrepareSetPre` 成功。只在这个取消出口记 `CancelBeforePrepare`。若从首检起持续见 1，只能停在第 0 层。若已有拒入，此前各次检查须见 `0 / NULL`，还须另证随后串行置位，取消方已结束对包的访问。仅 post 虽未调 pre 却已压头，NO 虽无 post 也已准备过，全跳过则已耗尽，均不合。
2. 未发布、同一工作者，须真正摘掉本 Run 的预约，归还槽或在 Closing 时唤醒工作者，才有 `UnusedSlotReturned`。随后再验取消仍为 `1 / NULL`、原五参、打开、深度、顶槽、视图、整块 IOSB 和声明全长。`new.txt` 多两个字节在这里须连尾部一起比，限 522 / 530 B 以内；不能套用 Dev113 的等长例外。此支在末验才加深度上限。
3. 实退选择并处置外块才交 `ReturnInputs`。原方保留 `SetDriveFirst / STATUS_INVALID_DEVICE_STATE` 诊断，仍只按动作跳栈一次，保留取消位，交下层实返。缺凭据或拒退留给 `Unsent`，不本地合成取消。两次锁内采样不能排除已有取消方还在执行。

见该旁支 `CreateOwner.c:1862–1868,1926–1959`、`ReadSetCompletion.c:465–470,583–591`、`DiskLifecycle.c:4158–4166,4301–4332,4368–4409,4477–4487`。

### 直接答复后带取消位下发

**另从原 Dev111 先加 `SetCancelAfterPre`，再加 `SetCancelName`。** 前者只改发前判定，后者只增同步 post 查名的机会。取首次检查和临调采样均干净、同步非警醒、无名称提供者、全卷实例链仅此一项，实调后直接答 `SYNC / NULL` 或 `NO / NULL`。无挂答、争答或编辑，回滚前整块 IOSB 不变。还须即时取得共享保护核实例、原行及设备边，包深 2–125。另有实例即使不订 SET 也不合。非空取消例程或非 0、1 的取消字节均不获例外。

* **NO**：没有待调 post，复核通过才退层、归槽，带原位跳栈一次。下层返 `103` 就照交，等待归 IOP，无本层完成钩。
* **SYNC**：已有一个同步 post。在遍历末和提交时分别查取消，带 1 发送也要截留真实完成。重名、实际取消和成功都按实值交 post，只有成功才谈查名。若只加第一件，带 1 提交就撤权，下层清回 0 也不复原。累计 Dev117 仍在[严格检查](#同步改名遇到取消)处拒发，未走这两条例外（Dev117 `DiskLifecycle.c:2397–2406,2544–2552,2612–2622,4361`）。

本旁支只看 SYNC 的**遍历末 / 提交 / 会合**，临调时另要求干净。`0/0/0` 沿用原资格；`1/0/—` 拒发。第一件在带 1 提交或会合见 1 时撤权。第二件对 `1/1/0`、`1/1/1`、`0/1/0`、`0/1/1`、`0/0/1` 增加查名复核，最后一种须在提交为 0 时先补查。

同包钩还核回调设备与当前顶槽设备相同，IOP 本就从该槽取实参（`irp.c:1433–1439`）。`SetNameWatching → SetNameCaught → SetNameJoined` 之后，仍要本次真实成功、原打开、`SetCancelJoined → SetCancelPost` 和[正常查询窗口](#同步-post-怎样取得新名)。对照[累计 Dev120 的独立传输检查](#dev120-真实完成后在原线程查名)。

依次加两件后的 `CreateOwner.c:1856–1859,1943–2006`、`DiskLifecycle.c:2340–2396,2494–2559,2574–2632,2944–3026,3174–3188,4143–4175`、`ReadSetCompletion.c:55–76,86–109,115–176`、`InstanceContext.c:1690–1735,1869–1870`。旧旁支 `DirectPre` 与 Dev117 的 `DirtyNo` 占同一位置，`NameCheck / NameDepth` 与 `SendPhase / Intercepted` 也重合。两支记录不能混用，查名凭据不能替代 Dev114 的传输交还检查。

**以下回到早期实现。** 至“停在哪里，谁还持有请求”按 Dev90 私有代码推演；Dev91–94 与 Dev101 的[三种改名](#三种改名谁把原包交回-iop)随后分列。沿用原五参、原线程、IOP 持锁、有效订阅、能接手及稳定寿命的前提。后续版的限制和例外见[六步改动](#dev112-至-dev117-的六步改动)、[累计 Dev118–125](#dev118-首挂成功后哪些层收到-post)、Dev126 的故障处置及各旁支。

### 先看哪一个 pre 决定了线程

在 Dev90，从高到低看，**先直接要求同步，原线程就留下；先挂起，后续交给专用工作者**。WITH 只留下普通 post。以下均假定检查与回交成功，H 在 L 上方。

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

`SetDriveComplete` 只是停点。须补验未标挂的原包、取消、视图、原输入 IOSB 和拒绝位置。Dev90 同样要求原 `Status` 满足 `NT_ERROR` 并排除前述三值；`STATUS_FLT_DISALLOW_FAST_IO` 仍能通过这项检查，客户仍不得填它。成功、警告、改参、标脏，以及由 PENDING、−1 或 `STATUS_REPARSE` 修成的 `STATUS_INVALID_PARAMETER / 0` 都不合格（`DiskLifecycle.c:1775–1778,2184–2188,3093–3185,3250–3264`）。

* Dev79 处理**已有同步承诺**的拒绝。拒绝层须在承诺之后，`CompleteStatus` 与 CBD 当前状态相等；这里不另比原 `Information`。此前有下层 Join 仍可拒绝。
* Dev85 补上**尚无承诺**的直接拒绝。须无抢答，`DirectComplete` 的状态和全宽计数与 CBD 两项都相符。例如 WITH、仅 post、直接拒绝，先还仅 post 再还 WITH；首层即拒也须验尾。

两路都沿用 CBD 当前结果，不调 Begin。归还完毕、复验通过才调 `FltpCompleteUnpendedSet`（`ReadSetCompletion.c:145–162`）。原 SET **零下发、零 Resume、本帧一次完成**。只有最终 `NT_ERROR` 且 IRP 带 `IRP_INPUT_OPERATION`（`0x40`）才清计数；本包 `0x830` 不含该位，保留全宽。

因 `IRP_DEFER_IO_COMPLETION` 且未标挂，`NtSetInformationFile` 再调 `IopCompleteRequest` 收尾。按约返回、同步调用且用户区稳定可写时，最终错误原样返回，用户 IOSB 不更新，FO 完成事件仍清；成功、信息或警告写回两项并置事件（`iofunc.c:3595–3629`、`irp.c:377–389,432–436,515–575,1572–1586`）。

### 先挂起，谁接着调下一层

无同步承诺时首次 PENDING，早答也要发布。原方退出回调、还短期保护、登记等待后，撤销原方发送资格，清 `Top`，移交唯一 IRP 和 Lower，标挂、发布各一次。发布只唤醒工作者。原方只凭栈上独立结果立即返 `STATUS_PENDING`；Request 甚至可能已释放，严禁回看它、Run、CBD、原包或缓冲（`CreateOwner.c:1900–1966`、`ReadSetCompletion.c:166–186,448–453,536–543`）。

1. 指定 System 线程 Join 首答，精确成功才保留决定和下一位置 `WorkerStart`。`CBD.Thread` 和请求进程仍指原方。Dev80 可处理首答拒绝与末层放行；Dev84 起可在放行后逐层续办，核原标挂栈位、打开、缓冲、视图和取消。本版工作者遇拒入即停；Dev109 才有[限定的尾层例外](#首次挂起后谁持有原包)。后续挂起仍在这里等答（`CreateOwner.c:1973–1988,2097–2165`、`DiskLifecycle.c:3321–3455`）。
2. Dev88 起，后续 pre **直接**同步且确有 post，核身份、位置、闭窗、直接上下文后，先入链并标同步，增 `SyncOwed`，再推进。工作者自己兑现，不置原方 `Promised`。计数只含已入链未归还的工作者同步层；非零时，当前链头仍可为普通层（`DiskLifecycle.c:2115–2159`、`CreateOwner.c:2018–2058`）。
3. 放行到底才 Send，内核模式真等专用 `Done`；取完成例程保存的全宽 IOSB，派发返回值不作结果。直接或挂答 COMPLETE 则要求 `JoinedComplete` 的原状态通过上述错误检查，且状态和全宽计数都与 CBD 相符；只 Hold 已标挂的包，不下发、不再 Begin。两路都可见 `Held` 且 Lower 为空。即使无 post 也须走完 Hold 或 Send 和一次 Resume（`DiskLifecycle.c:3406–3504`、`ReadSetCompletion.c:203–270`）。

### 该还哪一层，何时可以只做清理

实际下发后，失败也要回卷。`FltpBeginSetPosts` 只导入一次合法的完成结果。每轮核当前头、线程、栈、作用域、严格递减的前驱及尚未认领的 `Fresh`。Dev89 在 `FilterListLock` 共享侧区分正常调用、已标删实例的清理和拒入。只看保护计数能否增加不足以判定准入（`DiskLifecycle.c:2242–2251,2625–2676,2718–2749,2844–2863`）。

**正常调用**。普通 post 借 `SetCalls`；同步 post 另借 `SetOwners`，允许嵌套查询和资源等待。先获准后标删仍走这一次正常调用，哪怕 TeardownStart 已先返回。认领后恢复本层入参，保存编辑前 IOSB，传共享 CBD（加 `0x80000`）、本层关联对象、上下文和 `0`。弹作用域成功才还本轮保护；弹出失败两者都留。FINISHED 须无抢答，MORE 须经 `FltCompletePendedPostOperation` 交还，早答也要 Join。复验身份和适用视图，Finish 成功才弹头。本版对结果的处理是：PENDING、−1、`STATUS_REPARSE` 回滚整对，其余连全宽计数上传。post 间保留 Dirty（`DiskLifecycle.c:2551–2596,2901–3014`）。

**手动拆实例**。这里只处理已到安全回卷点的未认领层。[Windows 可早于下层完成清理](WindowsIo.md#哪些完成节点可以直接清理)。本路径须实例标志恰为 `INSFL_DELETING` 且正在排空，过滤器仍在过滤且未排空，活动表、原 SET 行和选择条件仍符，卷未离场。过滤器退出、撤卷或其他拒入不能靠等 Start 恢复。

1. 保留选层时的保护，不借本轮执行保护。锁外等**本实例** `CreateStartDone`，无 Start 回调也要走过该阶段。不能等 Complete，它还在等本次 `SetOwners`。等后复核线程、头、打开、原缓冲、栈和锁内标删条件；未通过则头仍未认领。
2. 先认领 `Drain`，再额外引用 FO。用独立 CBD 和本层 IOPB、关联对象的浅副本，遮蔽查名，无 Query、无答复窗口。`Flags=0xC0000`、`Thread=NULL`、KernelMode、`STATUS_FLT_POST_OPERATION_CLEANUP / 0`，第三参保留，第四参 `1`。只清本层状态，不写指针目标，不动共享 IOSB。
3. 退出尝试弹作用域并还额外 FO 引用。仅直接 FINISHED、弹出和复核都成功才能弹头。MORE、异常、非法返回或退出复核失败留 `DrainStopped` 和已认领的头，不重复调用。正常和清理两路都只在成功弹掉工作者同步层后减 `SyncOwed`（`DiskLifecycle.c:1524–1534,2758–2817,2863–2899,3011–3014`）。

**完成**。下层 `Done` 只交回被截留的包；`RenamePostsDone` 才说明 post 已还完。原线程发送路径将终态写回，清顶槽 `SL_PENDING_RETURNED`，一次 `IoCompleteRequest` 恢复完成。工作者须另验 `SyncOwed=0`、线程、持包、打开及终值，保留标挂并恢复完成，交回原线程处理。消费后才尝试释放剩余层组（`DiskLifecycle.c:3051–3090,3308–3314,3491–3503`、`ReadSetCompletion.c:112–132,255–270`）。

### 哪些 post 可以查取消或新名

**取消**。Dev86 只修订访问约定，未增加运行检查。仅实际下发的原线程正常 post（含续发，普通或同步）及已发工作者的**普通**正常 post 可用本轮原 CBD 调 `FltIsIoCanceled`，只读绑定的 `Irp->Cancel` 一字节。须派发已返、唯一完成已截留、专用 `Done` 真等成功、Send 正常返回（工作者为 TRUE），同一所有者仍独占保活原包。排除恢复、复用、下层残留、取消竞争、线程退出、解绑和重入。

跨线程须串行交接。所有客户末用严格早于 FINISHED 返回或唯一 `FltCompletePendedPostOperation` **入口**；早交还后的回调尾也不能读。直发、本地拒绝、Hold、清理、工作者同步层和停点均无此权。`CancelledAtJoin` 是另一次锁内采样，客户写 `STATUS_CANCELLED` 也不能证明发生过取消（`SetSnapshot.h:387–407,583–589`、`CreateOwner.c:252–262`）。

**查名**。FastFAT `FatSetRenameInfo` 可等 oplock，重建名称时丢弃 FCB 的 `FullFileName`。同目录内名称完全相同时可直接返回成功，须查完成后的名字（`fastfat/fileinfo.c:3189–3202,3748–3751,3896–3901`）。只有常规 SendReady 路径的原线程直接同步层、非警醒、下层精确成功且未采到取消，才可能在最内层未答窗口用原 CBD 查名。`FltpCheckSetRenameResult` 核打开、原字节、视图和完整 IOSB。观察到失配或已发路径 post 挂起即撤销资格，改回无效（`DiskLifecycle.c:2516–2542,2584–2594,2922–2928`）。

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

[Windows 的回调约定](WindowsIo.md#谁继续请求谁收到完成)允许普通 post 换线程、最高到 DISPATCH_LEVEL。据宿主 AMD64 `fltMgr.sys 10.0.26100.9974` 静态推演，同帧普通改名无同步承诺、无先行挂起且有普通 post 时，正常下发也装钩并返挂起，逆序通知；无同步承诺的 [pre 首挂](WindowsIo.md#首挂改名由谁续办)可由交还者续办。这里两种移交共用指定工作者，且没有 Windows 跨帧暂停、恢复名称缓存的任务。Windows 客体（磁盘 `fltMgr.sys 10.0.26100.9278`）实测只覆盖观察器的同步 CREATE 回调。

#### Dev92：先排空 post，再交回完成权

调用处给定预期 `First` 状态，末检再与实际状态比对。要看谁持有哪份传输，不能从 `STATUS_PENDING`、空链或一次事件通知推断。

| 完成权归属 | 状态和传输 | 如何取得结果、消费原包 |
|---|---|---|
| 原线程 | `SetFirstClosed`，`Rename.Transfer` | 原状态通过上述错误检查的 COMPLETE 只还先前各层，未发、未标挂，直接完成一次。已承诺并实发则等派发返回和截留的 `Done`，导入结果，回卷后清顶槽挂位再 Resume。 |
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

**三种寿命分开算（Dev99 的复核，坐标取 Dev101）。** `IopTryNativeReadSet` 交给 `FromProducer` 的五参中，末项是 `SourceMajor`。只有原生产者的当次首发能交这五参；Busy、栈形和保存的主码不能重建这次调用。查原柄和锁同步 FO 各增一份指针引用，柄数不变。派发一返，IOP 就退 Frame、Lower。私有快照借 `DiskCreateOwners` 保住已有的设备引用，逐层取 `SetOwners`，不另引用 FO。标挂发布后不重新选层。正常恢复后，续办方先还进程、线程，释放层块，再逆序还各层 `SetOwners`，释放快照，最后还 `DiskCreateOwners`。原包、FO 和发送缓冲都只借用，名字副本只供比对。Resume 后管理器不能再访问原包或缓冲；工作者甚至可在派发返回前恢复完成（`iofunc.c:94–145,3267–3299,3507–3515`、`ob/obref.c:639–654`、`include/internal/io_x.h:12–45`、`SetSnapshot.h:7–21`、`DiskLifecycle.c:1582–1594,1701–1756,1829–1874,1984–2013,3145–3153`）。

IOP 负责释放系统缓冲、IRP 和随包的 FO 引用。非挂起由系统服务直接收尾；挂起由原线程内核 APC 完成，服务等 FO 事件取终值。原线程最后才解 Busy 并退锁所持的另一份 FO 引用；工作者不接锁，不另扣打开时的 VPB（`iofunc.c:3267–3299,3347–3401,3536–3629`、`irp.c:328–359,474–575,1571–1637`、`internal/io_x.h:12–45`）。

在上述稳定路径，截留者独占尚未交还的原包，无须另引 FO、另扣 VPB、复制发送缓冲或延长 IOP 的设备引用。工作者可先于派发返回恢复完成，原线程也可能在工作者退组前解锁。置事件、还槽均不能证明下层已退栈。若另排 [FastFAT 的 FSP](#交还原包时-fsp-退出了吗)，完成后仍可用卷设备取溢出队列；要覆盖撤卷竞争，FastFAT 须保住该设备至末次访问，另证 oplock、重排和取消都已结束（`fastfat/fileinfo.c:928–959,997–1023,3430–3442`、`fspdisp.c:83–105,239–242,381–443,452–482`）。

Dev101 的 `nativefatreadset.h:8–17` 仍只约定原路首发。Dev108 已补[私有入口的首发约定](#dev111-的私有改名入口)，实际接手、取消仲裁和独立进展仍待落实。

**早期的本地完成对照。** Dev102 的 `DiskLifecycle.c:3233–3255` 只认原始真错。另有基于 Dev94 的独立 `SetLocalComplete.patch`，没有叠到 Dev102 或 Dev107。它只放宽未标挂的直接完成；累计线上从 Dev110 起才有[直接成功](#本地完成能证明改名吗)。Dev102 的单层标脏检查见 `CreateOwner.c:1844–1859,2281–2307`、`DiskLifecycle.c:2176–2252,3751–3863`，与[独立源码对照](#两个独立的源码对照)分开。

**写过末槽也可能没有下发。** 在上述 Dev94 独立对照中，FltMgr 未为发送复制下一槽。IOP 的 `IofCompleteRequest` 却会在 `!NT_SUCCESS` 且代码变化时，给当前槽和末槽置 `SL_ERROR_RETURNED`，并写 `LastStackPtr->Parameters.Others.Argument4`，警告也可触发。它另从各槽的 `SL_PENDING_RETURNED` 重取挂位。本包 `0x830` 不含 `IRP_INPUT_OPERATION`，内核终错仍可保留全宽计数（该对照 `irp.c:1373–1410,1572–1586`、`iofunc.c:3595–3629`）。

### 同步文件怎样收到改名结果

**先看最外层怎样交还。** 以下按 Dev123 的 ReactOS IOP 源码，取同一有 `DELETE` 权限的同步非警醒打开，用户区可写，原线程仍关联，等待及完成正常，无其他事件操作。`NtSetInformationFile` 先锁 FO、清 `FO.Event`。本包 `0x830` 有 `IRP_DEFER_IO_COMPLETION`，没有 `IRP_SYNCHRONOUS_API`；同步性来自 FO。`IofCompleteRequest` 逐槽重取 `PendingReturned`，以下看最后一次解卷到顶槽的值。下层曾返 `103`，若原线程截停后清顶槽挂位再恢复，仍按“顶槽未挂”一列读。

| 终态，也是系统调用返回值 | 顶槽未挂，派发返终态 | 顶槽已挂，派发返 `STATUS_PENDING`（`103`） | 用户 IOSB（两路相同） |
|---|---|---|---|
| 成功 `0` | 置事件，再写 `FinalStatus=0` | 同左 | 写 `0 / 实际 Information`，本例为 `0 / 0` |
| 客户拒绝 `C0000022` | 事件仍清，`FinalStatus` 不变 | 写 `FinalStatus=C0000022`，再置事件 | 两项原值不动 |
| 不覆盖重名 `C0000035` | 事件仍清，`FinalStatus` 不变 | 写 `FinalStatus=C0000035`，再置事件 | 两项原值不动 |

未挂时服务在原线程直接调 `IopCompleteRequest`，不等事件。已挂时，无论工作者先于还是晚于派发返回调用完成，均排原线程内核 APC；服务等 `FO.Event`，取 `FinalStatus`，事件已置位时可立即返回。`IopParseDevice` 把 `FO.Event` 建为通知事件，等待不消耗信号。成功先写用户 IOSB；两个错误都绕过该写入。IOP 另退系统缓冲、线程链、IRP 和随包的 FO 引用，原线程清 Busy，再还锁所持的一份。事件置位不能证明已经释放（`file.c:1140,1255`、`iofunc.c:3292–3299,3348–3361,3392–3401,3537,3576–3629`、`irp.c:327–359,377–389,432–436,474–575,1388–1397,1572–1631`、`ntoskrnl/include/internal/io.h:131–134`、`ntoskrnl/include/internal/io_x.h:12–45`）。

### 同一取消错误，为什么等句柄的结果不同

仍取上表的同步打开，另有 `SYNCHRONIZE` 权限。`IoCancelIrp` 置 `Cancel`，没有取消例程可交时返回 FALSE，不写终态、也不完成。原线程仍关联时，位为 1 也能排上述完成 APC（Dev123 `irp.c:1143–1170,1593–1631`）。假设某层未发、已解除取消例程且独占完成权，实际交回 `STATUS_CANCELLED / 0`；生产 SET 没有这项本地例外。

两路系统调用都返 `0xC0000120`，用户 IOSB 都可仍为 `0x11223344 / 37`。随即用 `NtWaitForSingleObject(h, FALSE, &zero)` 作零超时等待：顶槽未挂得 `STATUS_TIMEOUT`（`0x102`）；已标挂并报 `103` 得 `STATUS_WAIT_0`（0）。

`IsIrpSynchronous` 认 `IRP_SYNCHRONOUS_API` 或 FO 的 `FO_SYNCHRONOUS_IO`；本包 `0x830` 靠后者（115 `internal/io.h:130–133`，Dev90 为 `131–134`）。异步 FO 对照：服务另设前者，真挂起后等局部事件，从内核 IOSB 复制错误和零，不置 FO 事件；即时错误仍不写用户结果（Dev90 `iofunc.c:3348–3361,3537–3629`、`irp.c:377–389,521–549,1133–1171,1397–1455,1572–1637`）。

解锁只清 Busy、有等待者才发 `Lock`，并退 FO 引用（`internal/io_x.h:36–45`）。文件类型把 `Event` 偏移存入 `DefaultObject`，句柄等待核 `SYNCHRONIZE` 后按偏移等这个完成事件（`iomgr.c:312–328`、`oblife.c:1316–1333`、`obwait.c:397–425`、`ke/wait.c:501–523`）。不能靠无限等句柄补取即时错误。

## 清理和关闭：句柄、文件对象和流何时结束

[CtxPreCleanup 和 CtxPreClose](https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L405-L645) 只取已有 STREAM，锁内增加 CleanupCount、CloseCount，释放引用并返回 NO_CALLBACK。以下有关结束回调和提前完成的分析以已有相应订阅为前提，Dev102 的 CREATE 准入没有开放这些行。

**接回[单开例](#单开返柄后谁还持有文件对象)。** 按 Dev124，就绪 SET 仍透传。设各结束请求都送达 FastFAT，挂载与附加未变，按内联改名成功的一次打开核归还次序。

1. **改名返回。** 派发一返，`IopTryNativeReadSet` 先还 Frame、再还 Lower 的临时引用。`IopCompleteRequest` 还查柄取得的 FO 引用，`IopUnlockFileObject` 清 Busy 并还锁引用。无其他持有时 FO 回到 `1 / 1`；原盘、VPB 和 FastFAT 的打开份额仍在（`iofunc.c:135–145,3508–3515,3595–3629`、`irp.c:432–437,473–477,502–513`、`include/internal/io_x.h:36–45`）。
2. **末柄。** 115 由 `IopCloseFile` 发 CLEANUP。Dev124 `NtClose → ObpCloseHandleTableEntry` 销毁表项并减柄数。进程与系统减前均为 1、类型和关闭过程匹配，才把非零的 `HandleEntryDestroyed` 传给 `IopCloseFileWithSource`；包装入口传 FALSE。建柄回滚和删除补送均不足。此时柄数为 0，表项所持的 FO 指针还在。同步 CLEANUP 另取 FO 锁和一份指针引用。`FatCommonCleanup` 先减 `FCB.UncleanCount`，调用 `CcUninitializeCacheMap`，再由 `IoRemoveShareAccess` 撤共享，处理 oplock，置 `FO_CLEANUP_COMPLETE`。CCB 和两个打开数留给 CLOSE。IOP 解锁时还锁引用，关闭回调返回后对象管理器才还表项指针；缓存或其他持有者仍可推迟删除（115 `file.c:2240–2244,2345–2400`；Dev124 `ob/obhandle.c:567–684,807–837`、`ob/obref.c:317–366`、`file.c:2794–2813,2883–2992,4348–4380`、`cleanup.c:680–684,974–1029,1046–1085`）。
3. **末指针。** 指针数归零才进入删除流程，可排队。`IopDeleteFile` 不增 FO 引用，也不调 `IopLockFileObject`。对本例的同步 FO，`file.c:1928–1929` 的 `ASSERT` 若求值，`InterlockedExchange` 会把 `Busy` 置 TRUE，断言检查旧值为 FALSE。原生 CLEANUP 和 CLOSE 各自取还原盘、卷设备和栈顶的临时引用，各自核当前挂载。CLOSE 先准备，再扣本次打开的一份 VPB 引用，随后才试派发；选层时只有 CLEANUP 再比 `FO.Vpb`。原盘设备体的打开计数只减一次：带 `DO_NEVER_LAST_DEVICE` 在发送前减，否则在删除尾部减。115 在 CLOSE 完成后退 FO 表。Dev124 可提前摘柄槽；有独立容器时，CLOSE IRP 完成后 IOP 经 FsRtl 脱开容器，排余槽的工作项，还 FO 所持的初始引用。工作项仍可持表（115 `file.c:1488–1493,1525–1533`、`fsrtl/filtrctx.c:122–176`；Dev124 `file.c:1684–1744,1763–1797,1820–1883,1889–2043,2893–2909`、`volume.c:262–273,305–318`、`DiskLifecycle.c:5737–5811`、`fsrtl/filtrctx.c:49–58,543–600`、`InstanceContext.c:2826–2847`）。
4. **文件系统真正办理关闭。** `FatFsdClose` 可先排队并完成 CLOSE IRP。实办时，`FatCommonClose` 的非递归外层先临时加一份卷打开数。对这次文件打开，依次扣 `FCB.OpenCount`、`VCB.OpenFileCount` 各一份，仅有 `CCB_FLAG_READ_ONLY` 才另减 `ReadOnlyCount`（本例有 `DELETE`，不减），再调 `FatDeleteCcb` 释放 CCB。文件打开数归零才删 FCB，`FatDeleteFcb → FsRtlTeardownPerStreamContexts` 摘剩余 STREAM 和模拟 FILE，载荷等最后引用。外层退出时另扣临时加的那一份。至此才核清本次打开；[少送一个结束包](#fastfat-收不到结束请求时会漏掉什么)或只看到客户计数 `1/1/1` 都不足以证明这些步骤已做完（Dev124 `file.c:4275–4282,4401–4422`、`fatprocs.h:2867`、`close.c:160–165,220–294,500–509,959–978,1063–1154,1183–1208,1256–1285`、`strucsup.c:2046–2079,2277–2296`、`InstanceContext.c:2314–2372,2807–2847`）。

**Dev106 起，谁等结束包。** 配套内核的末柄线程持同步 FO 锁及引用发 CLEANUP；删除线程发 CLOSE，不重新引用待删 FO。进 `FromProducer` 即用掉本次首发权。帧在 PASSIVE 按当前卷选层；若 pre 返回 PENDING，先退出本层作用域、归还调用保护。原线程仍持快照，等客户用原 CBD 交还一次，早答也要经过等待。失答会卡住原包和退场，答复若等同一 FO 锁也可能互等。CLOSE 在 pre 后尝试摘柄槽，帧退快照，再转发或本地完成。下层另返 PENDING 才由 IOP 等本包事件，最后摘队、释放原包。两种等待分开计（Dev106 `file.c:1872–1884,1965–2001,2915–2991`、`CreateOwner.c:1096–1155,1584–1718`、`Interface.c:299–327`）。

**受控观察要求同卷所有参与层都放行**：直接 NO，或挂起后交 NO。以 Dev107 中已关联 STREAM 的客户为例。若清理已过，某层在 pre-CLOSE 记完数后以 `COMPLETE`、`STATUS_SUCCESS / 0`、空完成上下文截停，流计数仍可为 `1/1/1`，FastFAT 实收却是 `1/1/0`，没有关闭队项可扣回这次打开。若截停 CLEANUP，缺清理位，专用 CLOSE 也会落选；能否走到普通 CLOSE 还看末引用。见[底层的回收责任](#fastfat-收不到结束请求时会漏掉什么)。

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

两次结束各自选路。合格时先核原 VPB，分别引用原盘、Lower，再另取栈顶引用。CLOSE 在 `file.c:1899` 准备，`1902` 已扣该 FO 的 VPB 引用，`1915` 才试首发。之后从所持盘检查当前挂载，仍需其他引用，不沿旧 VPB 寻卷。两次各自复核深度、直连、路由，等下层挂起完成再还设备（`file.c:1632–1674,1749–1812,1894–1922,1952–1972,2888–2921`）。

**结束 pre**：Dev55 起有专路。累计 Dev101 `Interface.c:298–343` 至多 APC_LEVEL 接收，仅 PASSIVE 按当时的实例重新选层并逐层准入。先拒未知位，再跳过 `SKIP_NON_DASD_IO`。其余只准 pre，带 post 或同类上下文有多个尺寸则拒整批（`DiskLifecycle.c:4259–4283,4453–4488`）。共享 CBD `Flags=1`，保留原线程、模式、IOSB 和栈标志，参数清零。先弹本层作用域、退执行保护，再处理 PENDING 首答；取消不能代答。

专用 CLOSE 在 pre 和交还结束后、转发或本地完成前尝试摘本 FO 各实例的柄槽，无层也尝试。与实例退役竞争时仅摘得者归还，锁外排 `ReturnWork`。CLEANUP 和普通 CLOSE 透传不做这次早摘；原 CLOSE 完成后 FsRtl 脱开容器，把余槽交给工作项，还 FO 的表引用。工作项稍后才运行也可持有自己的那一份。只有 COMPLETE、空上下文、`STATUS_SUCCESS / 0` 可截停，跳过 FastFAT 后的责任见下（Dev101 `CreateOwner.c:1552–1702`、`file.c:1954–1961`、`InstanceContext.c:2817–2903`、`filtrctx.c:478–543`、`nativefathandle.h:59–79`）。

**Dev61** 起，真实末柄 pre-CLEANUP 或删除 pre-CLOSE 中，原线程最内层未答窗口可对本层实例、原 FO 调 `FltGetStreamContext`。前后验流头、FCB/CCB、挂载和窗口，命中另得引用。删除期不循已扣引用的 VPB 找卷。挂起等待无借用，不授予 Set、Delete 或查名。

**Dev70** 把 `@158/@162` 接到同一窗口（`InstanceContext.c:832–851,2540–2602,2904–2907`）。命中原 FO 后只走专路。PASSIVE、特殊 APC 可用、无顶层 IRP 时只试一次独占 `FilterListLock`；验当前层、打开、清理位和窗口，在自旋锁外读一次 `Flags2 & 0x02` 后复验。锁忙或失配返 FALSE，不回退、不发包。结果仅为布尔值。须排除未登记重入。Ctx 实际调 Get，未直接调支持查询。

**Dev99 增加 pre-CLOSE 的 `FltGetStreamHandleContext @164 / #138`。** 取累计 Dev101，回到 A 和 B。若 A 正在关闭，当前线程最内层已登记作用域的私有主码为 CLOSE、`OriginalFile` 就是 A，查 A 只能走专路。须在本实例尚未答复的 pre 内，PASSIVE、特殊 APC 可用、无顶层 IRP。锁内核进程、卷、清理位、FCB/CCB 和流头，`Create=FALSE` 只借现表。命中和正常缺失都复验窗口。命中增一份客户引用，须 `FltReleaseContext`；上例空表返回 `STATUS_NOT_FOUND`、NULL，零增引。错层、已答或失准都不回落到普通路径（`CreateOwner.c:1422–1445`、`InstanceContext.c:2542–2573,2912–2998,3148–3156`）。

复制柄仍指 A。**独立打开的 B 即使同流，也按 B 自己的打开、实例、卷和柄槽检查**；无柄 B 须有自己的真实 post-CREATE。改写公开目标不能改变 A 的分流。未给 Set、Delete、其他线程或挂答等待期新增权限。仍须排除未登记的同线程普通内核 APC 重入：其 NormalRoutine 可在 PASSIVE 看见外层窗口（`InstanceContext.c:2749–2759,2999–3068`、`ke/apc.c:422–434`）。

### FastFAT 收不到结束请求时会漏掉什么

* 普通文件的 `FatCommonCleanup` 解本 FO 和请求进程的字节锁，按条件更新目录项、截断或执行删除，减 `UncleanCount`，调 `CcUninitializeCacheMap`，再撤共享登记，处理 oplock，置 `FO_CLEANUP_COMPLETE`。共享缓存映射仍可存在；CCB 和打开计数留给 CLOSE（`cleanup.c:680–738,747–950,979–1079`、`cc/fs.c:519–532`、`cc/view.c:1424–1471,1494–1519`）。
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

以下按 **115**。`FatCheckForDismount` 对好卷且 `Force=FALSE` 直接返回 FALSE。显式 `FSCTL_DISMOUNT_VOLUME` 成功时，先刷新，给卷打开记 `CCB_FLAG_COMPLETE_DISMOUNT`，再标坏卷。该打开的 CLEANUP 传 TRUE，此时打开数仍含自己，只尝试把原盘切到备用 VPB，返回 FALSE。旧 VCB 和已有 FO 仍指旧块。卷 CLOSE 到 `FatCommonClose` 实办时才扣直接打开数和总打开数，按只读标志扣只读数，再释放卷 CCB。符合条件的顶层 CLOSE 撤掉临时加的一笔后传 FALSE 复查（`fsctrl.c:3800–3830`、`cleanup.c:462–468`、`close.c:959–978,1000–1010,1193–1262`）。

1. **换块可早于拆卷。** 在 VPB 锁内查 `OpenFileCount=0` 且旧 VPB 引用数等于 `ResidualOpenCount`。条件未齐时，只有强制检查会尝试换块，两路都不拆卷。条件齐备时，两路都调用 `FatSwapVpb`（已换则不再换），清旧块的挂载、锁定和直接写入许可位，保留 `DeviceObject` 供 CLOSE 回送。锁外拆内部流，处理本卷排队的 CLOSE。
2. **删除另查两项计数。** 再入锁，旧 VPB 引用和 `InternalOpenCount` 都归零才清旧块的 `DeviceObject`，锁外删 VCB、调 `IoDeleteDevice`，返回 TRUE。FALSE 仍留 VCB，已换块或已做的清理不回滚（`strucsup.c:2730–2839,2884–3017`）。

释放根目录内部 FO 后，直到 `FatDeleteVcb → FatDeleteFcb(RootDcb)` 才拆根流上下文。观察项仍在时，`FreeRootWatch` 触发解附：`IoDetachDevice → 排 RetireFrame → 置 Detached`，只等解附，不等实例退完（`strucsup.c:684–768,895,2055`、`VolumeDetach.c:108–141,175–202`）。

**累计 Dev101：在途打开挡住哪一步。** 设只有虚拟卷流和根目录内部流各一份残余引用，`ResidualOpenCount=2`。A 单独解析后原 VPB 计数为 3，成功后 `OpenFileCount=1`。CLEANUP 不减两数；删除 FO 先扣 VPB，真正执行 `FatCommonClose` 才扣打开数。计数不齐时，普通拆卷检查返回 FALSE 留待复查。好卷非强制更早返回，关最后一个文件不会自动卸卷（`strucsup.c:476–493,2884–3017`、`cachesup.c:894–927`、`create.c:4796–4802`、`close.c:224–294,1093–1097,1204–1263`）。

1. **FastFAT 拆流。** 通过第一道计数检查后，依次处理虚拟卷流、EA 和根目录内部 FO，排空延迟关闭。`strucsup.c:727` 拆的是虚拟卷头。通过删除检查后，旧 VPB 按标志甚至可先释放；到 `895 → 2055` 删除根 DCB 才撤根观察项。FsRtl 锁内摘项，放锁后回调（`strucsup.c:717–767,827–895`、`fsrtl/filtrctx.c:866–895`）。
2. **先断设备连接。** `FreeRootWatch` 与独立解附可争先。首个置 `Detaching` 者直接或交线程执行 `IoDetachDevice`，清路由并断双向链，排 `RetireFrame`，置 `Detached`。根回调只等这个事件；返回后 FastFAT 可清零 VCB、请求删除 Lower，工作项可与之并行（`VolumeDetach.c:125–154,192–217`、`device.c:1399–1419`、`strucsup.c:981,2980–2987`）。
3. **工作项退卷。** 置 `DiskClosed`，等发布保护 `DiskAdmission`，标卷排空，摘卷、卷上下文和剩余实例。原生 SP1 下，被动实例在各自 Start 前等调用。全批 Start 结束并等完 `DiskCreateOwners` 后，逐实例收尾：活动实例此时才等调用；两类都等各自的持有者，再做 Complete。Start、Complete 各自有回调才通知；仅有 SET 行才等 `SetCalls` 和 `SetOwners`。随后还卷上下文、等卷保护，退卷和绑定引用，最后请求删除 Frame。注销可先摘走实例；零层观察不会留住原 CLOSE 实例（`DiskLifecycle.c:360–455,884–916,1499–1538,4585–4598`）。

[Windows 宿主静态对照](WindowsIo.md#卷设备脱离时谁拆实例)：原因 8 的卷清理在 RVA `757C5` 争排空权。取得者先逐实例拆并等卷保护；已置位者退引用退出该函数。回到设备清理函数，有下层才解附，再请求删除本层设备。宿主还可提前清理合格完成节点；这里的 CREATE 须等实际回卷。

**还有两项未证。** 强制断开或主动失效能先换块；重挂能否复用旧 VCB/VPB 要看卷状态，见下节。设备引用只保对象存储，各次比较相等不能证明跨 pre、等待和发送一直是同一次挂载。还缺换挂前协调在途请求的保证。另一路若由 FastFAT 排入 FSP，CREATE 完成后仍可能用原卷设备取溢出队列；须保到最后一次访问，并核 oplock、重排和取消都已退出（`fsctrl.c:1510–1564,3800–3830,4477–4540`、`workque.c:222,260–262`、`fspdisp.c:83–105,153–156,381–443,452–482`）。

### 显式卸卷后旧文件还能改名吗

从[单开返柄](#单开返柄后谁还持有文件对象)另起一例，保留普通文件 A 的柄，另开同卷、共享且具管理权限的卷柄 C。前三项按 Dev124。**卷控制请求成功、旧文件的 SET 到达 FastFAT、原 SET 在帧内停下，是三件不同的事。**

1. **卷控制。** 树上还有未清理的打开，`FSCTL_LOCK_VOLUME` 可因而报 `STATUS_ACCESS_DENIED`。`FSCTL_DISMOUNT_VOLUME` 却无需预锁。`FatDismountVolume` 要求用户卷打开及 `CCB_FLAG_MANAGE_VOLUME_ACCESS`，否则报 `STATUS_INVALID_PARAMETER`；启动或分页卷拒绝访问，已卸载报 `STATUS_VOLUME_DISMOUNTED`。刷新失效时符合条件的文件可标 `FcbBad`，写保护可使刷新提前返回，不能推定全部标坏（`fsctrl.c:3272–3286,3341–3345,3548–3579,3706–3758,3792–3800,7545–7621`、`strucsup.c:3641–3654`、`flush.c:595–646,964–1024,1042–1097`）。
2. **先卸载，后换块。** 刷新返回后在**卷柄的 CCB** 置 `CCB_FLAG_COMPLETE_DISMOUNT`，置 `VcbBad`、`VCB_STATE_FLAG_VOLUME_DISMOUNTED` 和 `VPB_DIRECT_WRITES_ALLOWED`，正常完成的是卷请求。到这个卷打开的 CLEANUP，卷打开本身和仍持柄的文件打开各占旧 `VCB.OpenFileCount` 一份，`FatCheckForDismount(TRUE)` 只能尝试 `FatSwapVpb`。原盘可改指备用 VPB。即使同盘另挂成功，旧文件删除 FO 时仍扣旧 VPB 引用，实办 CLOSE 时仍扣旧 `FCB.OpenCount` 和旧 `VCB.OpenFileCount`。换块和[最终拆卷](#换了-vpb旧卷何时才删)分开判断（`fsctrl.c:3800–3830`、`create.c:2514–2525,3824–3832,4791–4802`、`cleanup.c:349–353,462–468`、`strucsup.c:2767–2791,2832–2839,2895–2899,2997–3017`、`file.c:1965–1988`、`close.c:1000–1008,1093–1097`）。
3. **旧文件的请求确实到了 FastFAT。** 取参数合格、未被前项拦下的非分页原 SET，或另一个名称 QUERY。`FatCommonSetInformation`、`FatCommonQueryInformation` 各自在 `fileinfo.c:921,556` 调 `FatVerifyFcb`。首查卷卸载位，命中就报 `STATUS_VOLUME_DISMOUNTED`，优先于已删、卷快检和 `FcbBad`，不必等换块。类 48 还先验缓冲和长度。`FatRaiseStatus → FatProcessException` 走普通完成时按原码交回；仍以该包实际完成的状态和 `Information` 为准，不能从派发值、投递或别包推算（`fileinfo.c:433–564,765–961`、`verfysup.c:395–477,1662–1775`、`fatdata.c:482–632,694–770,849–929`）。
4. **原 SET 留在帧内。** 另按 Dev123 私有入口，若首次选择通过、已答 SYNC，最后复核才发现 VPB 不符，见[承诺后未发](#dev123-答应同步后仍未发出的改名)。既未到 `FatVerifyFcb`，就没有这次文件请求的下层结果。原方仍欠同步 post，带原五参交 `Unsent`，不能用卷柄的成功、别包的错误或原包初值补答。反过来，首尾核得同一挂载，也不能证明中间从未换挂。

**介质验证另走一条路。** `FatVerifyVolume` 实际验证时可从根标 `FcbNeedsToBeVerified`。介质不符可置 `VcbNotMounted`、报 `STATUS_WRONG_VOLUME`。`FatMountVolume` 只对仍在的 `VcbNotMounted` 核同一实际设备、序列号、卷标和相应 BPB，匹配才可恢复旧 VPB 与 `VcbGood`，文件还要逐项复核。显式卸载留下的 `VcbBad` 不合这一条件；另挂新卷成功也不会把旧 FO 迁过去（`fsctrl.c:1483–1593,1608–1645,2338–2473,2490–2513`、`verfysup.c:151–205,431–477,1495–1515,1566–1649`）。

**Dev125：沿 A 的原栈查名或改名。** 仍用上述两个打开。分别取足长的 `FileNameInformation`（类 9）和合法的同目录单叶 `FileRenameInformation`（类 10，无根柄、不替换）。A 是同步非警醒、非分页的缓存文件，查柄到加锁未清理，无栈顶提示。取正常顶层、旧栈稳定且原样下传，分配成功，可等待，资源和未决写都能前进。

1. **选旧卷。** 查柄先取 A 一份引用，`IoGetRelatedDeviceObject` 优先沿 `A.Vpb.DeviceObject` 找到原 FastFAT 卷设备 Lower，再取栈顶。锁住 A 又取一份；`Busy` 能挡住 A 的同步末柄清理，挡不住 C 卸卷。即使换块后同盘另挂，A 仍沿用旧 FCB、专用 CCB 和旧 VCB（`iofunc.c:2447–2477,3267–3299`、`file.c:2882–2926,3113–3144`、`include/internal/io_x.h:12–44`、`filobsup.c:288–297`）。
2. **区分两条派发路。** 名称查询走普通派发。原生 SET 先在 VPB 锁内核当前挂载并引用 Lower，放锁后再在 I/O 数据库锁内核直连并引用 Frame。仅置直接写许可位不妨碍这项检查；若走 `FromProducer`，派发一返就先还 Frame、再还 Lower，挂起也一样。C 的 CLEANUP 实际换块后，`A.Vpb` 已不同于原盘当前 VPB，SET 改走普通派发，和查询一样不取这对引用。本版帧跳栈下传，没有 SET pre 或 post（`iofunc.c:92–145,2663–2667,3491–3516`、`Interface.c:272–293,377–400`、`VolumeDetach.c:35–46,63–88`）。
3. **看谁先独占旧 VCB。** 文件请求先取得时，查名共享取 FCB，改名独占取 FCB。若改名先成功、卷仍有效且无别的改名，随后查名可从同一 FCB 取到新名。先放 FCB 再放 VCB，C 可在文件请求完成前取得 VCB，不能按返回顺序倒推（`fileinfo.c:501–556,625–628,685–701,851–961,997–1024,1057–1079,1611–1653,3892–3901`、`fsctrl.c:3779–3800,3811–3847`）。
4. **若 C 先置卸卷位。** 无须等换块。两包各经普通派发到旧卷时，`FatFsdQueryInformation` 和 `FatFsdSetInformation` 仍按上述次序取锁。`FatVerifyFcb` 在填名字或检查改名 oplock 前就抛错；先放 FCB 再放 VCB，两条 FSD 路径都内联完成并返回 `STATUS_VOLUME_DISMOUNTED`（`0xC000026E`），不重投、不转 FSP。单凭 `VcbBad` 推不出这个结果（`io/iomgr/device.c:1664–1674,1692–1724`、`iofunc.c:95–106,3267–3299,3508–3515`、`fileinfo.c:288–291,327–361,851–959,1057–1079`、`fatdata.c:430–431,482–524,551–558,780–844,901–926`）。

查询的错误完成清 `Information`，SET 在本例因初值为零且无人改写才为零。无其他层接手或标挂时，系统服务返原错误，不回抄查询数据，也不写用户 IOSB。完成处理还查柄引用，解锁还另一份。另有合法转交时，须分看各次派发和工作者的末用：FSP 完成本包后仍用保存的 Lower 取溢出队列，有项继续，空才减 `PostedRequestCount`。A 若独立保持打开直到该工作者最后一次在 `fspdisp.c:480` 放锁，就能挡住拆卷。仅持 Lower 的对象引用只能保队列所在的存储；`FO.Event`、`Done`、队列计数和 `Detached` 都不能证明已经放锁（`fileinfo.c:246–280,501–556,685–701`、`verfysup.c:395–413`、`fatdata.c:888–929`、`irp.c:328–359,515–556,1572–1585`、`iofunc.c:2732–2761,3595–3629`、`fatstruc.h:623–670`、`fspdisp.c:381–443,452–482`）。

**A 关闭后，根监视何时通知帧？** 仍按 Dev125，取原生回放已附加并发布的卷。回放用内核柄临时打开根目录，监视项挂在 `RootDcb.Header.FilterContexts`，持 Frame 一份引用。关掉临时柄后，内部流 FO `DirectoryFile` 仍可共用这个头，自己没有 CCB。监视项不靠保留这两个 FO 或旧 VPB 存活（`NativeVolume.c:31–50`、`VolumeDetach.c:107–117,287–331,356–367`、`create.c:2705–2714`、`cachesup.c:873–927`、`filobsup.c:100–114,158–162`）。

1. **两次检查。** A 清理减 `UncleanCount`，删除 FO 在发 CLOSE 前扣旧 VPB 引用，实办 CLOSE 才扣旧卷打开数。在此之前，单是 A 就能挡住首检。复查时须 `OpenFileCount=0` 且旧 VPB 引用数等于当时的 `ResidualOpenCount`，才留着 `VPB.DeviceObject` 撤内部流。`strucsup.c:727` 拆的是 `VCB.VolumeFileHeader`；归还 `DirectoryFile` 也未删根。`FatFspClose` 处理本卷 CLOSE 队列后，旧 VPB 引用数和 `InternalOpenCount` 都为零才清 `DeviceObject`。未过则撤拆卷中标志，保留旧 VCB 和根。通过后可按标志先放旧 VPB，删根 DCB 才拆根流上下文（`file.c:1965–1988`、`close.c:1093–1099,1193–1285`、`strucsup.c:717–767,827–895,2052–2068,2884–3017`）。
2. **先解附。** FsRtl 摘下监视项，放锁后同步调 `FreeRootWatch`。它和独立的设备脱离入口共用 `FltpLeaveWatchedVolume`。首个置 `Detaching` 者负责解附、排 `RetireFrame`、置 `Detached`。根回调只等这个事件；先还临时 Frame 引用，再还监视所持的一份。回调返回后 FastFAT 可清零 Lower 内嵌的 VCB、请求删除 Lower，无须等工作完成（`fsrtl/filtrctx.c:935–974`、`Interface.c:1520–1530`、`VolumeDetach.c:157–177,212–239`、`strucsup.c:960–981,2974–2987`）。
3. **工作项退逻辑卷。** `RetireFrame` 关闭绑定，置 `DiskClosed`，等发布保护 `DiskAdmission`，摘卷和余下实例。原生 SP1 按高度从高到低以原因 `8` 逐个做 Start。被动实例先等调用再做自己的 Start。整批 Start 结束并等完 `DiskCreateOwners` 后，才逐个收尾：活动实例此时等调用；两类实例都等本实例的持有者，再做 Complete。Start 和 Complete 分别在有回调时通知。仅有 SET 行才等 `SetCalls`、`SetOwners`。放卷上下文、等卷保护后，逻辑卷还 Lower、原盘、Frame，绑定还 Lower、原盘、控制设备；再还附加所持的 Lower，申请删除 Frame。工作项另持 Frame 到函数返回后。两台设备的删除请求没有固定先后，最终回收还看各自末引用（`DiskLifecycle.c:388–483,893–929,1400–1412,1526–1567,6236–6258`、`VolumeDetach.c:125–163`、`io/iomgr/iowork.c:18–31,40–56,75–90`、`io/iomgr/device.c:473–505,1354–1420`）。

**只拆实例时，A 可以仍在原卷上。** 手动分离须询问获准，注销直接摘余下实例；谁先摘，谁负责通知。两者都不解附设备。假设走私有 SET，选择持帧的 `DiskCreateOwners` 和入选实例各自的 `SetOwners`，只延后相关引用的归还。若分离或注销先于 post 准入，须已有可回卷结果、卷仍有效，等本实例 Start 结束并复核后，才交一次独立的 DRAINING 副本。不能等还在等本次选择的 Complete，也不能凭 Frame、Lower 尚在就向离卷中的实例补发清理通知（`DiskLifecycle.c:269–275,893–1010,1553–1566,1748–1785,3016–3085,3711–3769`、`Unload.c:129–179`）。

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

**按名导入**。Windows `#177/204/205/189` 对应项目 `@224/225/216/226`，i386 参数为 12/20/24/4 B。项目 `@177/204/205` 已分配给其他接口。`#218` 对应 `FltReleaseFileNameInformation`（项目预测 `@23`），`#34` 对应 `@222`。

**原版 Ctx 直接调用 39 处，合计 15 名。** 按 `ctx.vcxproj:175–178` 四个 C 单元，`CtxInit.c`、`context.c`、`operations.c`、`support.c` 分别为 `11、14、14、0` 处。按用途核名：

* 注册和卷名：`FltRegisterFilter`、`FltStartFiltering`、`FltUnregisterFilter`、`FltGetVolumeName`。卷名探长和取值占两处。
* 上下文：`FltAllocateContext` 4 处，`FltReleaseContext` 17 处；`FltGetInstanceContext`、`FltGetFileContext`、`FltGetStreamContext`；`FltSetInstanceContext`、`FltSetFileContext`、`FltSetStreamContext`、`FltSetStreamHandleContext`。`context.c:653–657` 由 Set 取回原柄槽，源码没有直接调 `FltGetStreamHandleContext`。
* 查名：`FltGetFileNameInformation`、`FltReleaseFileNameInformation`。CREATE 和 SET 各有一对。

这些是调用点，不能当成运行次数。Dev102 的导出清单中能逐一找到这 15 个名字，各处显式实参数量也与清单相符。自动编号项的项目序号是预测值；客户 PE 导入和实际链接仍须另证。

**Dev107 的两种位宽。** `FLT_OPERATION_REGISTRATION` 每行 20 / 32 B，`FLT_CONTEXT_REGISTRATION` 每行 28 / 56 B（项目 `sdk/include/ddk/fltkernel.h:519–551,629–641`）。微软样例 `ctx.vcxproj:3–19` 只列 ARM64、x64；文中 i386 数值按 MSVC 默认对齐推算，不能证明已按 `__stdcall` 编译客户回调。

**取消**：Dev59 起 `FltIsIoCanceled @223 / #165` 只在有权读取绑定的 Cancel 字节时查当前值，不发起取消。CREATE 排空副本及闲置生成 CBD 均返 FALSE。已发 SET 另受[本轮访问期限](#哪些-post-可以查取消或新名)约束。

**私有布局**（i386 / AMD64）：Dev56 到 Dev64 的 ON `SET_REPLY` 虽仍为 92 / 168 B，锁偏移已变。SET 层组含头上限 64 KiB，可容 809 / 475 层，快照另计。Dev79 引入 `CompleteStatus` 时 `FLTP_SET_PRE_RUN`、`FLTP_SET_RENAME_RUN` 为 120 / 216、144 / 264 B；Dev90 静算分别为 136 / 248、160 / 296 B。发布记录从 Dev85 的 208 / 360 B 增至 Dev88–90 的 216 / 368 B，Dev90 连尾部工作者接手指针共 220 / 376 B。Dev91–94 推算发布记录为 268 / 464 B，含尾指针为 272 / 472 B。私有头及使用者须同版。

**Dev97 的路由表和设备扩展**（累计 Dev101，默认对齐，以下均为 i386 / AMD64 字节数）。`ROS_FAT_PARSE_ROUTE` 的首成员 `ReadSet` 保留 `Ordinary / FromProducer` 两指针，仍供 READ、SET、CLEANUP、CLOSE 使用；尾加 `OrdinaryCreate / FromParse`，表由 8 / 16 增至 16 / 32。设备扩展 `EXTENDED_DEVOBJ_EXTENSION` 在原空隙偏移 62 / 114 放 `USHORT NativeFatRouteBytes`，原表指针偏移 64 / 120、扩展大小 68 / 128 不变（`nativefatreadset.h:19–61`、`sdk/include/ndk/iotypes.h:1090–1136`）。

附着前写长度和首成员地址，失败或解附清指针。新核只在指针有效且长度恰符时读尾；指定旧帧的空隙原为零，新核走普通派发，旧帧仍可能有旧行为。旧核只认前缀，配新帧不会走新解析入口。长度不协商 FOCX 语义，须配套重建。解析和打开记录两端限同宽 MSVC、有符号 `char`，排除 clang、Intel、ARM64EC；帧 SP1、核 SP4。不能由单个执行器宏推出全部条件（`VolumeDetach.c:33–67`、`device.c:1411–1415`、`file.c:433–455`、`nativefathandle.h:4–15`）。

**Dev105 起**（行号取 Dev106）：`ReadSet` 两指针前缀不变。`FromParse` 由五参变六参，末参为可选的观察记录输出槽，表尾新增 `ReleaseOpen`。整表从四指针变五指针，即 **20 / 40 B**（`nativefatreadset.h:19–82`、`VolumeDetach.c:43–62`）。若仅将长度字段换成旧值 16 / 32 B，保留有效前缀，普通打开和末柄其余条件均满足：`file.c:451` 挡住专用 CREATE，没留下 CLOSE 来源；`1872–1875` 不查该长度，仍可选 CLEANUP。即使三项都订阅，三个 pre 也可为 `0/1/0`。这只是单项条件对照，不能据此混装。

## 如何复验，什么才算通过

**仅限 115**：按[构建说明](../README.md#build-and-check) 在独立检出依次核 verify、Configure、Build、MakeISO。Win32、x64 分开；仅 Configure 接受 `--native-fat`。OFF 须不定义 `FLTMGR_NATIVE_FAT_VOLUME`，定义为 0 仍算 ON。`DLL_EXPORT_VERSION=0x600` 只选导出级。内核、驱动、私有头和导入库不可混装。

115 四版各 125 名、218 槽、93 洞。OEM ISO 已构建并安装到桌面。每架构 `@218` 宿主桩的用例/委托/复制数（OFF `1441/0/0`、ON `2937/2180/722`）取自源码断言，运行不输出统计。

### 开发版证据

**原包静审发现的编译阻断**。Dev90 的 `FLTP_REPLY_SET` 只在 `CreateOwner.c:66` 定义为 2。Dev85 `CreateOwner.c:64` 的同一宏已被 Dev85 `DiskLifecycle.c:2884` 用于首段拒绝检查；Dev90 `DiskLifecycle.c:3107,3550` 用于首段拒绝和全 NO 直发检查。`CMakeLists.txt:11–16,54–59` 将两者分作不同编译单元，共享头没有该定义。目标配置启用 `FLTP_SET_SYNC_LOWER_PRE` 时，后一个编译单元看不到该宏。这是源码检查结果，未取得这些版本的编译器诊断。

Dev85 的独立修正 D17C 只把 `FLTP_REPLY_SET` 从 `CreateOwner.c:64` 移到共享头 `SetSnapshot.h:72`，未改动 Dev85 和 Dev90 原包，也未重跑 OEM。Dev65–90 各原包未见实编通过记录。Dev91 自行把宏移到 `SetSnapshot.h:75`（Dev94 为 78），后续累计线不叠加 D17C。

**源码范围。** 从 115 独立副本按序核对输入、行号、上下文和两侧文件，分别用 LF、CRLF 逐步还原和逆撤。Dev90 共 34 个变动文件、219 段、819 块。Dev91–94 增加普通 post 的截留、回卷和退场处理，Dev95–99 增加空上下文条件、首次解析交接和关闭记录。Dev100 修正专用入口的 PID 格式。Dev101 只让单独 CREATE 进入恒假的就绪检查，累计 36 文件、249 段、965 块。

**Dev101 实编尝试：0/92。** 外层 Job 在构建入口检查时已有额外进程，尚未调用 `CL`。进程身份未定，不能据此判断源码能否编译。

**Dev102** 在 Dev101 上加 `CreateReady.patch`，只改 `Filter.c` 和 `VolumeDetach.c`，6 块，+52/−2；累计 102 件、36 文件、251 段、971 块。

**Dev102 普通 CREATE 的源码条件。** Native FAT 默认仍为 OFF。启用这条路径要求同树同宽、配置一致的原生 MSVC i386 或 AMD64、默认有符号 `char`，管理器 SP1、内核 SP4，排除 `/J`、clang、Intel 和 ARM64EC。`FLTP_SET_FIRST_EXECUTOR` 包含操作捕获，另须帧端 `ROS_FAT_PARSE_FRAME` 和内核端 `ROS_FAT_PARSE_KERNEL` 配套（根 `CMakeLists.txt:68–74,258–273`、管理器 `CMakeLists.txt:11–31,54–59`、`ReadSetCompletion.h:225–229`、`nativefatreadset.h:36–61`、`ntoskrnl/ntos.cmake:12`）。在这些条件下，可以从源码追踪公开注册、普通打开和注销。对象编译的范围见[Dev102 编译记录](#dev102-管理器的对象编译)；历史对象和余栈推算只适用于各自版本。

**Dev103–111。** Dev103 只将 `Interface.c:424` 的 `%lu` 改成 `%p`。Dev104、105 扩充打开观察，106 的源码复核限受控的结束观察客户。Dev107 仅改 `Filter.c`，i386、AMD64 独立源码复核覆盖活动登记、定长分配和常规回收。Dev108–111 顺接在 Dev107 上，四步合计改 5 个文件、13 段、37 块，+294/−40。20 组交叉案例包括拒入和未结清的情形，均为限定源码判断。旧版从 Dev102 分出的首发入口和从该入口各自分出的三项改动，不能按原件串接。本文 Dev111 行号只取累计 111 件的原文。

**Dev112–117。** 从上述 Dev111 顺接六件，改 6 个管理器文件、16 段、67 块，+691/−46。累计 117 件、36 文件、296 段、1,133 块。Dev117 的 ReactOS `Source` 树按 LF 计为 `f60e44caf930fb739b373af03b20fce8e7279f55`。三条独立旁支各自对照：[首挂成功还上层 post](#首挂成功还欠上层-post)、[直接答复后的取消与查名](#直接答复后带取消位下发)从原 Dev111 分出，[准备前取消](#第一次准备前就见到取消)从 Dev114 分出，均未计入这六步。停点表示这条私有路径不支持继续，不能据此给用户填错误或认定已完成。

**Dev118–120。** 在上述 Dev117 上顺接 `SetMarkedUpper`、`SetCancelAfterPre`、`SetCancelName` 的累计版本。Dev120 的 `Source` 树按 LF 计为 `86fba84325473d3c9c3477cdd0b15dafcad2d4f5`。原[预约回执](#预约归还与原包消费)旁支从 Dev119 分出，未计入此树。

**Dev121 只据私有源码。** 在 Dev120 上加 `SetSlotReceipt`，改 4 个管理器文件、17 块，+213/−3，LF `Source` 树为 `e019251159e694147bc63fe43e9ff83ab3a4c729`。`FLTP_SET_SLOT_RECEIPT` 限 Native FAT、精确 WS03 SP1、原生 MSVC i386 或 AMD64、默认有符号 `char`。按源码布局，三个字节占 `Sent` 与 `Seed` 间的偏移 189–191 / 329–331，请求仍为 268 / 464 B，外块仍为 272 / 472 B。`/J` 没有这三个字节，旧接口不提供归还证明（`ReadSetCompletion.h:9–43,361–380`、`SetSnapshot.h:715–740,769–781`、`DiskLifecycle.c:4741–4749`）。[原线程 post 的调用层次](#原线程调用-post-时还在执行哪些函数)另取 Dev120 旁支。

**Dev122、Dev123 只据源码。** 依次加 `SetCancelBeforePrepare`、`SetDirtySync`，LF `Source` 树分别为 `d57f9d038ca6ab588f59c173a4d619f081fcfe82`、`503c4ab267f1eb5f4e016a18c7d6abe92b784ee5`。前者沿用预约回执的配置，后者同条件启用 `FLTP_SET_DIRTY_SYNC`（Dev122 `ReadSetCompletion.h:9–43`，Dev123 `ReadSetCompletion.h:9–45`）。[三份独立对照](#三份独立的改名对照)不在这条累计线上。未验证实际余栈、并发进展或磁盘结果。

**Dev124、Dev125 只据源码。** 顺接 `SetUnsentClean`（5 文件、24 块，+348/−0）和 `SetIssuerPort`（只改 `DiskLifecycle.c`，16 块，+93/−5）。LF `Source` 树分别为 `912d43d84f5b7944650ae8f9bde179ade1bd7ef1`、`9b4d992212fe669e4ae456481bd15e7d5233f198`。Native FAT 默认 OFF。上述私有改动按 ON、帧精确 WS03 SP1、原生 MSVC、有符号 `char`、匹配的 i386 或 AMD64 推演，内核原生入口取 SP4。`/J` 不适用（两版 `CMakeLists.txt:68–74`、`ntoskrnl/ntos.cmake:9–12`、`iofunc.c:67–74,3508–3515`，管理器 `CreateOwner.h:46–54`、`ReadSetCompletion.h:9–47`、`SetSnapshot.h:72–83`）。[客户直接拒绝](#dev124-标脏后直接拒绝改名)与[实际下发后回卷](#dev125-同步改名何时少一层调用)各有自己的完成依据。未核编译产物、实机余栈、并发进展或磁盘结果。

**Dev126 仍只据源码。** 沿用 Dev125 的构型和生产入口。同步重名例从 `FltpOwnPublishedRename` 算到发送、客户 post、恢复之前，仍各有 `6 / 3 / 4` 个函数在执行。新增的栈上记录和私有函数参数可能改变实际栈用量；源码层数不保证各处都剩 `0x2000` 字节。没有实测机器栈、并发交还或改名结果（`DiskLifecycle.c:2786,2810,2854,3695,3834,4035,4303,4441–4445,4542,4594,5221–5223,5239–5243,5681–5690,5711–5712`、`ReadSetCompletion.h:9–47`、`SetSnapshot.h:1048–1054,1110–1143`）。

**Dev127 的首挂对照。** 沿用上述配套 ON 构型，要求首挂工作者和 post 交还条件同时成立（`CreateOwner.h:46–53`、`ReadSetCompletion.h:9–17,42–47`、`SetSnapshot.h:867–883`）。假定原包和打开保活、余栈足、各方能独立推进。沿用[首挂对照表](#预约归还与原包消费)的两组情形：只有 L，或上层 H 先直接要求同步。早答都在原线程判挂前。晚答在单层时指原分派已返，有 H 时指原线程已在等 L 的答复。两组都假定进入 L 的 pre 时 `Cancel=0`，取消例程始终为空。若置 1，取消方须在入调后、交答前串行置位并结束使用。自 L 唯一一次交答至原包末用，假定取消位保持 0 或 1。每种组合各列拒绝、放行且下层内联、放行且下层先返挂起，共 24 例。下层走法只在确有下发时生效。相对 Dev126 仅[单层带 1 的早晚两次拒绝](#dev127-首挂拒绝时谁完成原包)改变出口，能推到本帧完成的由 12 例增至 14 例。

**Dev128 的登记对照。** 只改 `Filter.c`。`CreateOwner.c`、`DiskLifecycle.c`、`ReadSetCompletion.c`、`ReadSetCompletion.h` 和 `SetSnapshot.h` 五个文件与 Dev127 逐字节相同，前述 24 例出口不变。另按四种主码的非空子集及排列、每行 16 种操作标志和合法回调组合，静态核对 14,756,992 张表。[分类](#dev128-为什么仍拒绝原版-ctx)新增 1,216,896 张含 SET 的候选。公共解析条件、两个结束槽和共用结束路径各取有无，16 组能过操作检查的表均未变。条件齐备时两版各过 28,840 张，含 SET 的为 0。原版 Ctx 四行的 24 种排列全部被拒。上述计数只反映给定条件下的静态分支，未实测注册、线程调度、取消竞争或改名结果。

**私有 SET 路径的时序勘误**。静审以源码为准：仅 post 在归还调用保护前入链；首挂层的早答不能早于本层准入。等待首答时只数已入链各层。例如仅 post、WITH、挂起、同步四层，等第三层首答时只欠第 1、0 层（从 0 编号），第四层尚未进入。有限模型不证明实际调度或等待一定结束。

**退役模型勘误（每种位宽）**：卷 `Base.Flags=0x04000001` 已满足 `VolumeLeaving`，Dev93 手动拆卸复核也拒绝，故可调用样例由 17 改为 16，Dev94 仍为 0。父批和手动查询落败后归父批两例中，准入时仅同伴已通知各有 8 种；只要求同伴先于本实例通知则分别有 21、25 种。

**早期导出数（静算）。** `fltmgr.spec:202–208` 依次增 `@224/225/226`。Dev68、Dev69、Dev78 的 `0x502` 名数为 122、123、124，`0x600` 为 137、138、139；Dev79–90 沿用 Dev78，保留旧号。

**Dev64 的管理器对象记录**：四组 MSVC `/c` 共 92 次（含 4 个 PCH）均返 0，250 条警告。两组 ON 核过 Dirty 比较。`0x600` 各组有 135/136 个定义，缺 `FltGetRoutineAddress` 生成表。未含内核、FastFAT、链接、装载或客户运行。

**Dev68 与正式 115 的 OEM 构建记录**。Dev68 的 Build 中，只确认 `devenv.com` 返回 `4294967295`，未见 `built.json` 或 ISO。旧日志不足以确定原因。随后在正式 115 的独立副本上执行 Configure（x64 Debug，Native FAT ON），根命令和监督程序均返回 `0`，Job 自然归空。事后核实，2,515 个 `.rule` 都是 24 B 的 CMake 占位文件，创建和最后写入时间均在 2001 年，元数据变更时间均在该次配置期间。另有一个进程未能辨认，一个工具映像也缺少当时的文件绑定记录。外部验收结果仍为 **STOP**，未进入 Dev85 修正版的 Build。

### Dev102 管理器的对象编译

**2026-12-30，原始 Dev102 的四组 MSVC Debug 编译均完成。** 只对 FltMgr 运行 `CL /c`。四组均用 `NTDDI_VERSION=NTDDI_WS03SP1`、`DBG=1`、`DLL_EXPORT_VERSION=0x600`。ON 定义 `FLTMGR_NATIVE_FAT_VOLUME`，OFF 不定义。每次调用都返回 0，合计生成 **92 个 COFF 对象和 4 个预编译头（PCH）**。

| 架构 | Native FAT | 成功 / 调用 | OBJ | PCH | 包含行 / 逐次去重后合计 | C4100 | C4152 | C4201 | C4324 | 警告合计 |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| i386 | ON | 24/24 | 24 | 1 | 204 / 166 | 18 | 3 | 4 | 2 | 27 |
| i386 | OFF | 22/22 | 22 | 1 | 172 / 136 | 18 | 3 | 4 | 2 | 27 |
| AMD64 | ON | 24/24 | 24 | 1 | 200 / 166 | 18 | 3 | 4 | 73 | 98 |
| AMD64 | OFF | 22/22 | 22 | 1 | 168 / 136 | 18 | 3 | 4 | 73 | 98 |
| 合计 | | 92/92 | 92 | 4 | 744 / 604 | 72 | 12 | 16 | 150 | 250 |

**哪些代码进了编译。** 每组创建 PCH 的一次 `/Yc` 已计入调用数，其余共 88 次 `/Yu` 使用各自组的 PCH。每组都编译 `Filter.c` 和 `VolumeDetach.c`；ON 比 OFF 多编 `ReadSetCompletion.c` 和 `NativeVolume.c`。两组 ON 的 `CreateOwner.c`、`DiskLifecycle.c` 都能编译，`FLTP_REPLY_SET` 的共享定义在 `SetSnapshot.h:78`，没有另叠 D17C。

**头文件怎样计数。** `/showIncludes` 共列 744 行，在每次调用内按路径去重再相加为 604。四组创建 PCH 时都读到 `sdk/include/ndk/iotypes.h`，仅两组 ON 经该头第 28 行读到 `nativefatreadset.h`。该头第 2 行有 `#pragma once`，`Filter.c:26–29` 在 ON 下再次包含它时，跟踪中没有重复列出。

**警告仍有 250 条。** 按原始诊断逐次计数。C4100 是 `Dispatch.c`、`Lib.c`、`Messaging.c` 的未引用参数；C4152 是 `Unload.c:84,99,193` 的函数指针与数据指针转换；C4201 来自 `ntdef.h` 的匿名结构或联合。C4324 提示对齐填充，四组都有 `InstanceContext.c:91,98`，两组 AMD64 还各有 71 条来自头文件。四次编译 `Interface.c` 均未报出第 424 行的格式问题；Dev102 该行仍用 `%lu` 打印 HANDLE，AMD64 的截断风险仍在。

**证据止于对象编译。** 输入记录含 301 个文件和 90 个目录，共 391 项。供编译的源码和头文件按架构各准备 128 份（各含 9 份生成文件），共 256 份。没有编译生成单元 `RoutineAddress.c`，不能由对象数推定 `FltGetRoutineAddress` 或整张导出表已可用。该批未编内核、FastFAT 或客户，未联合链接、加载或运行。普通 CREATE 的注册、回调、用户结果和注销仍须用同版组件验证。

### Dev107 管理器的首次编译尝试

首次尝试在投送前失败，计划 92 次 `CL /c`，实际调用 **0/92**。没有编译器诊断，错误数、警告数和首个编译错误均无记录，不能据此判断源码。下面是另一次投送。

### Dev107 管理器的四组对象编译

**第二次投送时，编译器实际启动并完成了 Dev107 的 FltMgr 对象编译。** MSVC 14.52.37025 Debug，`/c`、`/Od`、`/Z7`、`DBG=1`、`NTDDI_VERSION=NTDDI_WS03SP1`、`DLL_EXPORT_VERSION=0x600`。两架构各取 Native FAT ON、OFF。下表只计这次调用和原始诊断，与 Dev102 分开。

| 架构 | Native FAT | 返回 0 / 调用 | OBJ | PCH | C4100 | C4152 | C4201 | C4324 | 警告 |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| i386 | ON | 24/24 | 24 | 1 | 18 | 3 | 4 | 2 | 27 |
| i386 | OFF | 22/22 | 22 | 1 | 18 | 3 | 4 | 2 | 27 |
| AMD64 | ON | 24/24 | 24 | 1 | 18 | 3 | 4 | 73 | 98 |
| AMD64 | OFF | 22/22 | 22 | 1 | 18 | 3 | 4 | 73 | 98 |
| 合计 | | 92/92 | 92 | 4 | 72 | 12 | 16 | 150 | 250 |

投送、外层监督和构建三层进程均退出 0。两级嵌套 Job 分别累计 94、93 个进程，最终活动数均为 0。92 次调用已含 4 次创建 PCH，其余 88 次使用 PCH。核对每次标准输出和错误流，共 184 份，错误流均为空，编译诊断 **0 错误、250 警告**。C4324 的 150 条中，8 条来自 `InstanceContext.c`，其余来自 `fltkernel.h`（82）、`wdm.h`（58）、`ntifs.h`（2）。

四组都编译了 `Filter.c`；ON 另编 `ReadSetCompletion.c` 和 `NativeVolume.c`。本批未编内核、FastFAT 或客户，也未链接。

**Dev107 的 FltMgr C 对象 ABI 按组复核通过。** 两组 ON 的 `NativeParseRoute` 各有五槽（i386 20 B，AMD64 40 B），逐槽核对了地址重定位和目标函数签名。`FromProducer` 仍为五参，`FromParse` 为六参，末参是观察记录输出槽。两组 OFF 均无此表。`fltmgr.spec` 的 139 个 `stdcall` 项中，每组有 138 个对象定义；未编生成单元 `RoutineAddress.c`，缺 `FltGetRoutineAddress`。原版 Ctx 直接调用的 15 个函数每组都有定义，含 SET 的活动表仍在登记时被拒绝。实际导出、整套 ABI、装载、运行和原版 Ctx 回调均未验证；不能据此认定 Dev108–128 已编译。

### Dev85+D17C 的实编和余栈

**以下对象只属 Dev85+D17C 旁支的管理器**。同批 MSVC Debug `/c`（WS03 SP1，`0x600`）：i386、AMD64 各 ON 24 次、OFF 22 次，含四次 PCH，92/92 正常退出 0。无错误，250 条既有警告（i386 每组 27 条，AMD64 每组 98 条）。两组 ON 的 `FltpFirstDenyOwner` 均实际比较 `ReplyKind` 与 2。每组 139 个声明中 138 个有对象定义，缺生成单元的 `FltGetRoutineAddress`。未编内核、FastFAT 或 Ctx，未链接、装载或客测。

**取同批两组 ON 对象推算相对余栈**（以下行号只属 Dev85+D17C，数值依次 i386 / AMD64）。限原线程单层直接同步、正常回卷，栈低界和共同调用帧不变，各阶段返回后恢复栈指针。设低界为 L，`IoGetRemainingStackSize` 的样本为局部变量地址 `&End` 减 L。以 `ReadSetCompletion.c:18` 的 Prepare 样本为基准：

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

另核对了用微软原版 Ctx 源码实编的四个 AMD64 WDM Release 对象（WDK `10.0.22621.0`，MSVC `/c`）。从回调入口到目标入口，按仍在栈上的帧和每次 CALL 的 8 B 返回地址计算。两个 post 各有一处指向 `FltGetFileNameInformation` 的重定位，均传原 CBD 和 `0x101`。

* `CtxPostSetInfo` 要求 CBD 状态和 `FltGetInstanceContext` 的返回值都满足 `NT_SUCCESS`。取实例已退栈，查名时 RSP 净降 **104 + 8 = 112 B**（`operations.obj` 第 9 节 `+0x59`）。
* `CtxPostCreate` 只看 CBD 状态是否满足 `NT_SUCCESS` 就尝试查名，净降 **120 + 8 = 128 B**（第 8 节 `+0x48`）。
* `CtxPreCleanup` 和 `CtxPreClose` 均不查名。两者经 `CtxFindOrCreateStreamContext` 只取已有流，到 `FltGetStreamContext` 入口各降 **56 + 8 + 72 + 8 = 144 B**；退回后直接释放引用时到 `FltReleaseContext` 入口各降 64 B。

**与 Dev85+D17C 的 AMD64 Debug ON 对象合算**。假定回调槽与 API 都按预期绑定、ABI 相符、中间没有额外存活帧，同一栈、低界和祖先帧稳定，各次正常退栈。此时 SET 的 **X = 112 B**。下表只算原线程单层直接同步改名和正常无柄 post-CREATE。须仍在本层未答窗口，原对象、视图和下层成功结果有效，非警醒、未取消，PASSIVE、APC 可用、无顶层 IRP 或重入。三处查名样本各要求至少 `0x2000`，表中下降量均从本行起点算起。

| 路径与起点 | 首检 | 构造查询前 `InstanceContext.c:1894` | 类 48 IRP 下发前 `InstanceContext.c:1840` | 起点所需余栈 |
|---|---:|---:|---:|---:|
| SET：Prepare 样本（`ReadSetCompletion.c:18`） | `InstanceContext.c:2172`，464 B | 912 B | 1200 B | **`0x24B0`** |
| CREATE：`CtxPostCreate` 入口、序言前的 `RSP − L` | `CreateOwner.c:2480`，464 B | 1072 B | 1360 B | **`0x2550`** |

**post 已返回，名字也可能没更新。** 例如 SET 的 Prepare 恰有 `0x2000`，正常 post 前仍有 `0x2030`，但查名首检只剩 `0x1E30`，返回 `STATUS_FLT_INVALID_NAME_REQUEST`。两个 post 查名失败都跳过后续上下文操作，释放已取引用，仍返回 `FLT_POSTOP_FINISHED_PROCESSING`，不改 I/O 结果。即使查名成功，后续分配或写名仍可能失败，更新也可能只做了一部分。

这些下限只覆盖指定测点。CREATE 入口值是推算，现场没有在该处采样。两批对象未一起链接或运行，结果不外推到工作者、Dev90–117、改名旁支或 Windows。宿主 Windows 的静态路径另有可配置的 `CallbackStackSwapThreshold`（初值 `0x3000`），低于阈值时尝试扩栈；实际阈值和分支未测。

### Dev56 首次 x64 Debug OEM 整编为何停下

版本沿用旧记录，未独核。OEM 投影已写 `media.json`；`cmd` 自然退出 `1`，双流为空，无 `built.json`。VS、MSBuild 或编译器是否启动不明，不能把 `1` 当 VS 退出码或归因于源码。停在 Build，未补标记或进入 MakeISO，**原因未定**。合成校准只证明采集方式影响双流可见性、子退出 `23` 可被父进程转为 `1`，不能解释原失败。

### 仍需运行验证

* **Dev102 普通 CREATE**：先补齐生成单元，配套构建内核、FastFAT、管理器和单行客户，核对导入、链接与加载。再分开记录注册、Start、卷发布、Setup 和实例高度。用已有叶和缺叶分别核放行、拒绝和仅 post 的次数，另记实发、完成、用户输出和注销等待。对照零卷后挂、手动附加、默认 OFF，以及[高处被动实例开卷](#dev102-下层实例为何挡住开卷)。
* **查询**：分记五参、六参、自有 CBD 的状态、计数、实际写入和尾部。测短缓冲、奇数、超限、错长、撤卷、复用、重复发送和卷 FO 类别限制。有限模型不能代替实测。
* **原版 Ctx**：115 缺导入名，可能在 `DriverEntry` 前失败。Dev102 至 Dev128 仍拒其混合操作表；下列 Ctx 用例还要求相应注册、派发和退出路径开放。依次核链接、导入、装载、注册和实例发布。[旧客体记录](ImplementationStrategy.md) 和 COFF 均不能代替验证。
* **改名**：排除旁路操作，取新流或记下已有槽的实存值。`a.txt → b.txt` 只示意叶名。单开 A，按原线程常规发送路径另核文件系统收包、同一文件的目录项变化和前后名称。改名、查名和更新均成功后，STREAM 和 A 的新柄槽应保存改名后查得的完整规范名。若 FILE 在本次打开时新建且名称复制成功，应保留去掉流名的改名前规范名，以 `a.txt` 结尾。已有 FILE 则应保持改名前的实存值；例如先前由 `x.txt` 改为 `a.txt` 且关联未断，名字仍可能以 `x.txt` 结尾。CLOSE 后 CREATE/CLEANUP/CLOSE 相对打开前的增量为 `1/1/1`。
* **双开**：同实例同 FCB、不同 FO、共享删除。同样条件下 A 改名后，FILE 和 B 的柄槽各自保留改名前的实存值，STREAM 和 A 的新柄槽都记改名后查得的规范名。等 A 的 CLOSE 完成再关 B，相对两次打开前的计数增量依次为 `2/1/1`、`2/2/2`。未改结果的拒绝路径不应更新名字。
* **进展**：测复制句柄、挂起早晚交还、分配失败、拆卸和撤卷竞争。分记 pre/post 的线程、发布、发送、回交、恢复或本地完成、用户 IOSB、末引用清理及遗留等待。另证取消、oplock 等待及重排都已结束，分别记录原包末用、[卷设备队列最后解锁](#交还原包时-fsp-退出了吗)和各自代码退出。

**来源与署名**：[Windows-driver-samples 的 Ctx][tables]（© Microsoft Corporation，MS-PL）是客户源码依据。ReactOS FltMgr（Ged Murphy）和内核（Alex Ionescu、Gunnar Dalsnes、Eric Kohl、Filip Navara、Pierre Schweitzer、Thomas Weidenmueller 等）保留原 GPL 署名；`fltkernel.h`（Amine Khaldi）、`ntdddisk.h`（Casper S. Hornstrup，w32api）保留公有领域声明。
FastFAT `fileinfo.c`、`fatdata.c` 保留 © 1989–2000 Microsoft Corporation 及 MS-PL 记录；Kundows 新增 MIT 文件 © 2026 Kundows contributors，`CreateOwner.c` 保留对 `Modules/FilterManager/Dispatcher/src/dispatcher.c` 的改编说明。逐文件许可和修改通知见[分层记录](../Development/layers.json)及各快照原说明。
[ReactOS PR #5100](FltLibStatus.md) 已关闭未合并。FltLib 只借用了状态转换和同步完成逻辑，保留 Ged Murphy、Copyright 2023 Ratin Gao、GPL-2.0-or-later 的原记录。

[tables]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/CtxInit.c#L137-L208
[cleanup]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/CtxInit.c#L557-L690
[setpost]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/operations.c#L757-L1078
[filekeep]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/context.c#L89-L209
[streamkeep]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/context.c#L330-L445
[replace]: https://github.com/microsoft/Windows-driver-samples/blob/bc620750290b6bd463a8168ade5e54255ab9cac7/filesys/miniFilter/ctx/context.c#L653-L749
