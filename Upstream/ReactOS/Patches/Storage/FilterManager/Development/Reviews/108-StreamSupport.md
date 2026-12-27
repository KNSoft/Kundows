# 第 108 层独立静审：FastFAT 文件、流和流句柄上下文支持查询

**通过，准接 107-ContextSizes。** 2026-12-28，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `StreamSupport.patch` SHA-256：`7c6da99611375a03950eca8822318259e46ea27535d1318b5e6acd8de818f354`
- 107 前树：`00b66f7e048c7081654ec3286255651cb766be87`
- 108 后树：`e88329746b0dc42fe51c11a7db9065fadc18530c`

**静核。** 完整树号据主核。与 `fm108-fsd3-59c8` 原片逐字节一致（14,253 字节，五文件 16 块，+153/−100）。核 `fm102-rlout-b6a9` 双架构源码清单，104 缺的 16 份语言资源取自 `I:\kw96s31\src`。内存顺套 103–108 共 116 块，零偏移，前后 blob 及逐层 30 路径摘要全符，逆套逐字节复原。

**Windows 对照。** 据主核，`FltSupportsFileContexts` 为 @257（RVA `19140`），`FltSupportsStreamContexts`、`FltSupportsStreamHandleContexts` 为 @259/260（同一 RVA `12C30`）。项目依次为 @198/158/162。

1. **可信打开。** 仅限调用方持有至返回的成功 FastFAT 打开，最高 APC_LEVEL。含尚未置 `FO_HANDLE_CREATED` 的成功创建后回调；排除创建前、失败、重解析和关闭。单凭文件对象无法判定创建结果。常规文件、目录和卷须有 CCB；内部卷、目录和 EA 流须置 `FO_STREAM_FILE`、无 CCB 且有节对象指针。拒绝直接设备、已取消打开、命名管道和邮槽。
2. **身份、引用与锁。** `FLTMGR_NATIVE_FAT_VOLUME` 两配置都登记 FastFAT 磁盘控制设备（CDO），持一引用，按同一指针注销，锁外归还。ON 重放另取引用，根打开后复核 CDO。查询先取 `ControlLock` 再取 VPB 自旋锁，核对磁盘或虚拟磁盘的当前 VPB、原设备、已挂载且无移除待定或 RAW 标志；卷设备须区别于 CDO 且同属该驱动。逆序解锁后才读可能分页的头。查询无需附着卷或实例，不分配句柄表。
3. **支持位与 CRUD。** 文件要求版本至少 V1 且 `FileContextSupportPointer` 槽地址非空，不读槽值。固定源码 FastFAT 用 V0，文件查询恒假。流和流句柄同查 `Flags2 & 0x02`，分页文件清此位（`strucsup.c:1513`）。存取仍验实例、卷、已建句柄及流头；流句柄另验发布状态、清理和根打开，OFF 仍报 `STATUS_NOT_SUPPORTED`。

与 `fm108-fsd2-12e4` 后像仅差 `InstanceContext.c:1223` 的 `List = NULL`。`AccessHandleContext` 拒绝路径不读表；`FsRtlRosGetFatHandleList` 先清输出，成功才给表（`filtrctx.c:64,102–114`）。查询未找到时上层按成功空表处理。取回及保留已有项按需加引，删除及替换转交或释放旧引用，建表失败释放新节点；初始化不改语义。

**既有 Host 实录。** 核第四次 `fm108-srun4-f52d` 清单 37 项及 `fm108-slog4-f52d/host` 外录。i386、AMD64 各 OFF/ON，四次构建、四次运行及外层均退出零，运行均无输出。四份 `Cases.c` 与 `fm108-scaps4-f52d` 原件一致；`Prelude.inl` 六段（6,328 字节）、`Body.inl` 二十段（33,938 字节）均与补后源码逐字节一致。

按 `Cases.c:731–744,898–941`，**每配置矩阵** 98,304 组三查询，读头 294,912、版本 98,304、Flags2 196,608、槽地址 92,160 次；文件为真 61,440 次，流和流句柄各 49,152 次。另验 V0 短头、注册与注销、存取限制及引用归还；ON 重放激活一次，根打开期间更换 CDO 未再激活。以上为桌面串行摘体断言，V1 及更高版本由宿主构造，锁、句柄表和 I/O 用桩；无真实并发、实机挂载、产品编链或客测结论。

- `commands.json`：`5d5bb1ef7ade4e940b978d4d2ff7f8ef29840835dca3955d29d2a00f21476084`
- `SHA256SUMS`：`ca81b1d7bfc2a5e4e51947d9ac017283c1bec54c0a8b9289157aa7322af04ae0`

`DiskSource.c`、`InstanceContext.c` 保留 © 2026 Kundows contributors 及 MIT 许可全文，`NativeVolume.c` 保留同一版权及 MIT 标识。ReactOS `Interface.c`（Ged Murphy）、`fltmgrint.h` 沿用 GPL，见 COPYING。五文件均有 Kundows contributors 于 2026-12-22 添加的修改通知。
