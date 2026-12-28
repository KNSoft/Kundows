# 第 115 层独立静审：FltQueryInformationFile

**通过，限标准信息查询与既有宿主模型。** 2026-12-28，GPT-6.3 Astra（OpenCode）。仅 NT 5.2 SP1（WS03 SP1）开发源码，MSVC i386/AMD64。

- `FileStandardQuery.patch` SHA-256：`0dff3557948cd45f0584e3198c302d2a6e5e6448c6e29226c4fefaa325977444`
- 114 前树：`bfbaf7bb5b709e94a26af2e6a33aade05ef7b343`
- 115 后树：`02501a2916364d7baff5a9fe355c9f0df608f400`

**前像与正逆**　整树号据主核。114 组包尚未完成；前树与 `114-CallbackDataEx` 描述及 `fm114-rlout-8d1a` 的 `check.json`、`receipt.json` 相符。逐件核清单 1,719/1,719，核 164 条命令链和预期退出码。114 双架构驱动 OFF/ON 链接均退 0。i386 489 份、AMD64 454 份 `src` 中共有 453 份，字节全同。

`fm115-fileinfo-f257` 原件 9,597 字节、218 行，2 文件 7 块，+115/−35。分别在两份 114 源码上按原行号内存正套，前后 blob 均符，逆套逐字节还原。仅改 `drivers/filters/fltmgr/InstanceContext.c`（`8cb2e634654f` → `78e8e8a4fdf3`，6 块）和 `fltmgr.spec`（`1723da4ee4c4` → `690006581c39`，1 块）。

## 接口与边界

- `CMakeLists.txt:54` 指定 `NTDDI_WS03SP1`，满足 `fltkernel.h:32–35,1335–1345` 的基线及六参声明。`fltmgr.spec:175` 追加 `218 stdcall FltQueryInformationFile(ptr ptr ptr long long ptr)`，无版本门。按 `spec2def.c` 静算，`0x502` 111→112 项、`0x600` 124→125 项，旧序号不变；`RoutineAddress.cmake` 按筛选后的 DEF 排序纳入新名。四份宿主 OBJ 中 i386 为 `_FltQueryInformationFile@24`，AMD64 无修饰。114 两份 ON 驱动已因 `FltIsDirectory` 导入 `IoQueryFileInformation`。
- `InstanceContext.c:929–1101` 两查询共用参数、打开、准备及完成检查，卷查询仍限类 3/4/7。未定义 `FLTMGR_NATIVE_FAT_VOLUME`（OFF）直接返回 `STATUS_NOT_SUPPORTED`，不碰输出。ON 要求内核调用方保持实例及成功打开稳定至返回，提供可写、互不重叠且不与对象重叠的输出；长度指针可空。须 `PASSIVE_LEVEL`、特殊内核 APC 可用且无顶层 IRP，再核必需指针、实例类型和父对象、文件对象类型及大小。
- 新接口仅 `FileStandardInformation`（类 5），其余类返回 `STATUS_NOT_SUPPORTED`，短于 24 字节返回 `STATUS_INFO_LENGTH_MISMATCH`。`io_i.h:115–122` 类 5 追加访问掩码为 0；不另开句柄或提升权限。仅普通同步、非警醒、缓冲的 FastFAT 文件或目录。核已建句柄、CCB、高级头及过滤上下文能力、注册、当前挂载 VPB、同帧发布、存储与栈顶绑定。排除私有挂载根、分页文件、卷、流、直开、扩展、已清理或撤销、可移除介质及 `DiskSawMount` 路径。
- `Busy` 非零报 `STATUS_DEVICE_BUSY`。这次瞬时读取用于防递归，后来的竞争由 I/O 管理器串行化。注册、VPB 和列表锁均不跨 I/O；前后绑定检查无法排除期间短暂替换、清理或拆卸，不提供生存期保证。

## 真实 I/O 与回写

静核 `I:\kw96s31\src`。`fastfat/fileinfo.c:561–564,639,1195–1227` 先清零并填写整条记录再扣长度。文件取分配大小和 EOF，目录置目录位，链接数为 1，删除待决取 FCB 状态。只向 `IoQueryFileInformation` 传清零的 24 字节私有缓冲和独立计数。`FltIsDirectory` 与新入口均显式 `DECLSPEC_ALIGN(8)`，卷联合体保留此对齐。114 i386 ON 驱动 OBJ 的目录缓冲在 `[ebp-0x1C]`，未见栈重对齐；115 i386 ON 宿主 OBJ 两处均重对齐栈，缓冲在 `[ebp-0x20]`。旧布局不能保证 8 字节对齐。

`iomgr/iofunc.c:239–322,782–875,1376–1389` 引用并锁同步文件对象，先清除 `FileObject->Event`，再向相关栈顶分配普通 IRP。以 `KernelMode`、缓冲和延迟完成标志发送 `IRP_MJ_QUERY_INFORMATION`，经 `Interface.c:280–282,1451–1462` 透传，内联完成或等待挂起结束。此路不走 `NtQueryInformationFile` 的 Fast I/O 分支。

1. 本地拒绝保留两项输出。IRP 分配失败时 `irp.c:45–63` 解锁、解引用，不写计数；`io_x.h:36–45` 唤醒等待者用的是 `Lock`，不会恢复已清除的 `Event`。同步内联错误也可能留下未置位的事件。
2. 仅严格 `STATUS_SUCCESS`、计数恰为 24 且打开与绑定复查成功才复制整条记录（含尾部两字节）。复查失败返回复查状态；其余非负结果，包括错长、信息状态和意外返回的 `STATUS_PENDING`，转长度不符。警告或错误原样返回，不复制。
3. `STATUS_INSUFFICIENT_RESOURCES` 且计数仍为 `MAXULONG` 时保留调用方长度；若已完成的同状态也带该计数，无法区分。其余委托结果均按需回写 `Information` 低 32 位，即使为零、超长或复查失败。计数不作复制界限。`irp.c:377–389,515–550` 及 `internal/io.h:130–133` 表明同步 `NT_ERROR` 可跳过局部 IOSB 写入，因初值为零而回写 0；桩注入的错误计数不代表真实 I/O 必然保留。

**Windows 静态对照（据主核）**　26100.9974 `fltmgr.sys` #201，RVA `[0x602D0, 0x60398)`（200 B），Major 5，另有类 75→71 并置 `OperationFlags |= 1` 的分支。本层不支持该映射。实例仅校验绑定；普通请求走全栈，未实现专用 IRP、实例定向或生成 I/O 回调。

## 宿主实录与复用

`Host.py` 从 112 顺接修订版 113、114、115。独立复算两架构三层正逆，4 路径 7 节 17 块。每架构所用 14 份源码与直接从 114 接 115 的结果逐字节一致。按 `Cases.c:18–24` 从后者各重取 `Body.inl` 23 段（765 行，30,632 字节），按 5 处 FM111、19 处 FM113 标记重组 `Cases.c`（2,112 行，83,762 字节）。逐段范围、摘要及四组构建输入均符，可复用此次串行桩结果。

核清单 33/33、41 项输入、20 项工具及库、命令前后摘要与外录参数、目录。两架构 OFF/ON 各构建和运行一次，8 条命令均退 0；仅构建 stdout 为 `Cases.c\r\n`，外录退 0、双流空。

每架构文件查询试例/委托/复制数：OFF 为 1,441/0/0，ON 为 2,937/2,180/722。覆盖长度 0–64 与大值、非对齐目的地址、可空计数、32 种状态变化及哨兵碰撞。卷查询为 483/0/0、981/737/274；目录判断调用 8,308、8,641 次，ON 查询 437 次。数字来自源码断言，运行无统计输出。本审未运行入口或测试；宿主不验证内核等待、事件和并发拆卸。未实链 115 驱动、客测或合入。

**署名与通知**　`InstanceContext.c` © 2026 Kundows contributors，MIT，保留完整许可、免责和原修改通知。ReactOS FltMgr `fltmgr.spec` 沿用顶层 `COPYING`（GPL v2）；两文件均保留历次说明，新增 2026-12-28 Kundows contributors 通知。`Cases.c`（含 FM111、FM113）、`DiskSource.c`、`DiskLifecycle.c` © 2026 Kundows contributors，MIT；`Host.py` 标 MIT，注明改编自 FM113 Host4。`Filter.c`、`Interface.c` 署 Ged Murphy（GPL），`fltkernel.h` 署 Amine Khaldi（公有领域，保留 Kundows 修改说明）。只读对照 ReactOS I/O 源码沿用 GPL，署 Alex Ionescu、Gunnar Dalsnes、Filip Navara、Pierre Schweitzer，`file.c` 另署 Eric Kohl；FastFAT `fileinfo.c` © 1989–2000 Microsoft Corporation。

**核验 SHA-256（相对 T0）**

- `fm114-rlout-8d1a/SHA256SUMS`：`bcfb4de6f18dfcc1bf52f74f43a59d4f6a575e21c35f37a28cb1e0d518bdcbcc`
- `fm115-host-1d6b/Host.py`：`d39f59375818469f04fa976b7d0b1ed9dee19ee6a45667e5a1fde8ff47ed7b81`
- `fm115-cases-c118/Cases.c`：`ca6475c313fbfca10169ad1e57a7517b9845d137df6e1b7748061cb64108cdf5`
- `fm115-hout-792c/SHA256SUMS`：`2984edec584311ce98afdd10470e25e8537d92c19167ca87a0ec1da98b137a86`
- `fm115-hout-792c/commands.json`：`038f21dd15b0b5cc1d6ab09d7125514e8e5fd4ff246a0e1eb36dd7cdd2c26b4b`
- `fm115-hlog-792c/host/invocation.json`：`40c5db82b06b7680b8f5ffdc393696f5660c1a846ad3753aa44bb3bc169c5cd0`
