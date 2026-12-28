# 第 113 层独立静审：FltQueryVolumeInformationFile

**通过，限修订版与 Host4 宿主模型。** 2026-12-28，GPT-6.3 Astra（OpenCode）。NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `FileVolumeQuery.patch` SHA-256：`055033a6663c0089bc4f7a54948b16859a799dfa17ba66f93fa22241ccd59a1a`
- 112 前树：`926c58d6021117d6e6b44124af7b2e85177e2744`
- 113 后树：`d8c1c18ca08978b6a752d22a83e63968aeba00bf`

**来源与正逆**　完整树号据监督者整树核算，分别与 112 包报告、114 描述前树相符。核 112 清单、`check.json`、`receipt.json` 与包报告；逐件验 i386 489 份、AMD64 454 份 `src`。共有的 453 份字节一致，每架构 75 份同时符合包中 blob、SHA-256 和转 CRLF 后的投影摘要。

`fm113-fsquery2-77cb` 原件 6,012 字节，2 文件 3 块，+109/−0。两架构分别在内存按原行号正套，前后 blob 全符，逆套逐字节还原。仅改 `drivers/filters/fltmgr/InstanceContext.c`（`2628f28e6f5f` → `8cb2e634654f`）和 `fltmgr.spec`（`abd2add8bf7c` → `96637e5c130a`）。

## 接口与支持范围

- `CMakeLists.txt:54` 指定 `NTDDI_WS03SP1`（`0x05020100`）。满足 `fltkernel.h:32–35,1358–1368` 的 `FLT_MGR_BASELINE`；原六参声明与实现吻合，`KeAreAllApcsDisabled` 在该版本可见。`FLTAPI` 为 `NTAPI`，追加无版本门槛的 `216 stdcall FltQueryVolumeInformationFile(ptr ptr ptr long long ptr)`。按 `spec2def.c` 静算 `0x502` 为 110→111 项，`0x600` 为 122→123 项，旧序号不变；`RoutineAddress.cmake` 按筛选后的 DEF 排序纳入新名。
- 四份宿主 OBJ 核见 i386 `_FltQueryVolumeInformationFile@24`、AMD64 无修饰名；112 双架构 `libntoskrnl.lib` 有 `IoQueryVolumeInformation` 导入，i386 为 `_IoQueryVolumeInformation@20`。宿主用的是同签名桩。
- `InstanceContext.c:921–1024`：未定义 `FLTMGR_NATIVE_FAT_VOLUME` 时直接返回 `STATUS_NOT_SUPPORTED`，不碰输出。ON 要求内核调用者维持实例和已成功打开的文件对象至返回，提供互不重叠的可写输出，长度指针可空。须 `PASSIVE_LEVEL`、特殊内核 APC 可用且无顶层 IRP，否则 `STATUS_INVALID_DEVICE_STATE`；必需指针、实例类型或父对象、文件类型或大小检查失败为 `STATUS_INVALID_PARAMETER`。
- 仅 `FileFsSizeInformation`、`FileFsDeviceInformation`、`FileFsFullSizeInformation`（类 3/4/7，分别 24/8/32 字节，对齐 8/4/8）。其余类拒绝，短缓冲返回 `STATUS_INFO_LENGTH_MISMATCH`。`io_i.h:210–226,246–262` 三项追加访问掩码均为 0；需 `FILE_READ_DATA` 的类 6 不在内。无新开句柄、提权或用户地址探测。
- `CheckVolumeQueryOpen` 只接受 `CheckDirectoryOpen` 需实际查询的路径。核已建句柄、CCB、支持过滤上下文的高级头、已注册 FastFAT、当前挂载 VPB、已发布同帧实例与卷、存储及栈顶绑定。排除清理或撤销中的打开、私有挂载根、分页文件、卷、流、直开、扩展、异步、可警醒、无缓冲、可移除介质和 `DiskSawMount` 路径。清理、拆卸、待验证可分别报 `STATUS_FILE_CLOSED`、`STATUS_FLT_DELETING_OBJECT`、`STATUS_VERIFY_REQUIRED`。`Busy` 非零报 `STATUS_DEVICE_BUSY`；这次读取只防递归，随后竞争由内核串行化。

## 委托与失败语义

静核 `I:\kw96s31\src`。`fastfat/volinfo.c:317–428,709–735,778–800,966–989` 先写完整结构再扣长度，故必须先验最小长度。解除注册、VPB 和列表锁后，将清零的 `union DECLSPEC_ALIGN(8)` 及独立 `ULONG` 交给 `IoQueryVolumeInformation`，只传所选结构大小。Device 类取 FastFAT 的磁盘类型和目标特征，不走 `NtQueryVolumeInformationFile` 补挂载位的快路。`iomgr/util.c:347–353` 的 `IoCheckQuerySetVolumeInformation` 尚未实现，本层不依赖它。

`iomgr/iofunc.c:239–322,782–875,1396–1409`：内核引用并锁定同步文件对象，按相关栈顶分配普通 IRP，以 `KernelMode`、缓冲和延迟完成标志发送 `IRP_MJ_QUERY_VOLUME_INFORMATION`。`Interface.c:280–282,1451–1462` 透传到下层；内联完成或等待挂起结束后解锁，返回局部 IOSB 的 `Information` 低 32 位。

1. 本地拒绝不改两项输出。IRP 分配失败由 `irp.c:45–63` 解锁、解引用，计数未赋值。`STATUS_INSUFFICIENT_RESOURCES` 且计数仍为 `MAXULONG` 时保留调用方长度；同状态且低 32 位恰为该哨兵的异常完成也无法区分。
2. 仅严格 `STATUS_SUCCESS`、计数恰好且复查绑定成功才复制定长数据。复查失败返回复查状态；其余非负结果（含短长不符、信息状态或意外返回的 `STATUS_PENDING`）转长度不符。警告和错误透传，不复制数据。
3. 除哨兵情形，委托后有长度指针就写回所得 `ULONG`，包括零、复查失败或超长计数，不能据此判定已复制。`irp.c:377–389,515–550` 与 `internal/io.h:130` 表明同步文件的 `NT_ERROR` 路径可不填局部 IOSB，因初值为零而回写 0；警告可带计数。桩注入的任意错误计数不代表内核保留原值。

**Windows 静态对照（据主核）**　26100.9974 `fltmgr.sys` #205，RVA `0x13670`：`FltAllocateCallbackDataEx(Flags=0)`，Major `0x0A`，`FltPerformSynchronousIo`，按需回写 `Information` 低 32 位并释放，分配失败不改长度。本层未实现 FltMgr 专用 IRP、实例定向发送或生成 I/O 回调；实例只用于校验，普通 I/O 经过全栈。前后复查不能排除期间的瞬态变化，也不覆盖另一个接口 `FltQueryVolumeInformation`。

## Host4 已有记录

核清单 33/33、34 项输入、20 项工具及库、8 条命令前后摘要与外录参数、目录。按两架构后像分别重取 `Body.inl` 21 段（669 行，27,078 字节）；按 5 处标记拼入 FM111 得 `Cases.c`（1,612 行，60,267 字节）。逐段范围、摘要及四组构建输入均吻合。i386 ON 的 OBJ 可见栈按 8 字节对齐，`Info` 在 `[ebp-0x28]`，返回计数在 `[ebp-0x34]`。

- **实录**：两架构 OFF/ON 各构建、运行一次，均退出 0；仅构建 stdout 为 `Cases.c\r\n`。运行与外录双流空，外录退出 0。
- **断言**：逐项复算每架构的试例/委托/复制数，OFF 为 483/0/0，ON 为 981/737/274。覆盖 0–64 字节、可空长度、非对齐目的地址、桩参数及对齐、锁序、输出保护、29 种状态变化；ON 含 6 次模拟分配失败和 6 次资源错误哨兵碰撞。计数由源码断言给出，运行未打印统计。
- **旧失败（据主核）**：Host2 i386 OFF 的 CL 报 C5287，退出 2；Host3 i386 ON 退出 30483，第 483 例地址模 8 为 4。修订保留断言并显式指定 8 字节对齐。两次原失败均不追认，未进入失败目录。

本审只读源码、对象和既有实录。未重跑入口、编链整树或客测；桌面串行桩不能验证真实内核 I/O、并发拆卸或 Windows 等价性。

**署名与通知**　`InstanceContext.c` © 2026 Kundows contributors，MIT 许可、免责及 12-21/22 通知保留。ReactOS FltMgr `fltmgr.spec` 沿用顶层 `COPYING`（GPL v2），保留历次修改说明；两文件均新增 2026-12-28 Kundows contributors 通知。`Cases.c`（含 FM111）、`DiskSource.c`、`DiskLifecycle.c` © 2026 Kundows contributors，MIT；`Host.py` 标 MIT 并列出改编来源。摘体 `Filter.c`、`Interface.c` 署 Ged Murphy（GPL），`fltkernel.h` 署 Amine Khaldi（公有领域，保留 Kundows 修改说明）。只读对照 `iofunc.c`、`irp.c` 署 Alex Ionescu、Gunnar Dalsnes、Filip Navara、Pierre Schweitzer（GPL）；FastFAT `volinfo.c` © 1989–2000 Microsoft Corporation。

**核验 SHA-256（相对 T0）**

- `fm112-rlout-2b65/SHA256SUMS`：`a12248ff011a3340be6beee6c6e89f93ef637384cc4a9e1e595cb919706807f2`
- `fa112-952b/package/report.json`：`8c8a796fafb7f14cae1d6612a46b3c031f4f393c229b1a393875cdfcf18eb013`
- `fm113-host4-233b/Host.py`：`24b181cc4d9e6871f2f4b19bfeecbeb5854fc1370b88cca7abd30f4a08d3540e`
- `fm113-cases4-38df/Cases.c`：`6f409d652b505300def9629097a4f5d61db484dbe8482aa56458a3c6eacec050`
- `fm113-hout-834a/SHA256SUMS`：`2cbd19728ecafb1dfd31418ddc7efda95ce81dc6c225ba96da22a6d81eb1f6b0`
- `fm113-hout-834a/commands.json`：`7f38948484859fda246c3c8cf072cc30158bfe93b685f71518313f646ecd505e`
- `fm113-hlog-834a/host/invocation.json`：`7f3d8bb0c260c8ab3f76ed590adda9f2ba94bb791c3ba0c7b54740c9f6aea787`
