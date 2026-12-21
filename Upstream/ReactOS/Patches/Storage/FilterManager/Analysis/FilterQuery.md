## 071–074 · 过滤器枚举与按名查询（Windows x64 / WOW64）
分支按源码对照：071 树 `4fb35654041681223eeffd90cca4bfa3c2cfa1d6`，072 树 `9db3ff9a9d61e1e9bc623805fd5bd31c485d1976`；CLI 取修订版 `fltmc.cpp`。本轮无分支客体实测。
Windows 11 Enterprise 26H2 `26300.10251`。K/U/C 仅指下表 x64 静态样本，后接相对各自映像基址的十六进制 RVA，不套用于 WOW64。调用路径据静态分析，无现场 KD。

|模块|PE 固定版本|基址|SHA-256|
|---|---|---|---|
|K · fltMgr.sys|26100.9974|`0x180000000`|`5afe3647c4903af4f5d49cad57ee89bb136ab8f44d10db81fa95f85600e85dd8`|
|U · FltLib.dll|26100.1150|`0x180000000`|`c66bf3450aae154d5602e92c95fe49d81f3848c9113db607ff2abcaaa4b3bb24`|
|C · fltMC.exe|26100.9549|`0x140000000`|`a760fb38c2762cabb55eed536826b938a3120cccadf4b9920f7f02f6890de7bf`|

### 单行 ABI
WS03 SP1 目标的 `fltuserstructures.h` 有类号 2，但公开 Standard 布局受 `FLT_MGR_LONGHORN` 限制（Vista 起）。071 在 `fltmgrint.h` 定义私有结构 `FLTP_AGGREGATE_STANDARD_INFORMATION` 并断言各分支头长，属兼容扩展；未采样 WS03 二进制。
下表为十进制字节。`NextEntryOffset=0`，与 Flags、帧号、实例数均为 ULONG；串长和行内偏移为 USHORT。UTF-16 名称（N）紧随所选分支头，高度（A）紧随名称，无终止符或尾部填充。

|类 / 分支|行长|外/内 Flags 值（+4/+8）|帧号/实例数位置|名长/偏移字段位置|高度长/偏移字段位置|
|---|---|---|---|---|---|
|0 Full mini|14+N|—|4/8|12，名内联于 14|—|
|1 AggregateBasic mini|24+N+A|1/—|8/12|16/18|20/22|
|1 AggregateBasic legacy|12+N|2/—|—|8/10|—|
|2 AggregateStandard mini|28+N+A|1/0|12/16|20/22|24/26|
|2 AggregateStandard legacy|20+N+A|2/0|—|12/14|16/18|

### 索引、按名与实例数
- K:58C80 `FltEnumerateFilterInformation` 分流。Full 经 K:592C0 正向遍历帧和注册链，只给成功引用的 mini 编号，命中调 K:59500 `FltGetFilterInformation`。071 `AggregateIndex.inc` 的 `FltpQueryMiniIndex` 持 `FilterListLock` 共享锁按高度降序从零计数，只引用命中项，解锁后填行再解引用。
- K:58CD0 经 K:590C0 取注册驱动表，逆序遇 FltMgr 占位即展开下一帧。071 `Aggregate.c` 的 Basic/Standard 共用单帧索引：后注册 legacy 逆序 → mini → 先注册 legacy 逆序，mini 耗尽后沿用剩余索引。按驱动对象识别占位；缺失（含空表）报 `STATUS_INVALID_DEVICE_STATE`，重复报 `STATUS_NOT_SUPPORTED`。
- 分支每次聚合在列表锁外调 `IoEnumerateRegisteredFiltersList`（入字节数、出对象数）。短表先释放已引用前缀再扩容，连续四次不足报 `STATUS_RETRY`；行短不重取表。驱动表与 mini 链分时取样，跨次增删可能重行或漏行。
- K:6DBA0 经 K:58480 `FltGetFilterFromName` 忽略大小写查注册 mini，未命中 `0xC01C0013`；K:5153C 按 CCB 中的对象调 K:59500。071 `Query.c` 在列表独占锁下为注册项分配不复用的 `QueryId`，Get 每次在共享锁下重新引用，拒绝 draining，旧句柄不转指同名新注册。按名和 Full 均不查驱动表；Get 支持 0/1/2，聚合 mini 用默认高度。
- **074 · 常驻名称比较**（树 `1ded5d67ebde3f4add4d6be4155d0849d8d15a55`）。Windows K:58480 仅据静态观察确认按名忽略大小写；下述稀疏表为分支内核私有实现，不改导出或公共 ABI。
- 项目头与 WDK 10.0.26100.0 对 `FltGetFilterFromName`、`FltGetVolumeInstanceFromName` 标注的 IRQL 上限均为 APC_LEVEL，但 `rtlfuncs.h` 与 `wdm.h` 均将 `RtlUpcaseUnicodeChar` 限于 PASSIVE_LEVEL。
- `DriverEntry` 在 PASSIVE_LEVEL 先建表再启动配置读取器。建表用与注册配置相同的 NLS 大写映射遍历全部 65536 个 WCHAR，按高字节分页，仅非恒等页在非分页池分配 256 项。建表或启动失败回收已分配页和已建锁；若启动后、发布前失败，先停读取器再回收。发布后表随管理器常驻只读。
- 过滤器名与实例名共用 `FltpEqualFilterNames`：持 `FilterListLock` 先比字节长度，再按 `Length / sizeof(WCHAR)` 逐个比较，原值不同时才查表。内嵌 NUL 计入长度并参与比较，不截断后续字符；查询时不调用限 PASSIVE 的 NLS 例程。
- 过滤器名必传；仅 `InstanceName == NULL` 时省略实例名条件。传入的 `UNICODE_STRING` 须满足 `Length`、`MaximumLength` 均为偶数字节，`Length ≤ MaximumLength`，容量非零即须有 `Buffer`；不合法返回 `STATUS_INVALID_PARAMETER`。合法的零长名称按空串比较，仅与零长名称相等。
- K:596F0 遍历 `FilterLink` 排除 `Base.Flags & 0x2` 的 zombie。分支 `DiskLifecycle.c` 中 `LockLifecycle` 与 `ChangeMembership` 的独占锁顺序为 `FilterListLock` → 卷实例表 → 过滤器实例表，挂摘与增减同锁完成，当前无留链 zombie；`Query.c` 共享锁读 `InstanceList.rCount`，即已发布且未摘链数，不另筛标志。

### 072 · legacy Standard 高度
- K:4A82C 经 K:5BD90 取 `DriverName` 末段。仅 Standard 在释放帧表锁后、比较容量前，经 K:4C898、K:659E0 按 `DriverExtension.ServiceKeyName` 查 `ControlSet001\Services` 下的 `Group`，忽略大小写整串匹配 K:3A860，失败或未命中则 A=0。071 的 legacy 高度恒空；072 同取显示名，按服务名查 `CurrentControlSet\Services`。
- 072 `FltpWriteLegacyRow` 只保留命中槽的驱动引用，不持列表锁或 CCB 锁。仅在 PASSIVE_LEVEL、`!KeAreApcsDisabled()`、`IoGetTopLevelIrp()==NULL` 且有驱动扩展时查键。服务名须为非空单段，≤510 字节，无 NUL 或反斜杠。
- `FltpReadLegacyAltitude` 用临界区覆盖开、查、关，禁普通内核 APC，使同线程注册表回调重入时跳过查键。一次查询限 `0x140` 字节，要求长度自洽的非空 `REG_SZ`，仅末尾一个 NUL。环境不符、开查关失败、值畸形或未命中均回落 `A=0`、偏移 `20+N`，容量够仍成功。
- 核对 23 个组名，22 个命中字面值。例如 `Filter` → `429998.99`；以下省略 `FSFilter ` 前缀：Top → `409998.99`，Activity Monitor → `389998.99`，Undelete → `349998.99`，Imaging → `174998.99`，Virtualization → `139998.99`，System → `29998.99`；Infrastructure 未命中。不能统一按区间上限推算。

### 长度与搜索游标
- K:5954E、K:4A913 行长中间量为 16 位；分支按 ULONG 计长，高度偏移超 USHORT 报 `STATUS_INTEGER_OVERFLOW`。对双方可表示的行，内核第五参数在容量足够（含恰足）时回写实际长度；短缓冲（含零）回写所需长度，报 `0xC0000023`，不写行。
- 非法类 `0xC000000D`：Enumerate 保留长度，Get 清零。耗尽 `0x8000001A`：Full 保留长度，聚合清零。分支其余错误清零（长度指针有效时）。K 聚合另有两例：底表查询成功且驱动数为零时成功无行；占位缺帧报 `0xC01C000A`，两者均零字节。
- K:513C4/58B60 First 先清文件对象游标，Next 取当前值，仅 `NT_SUCCESS` 推进。072 `Dispatch.c` 的 `FltpQueryFilterSearch` 按文件对象共享 CCB；先保存类号，快速互斥锁内取代际和索引（First 取 0），解锁恢复调用者 IRQL 后枚举，再加锁核代际。
- 代际变化便丢弃本次行、错误和所需长度，合计最多四次尝试，四次冲突报 `STATUS_RETRY`、零字节，不提交、不回拷。代际相符才提交：成功且非空才推进并换代；**First 失败或空批在提交时复位到 0**，即使原值为 0 也换代。Next 失败或空批不动；索引或代际将回绕则报溢出。

### FltLib 与静态导出（x64）
- U:27D0/2390 `FilterFindFirst`/`FilterCreate` 以 `0x8400C` 绑定搜索（3,0）或按名（0,8；N,4；名称）。First 开设备失败不改长度，绑定或首查失败关闭已开句柄。First、U:2930 `FilterFindNext`、U:2BD0 `FilterGetInformation` 以 `0x84024/0x84028/0x8402C` 传 4 字节类号。
- U:3A84 同步请求待决时等文件句柄，取 `IOSB.Information` 低 32 位后转状态；U:3C38 将 `0x801C0001` 映为 `0x8007007A`。分支等请求事件；`Dispatch.c` 短缓冲清 `IRP_INPUT_OPERATION`，报 `STATUS_FLT_BUFFER_TOO_SMALL` 和所需长度，不回拷行。不能由 HRESULT 反推 Windows 内核处理。
- `FilterFindClose`、`FilterClose` 共用 U:20F0。**仅对照 Windows 与旧 070 PE**：九个接口均可按名解析，hint 不是序号。上述六个用户接口序号相同；`FltEnumerateFilterInformation`、`FltGetFilterInformation`、`FltGetFilterFromName` 分别为 Windows `76/117/116`、070 `27/30/29`，不可按序号互换。

### Windows 公开 API 实测（26300.10251）
- x64 FltLib.dll 固定版本 `10.0.26100.1150`，显示版本 `10.0.26100.9949`。x86（WOW64）FltLib.dll 固定版本 `10.0.26100.1`，SHA-256 `f52cd7a4a483e7f5260b62217460a0625686ab7f0f362a204dd39fab4f0649b9`。
- **x64 Python 探针**共调用上述六个 API 25 次。前两条均为 mini，类 0/1/2 的 First/Next 分别为 28/22、50/48、54/52 字节；按首名 Create 后 Get 得 28、50、54，名称及可用高度一致，均 `S_OK`、单行。两种 Close 均 `S_OK`。
- 类 2 First/Get 给 53 报需 54，Next 给 51 报需 52，均 `0x8007007A` 且缓冲未改；First 输出 `INVALID_HANDLE_VALUE`，Next 同句柄重试仍得原第二条。恰足均成功，First/Get 给 70 只写 54。
- **[原生 C 探针 Standard.c](../Tests/UserMode/Standard/README.md)**（WDK `10.0.22621.0`）：x64 与 x86（WOW64）各完整枚举 Standard 两次，每轮均为 13 条 mini、0 条 legacy，均以 Next `0x80070103`、0 字节结束。两进程实际退出码均为 0，stdout 的 SHA-256 均为 `4636906d53b8b2f3ce4f77b121eb02119b6b558ff3ae80e38578b54ab2891eec`。
- 两版均核过 Basic 前两行及首个 mini 的按名 Full/Basic/Standard。Standard First/Next/Get 分别需 54/52/54 字节；少 1 字节时缓冲未改，Next 原句柄恰足重试成功；恰足及多给 16 字节均与各自参考行逐字节相同，余区和保护区未改。
- 两组实测仅覆盖该 Windows 环境，未验证 legacy、空表、非法类或并发卸载；不能据此外推 Kundows 客体行为。

### `fltmc filters`
- C:40CC → C:3330 与修订版 `Run` → `Enumerate`：默认或显式 `filters` 固定 1024 字节。Standard First 任一负 HRESULT（含短缓冲、无项）均先用 Full 重开一次，跳过 Basic；Next 沿用选定类，不扩容、不回退。最终 First 为 `0x80070103` 时提示空表、无表头、成功；Next 同码静默成功结束。诊断前关闭有效搜索句柄，忽略关闭失败。
- C:3410 在 First 非负后、处理首批前只印一次表头。修订版另验句柄有效、长度偶数且不超窗口（另留 2 字节）；**零字节成功批跳过行、继续 Next**，首批为零也印表头。C:38B4 按返回顺序循相对偏移至零或累计达返回长度；分支要求非零偏移小于余长，Standard/Full 按 8/4 字节对齐，按实际分支头验串。
- Standard 外层先判位 0（mini），再判位 1（legacy），均无则跳行。C:2130 以首个点拆高度，点归后段，无点则后段空；两缓冲容量含 NUL 为 48/16 WCHAR。分支按计数拆分，窗口内合法长串完整保留，超列宽后续列右移，不改写小数或补零。
- Windows 资源合成排版与早前另存的 14 行 CLI mini 样本：零基 UTF-16 码元，常规宽度名 `[0,30)` 左，实例 `[36,41)` 右，高度 `[47,54)` 右、`[54,59)` 左，帧 `[61,64)` 右；实例和帧按有符号十进制。legacy 无实例或数字帧，标记从 60 起，Windows 随语言变，分支固定 `<Legacy>`。分支 Full 高度留空；C 共用 mini 模板但未见准备高度参数，未实测 Full 或 legacy 输出。
- C:34C2 对最终错误 `0x80070002` 用专门消息 `0x40002737`，其余失败报 HRESULT 后由 C:259C 查系统文本，失败再报 `0xC0002725`。分支表头和空表提示用自身资源。C:3D08 重定向用 OEM 代码页，分支用无 BOM UTF-8。

### 073 · `filters` 最终错误
- 073 后树 `d7edad5bf2ca3978d95028102574256fc1ea5306`。仅 `filters` 的最终 First 或 Next 报 `0x80070002` 时，`ReportError` 专门提示“FltMgr 未加载，无法列出过滤驱动”。其余错误先用 `IDS_ERROR_FILTERS` 报完整 HRESULT，再以原值调 `FormatMessageW` 查系统文本；查找失败立即取 `GetLastError()`，并列输出原 HRESULT 和查询错误码。
- 17 种语言的资源各新增 `IDS_FLTMGR_NOT_LOADED`（33）和 `IDS_ERROR_LOOKUP`（34）。用 SDK `10.0.28000.0` x64 RC 分别编译同组 17 种语言的 `STRINGTABLE`（A 修改前、B 修改后），两次实际退出码均为 0。A、B 各 51 块，B 保留全部 459 条原字符串，仅新增 34 条。该结果仅验证字符串表资源，不能据此推断运行时语言选择或客体行为。
