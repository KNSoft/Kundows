# 第 111 层独立静审：FltIsDirectory 的提前返回与查询结果

**通过，准接 110-PrintMsg。** 2026-12-28，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `DirectoryResult.patch` SHA-256：`ea158741abb75d038b01f06e07184ff3b755119e6e11b10e7a68327ce440a141`
- 110 前树：`d08c197e730b7e456231ec455858f7302258d21b`
- 111 后树：`b10dbfb75e4007693073a84c11eb262430528d8d`

**静核。** 完整树号据主核。独立副本与 `fm111-dir2-1c4a` 原片逐字节一致（7,188 字节，仅 `drivers/filters/fltmgr/InstanceContext.c`，5 块，+88/−28）。核 `fm108-rlout-192e` 双架构 `src` 清单、`check.json`、`receipt.json` 及 `raw` 第 24、50、106、132 号编译记录。两树的该文件均与 108 包清单相符，109、110 均未改动它。

从 `fm102-rlout-b6a9` 双架构源码复核宿主推导链，104 缺的 16 份语言资源用 `fm73-msg-54ad` 同哈希原件。顺套 103–108 后，35 个变更路径及另摘的 `DiskLifecycle.c` 与 108 两份实存源码逐字节相同。再以实存源码顺套 `fm114-layers-A1c6` 的 109、`fm114-layers-B837` 的 110 和本片。每架构全链 45 个文件段、151 块，零偏移，逐层 35 路径摘要及前后 blob 均符，逆套逐字节复原。

| `InstanceContext.c` | 字节 | blob | SHA-256 |
|---|---:|---|---|
| 108–110 | 56,619 | `bd2824b31f94cddef9325a9715d1a2eaf453bb3b` | `3421ed6902a0493b862e6f2a187e46d27a6a26025693c1ec5920d07487e9281c` |
| 111 | 59,343 | `2628f28e6f5fc85c1db9539a0599129d1b6f21ee` | `f0ce21059726b3d0f01d1d0c3877b141598ec8958293f5a88df4720273d4b1a6` |

**Windows 对照。** 据主核交叉核对，Windows 26100.9974 的 `FltIsDirectory` 为 @161，RVA `0x172B0`。项目 `fltmgr.spec` 仍为 @171。以下条件和状态均指项目实现。

1. **入口。** 调用方须持有成功打开的 FastFAT 文件对象和存活实例直至返回；仅引用对象不能阻止清理或分离。最高 APC_LEVEL。空输出指针报 `STATUS_INVALID_PARAMETER`；有输出时先置 `FALSE`，再验文件对象和实例。两者非空而 `FsContext` 为空报 `STATUS_INVALID_PARAMETER_1`，早于 IRQL 检查。失败保留 `FALSE`。
2. **打开与绑定。** 须已建句柄、有 CCB，拒绝内部流、带扩展的文件对象及已清理打开。先核已登记 FastFAT 驱动和当前 VPB，释放注册互斥锁与 VPB 自旋锁后读高级头。两配置均在共享 `FilterListLock` 下核实例及父对象、框架、卷设备、当前挂载和清理状态。ON 另验 `DiskPublished`、卷归属、直接附着等条件；OFF 不调用 `FltpCheckDirectoryVolume`。
3. **无需查询。** OFF/ON 均优先看 `Flags2` 分页位 `0x08`：须非卷打开且有节对象指针，无需流支持位。非分页卷须有流支持位 `0x02`、`FO_VOLUME_OPEN`、`FO_NO_INTERMEDIATE_BUFFERING` 和节对象指针。通过绑定检查后两路均成功返回 `FALSE`，不读 `Busy`，不发查询。
4. **普通查询。** OFF 报 `STATUS_NOT_SUPPORTED`。ON 限支持流上下文的同步、不可警报、缓冲打开，须 PASSIVE_LEVEL、特殊 APC 可用且无顶层 IRP。排除可移除介质和相关设备不符；需验证卷、文件对象忙分别报 `STATUS_VERIFY_REQUIRED`、`STATUS_DEVICE_BUSY`。解锁后用 `IoQueryFileInformation` 查 `FileStandardInformation`。非 `NT_SUCCESS` 原样返回；其余须恰为 `STATUS_SUCCESS` 且返回完整结构，否则报 `STATUS_INFO_LENGTH_MISMATCH`。再次检查打开和绑定，仍须走普通查询路径，才写入 `Info.Directory != FALSE`。

**既有宿主实录。** 核 `fm111-host3-d392/Host.py`、其所用 `fm109-host-cdde/Host.py`、`fm111-log-82ab/host` 外录和 `fm111-run-82ab` 清单 33/33。i386、AMD64 各 OFF/ON，MSVC `/TC /std:c11 /W4 /WX /MT /X`，ON 加 `/DFLTMGR_NATIVE_FAT_VOLUME=1`。四次构建、四次运行及外层均退出零；构建仅 stdout 为 `Cases.c` 加 CRLF，运行和外层双流均空。核每对编跑的 EXE 路径、文件摘要、COFF/PE 架构及 `main` 的调用目标。

四份 `Cases.c` 与 `fm111-cases2-1c4a` 原件一致。按第 26–32 行从两架构 111 后像各取 7 文件 21 段，逐段核范围和摘要。拼接结果与四份实际构建输入 `Body.inl` 逐字节一致（560 行，22,425 字节）；其中第 419–504、506–560 行为 `CheckDirectoryOpen`、`FltIsDirectory`。

**断言覆盖。** `Cases.c:958–1015` 每配置矩阵 8,192 次，分页、卷各有 512、128 次成功返回假。OFF 共成功 640 次，无查询；ON 共成功 768 次，查询 128 次，返回真 64 次。ON 另验 287 次回复（含全部 256 种目录字节、异常长度与状态）及 20 次查询期间变更，后者均未发布肯定结果。另覆盖注册与注销、参数、绑定、清理、忙及调用顺序。

**证据边界。** 本次仅静核既有桌面串行摘体编跑。锁、设备、VPB 和查询由桩模拟；未验证真实 MM 发布、内核并发、对象退出保护、设备栈或 IRP 完成。无 111 整树产品编链、内核或客体实测结论。

- `Host.py`（111 入口）：`cd3503a09a126ea29c16873be5162553636f696dd2d54711dd8b381a894951e3`
- `Cases.c`：`c63fe60caf40b28fad7f7bd7c8d091fd2e878798e4956ad230d7d3bc8149db48`
- `Body.inl`：`9ddb0ff457d04bf8907365cb0c31704eae1ce6b04e54b3703480e8b408c12be9`
- `SHA256SUMS`：`c43b263db54d457ea9ac0767bfeb6b4750186f227b5d698a632157391896f3f4`
- `commands.json`：`3df4b94fc7a77a365116ed4d35f8bc253584e4a97da84d2ebe978312c8fb0d66`

`InstanceContext.c` 保留 © 2026 Kundows contributors、MIT 许可全文及历次修改通知。本片新增 Kundows contributors 于 2026-12-22 校验 `FltIsDirectory` 提前返回结果的修改通知。
