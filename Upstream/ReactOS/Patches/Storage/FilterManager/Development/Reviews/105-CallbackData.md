# 第 105 层独立静审：生成回调数据的分配、复用与释放

**通过，准接 104-DisplayError。** 2026-12-22，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `CallbackData.patch` SHA-256：`0423ecd8c0a6f9b5ef01a7e13a4b5c6c48ad429cab81b52d2cdc9bbfacd6669f`
- 104 前树：`3b9bc5037cee406866b86a7d22383686d4477d94`
- 105 后树：`ec50ccd1778ea376edd1173a9a99f319b392e526`

**本次静核。** 完整树号据主核及独研。与 `fm105-generated-2d8a` 原片逐字节一致（三文件五块，7,674 字节，+129/−14）。核 `fm96-rlout-197d` 双架构源码及清单，缺的语言资源据 `fm73-msg-54ad`。内存顺套 097–105，104 块零偏移，全部前后完整 blob 吻合，逆序逐字节复原。

1. **接口与私名。** 核 WDK 22621/26100、本机 IDA 12616。Windows AMD64 `fltMgr.sys` PE 固定版 `10.0.26100.9974`，磁盘与 IDA 的 SHA-256 同为 `5afe3647c4903af4f5d49cad57ee89bb136ab8f44d10db81fa95f85600e85dd8`。`FltAllocateCallbackData`、`FltReuseCallbackData`、`FltFreeCallbackData` 依次为 `@10/231/92`（RVA `0x7680/0x18AF0/0x7720`）；项目 `@209/210/211` 无版本门，最高 IRQL 分别为 APC、APC、DISPATCH。
2. **内存与归还。** 先清输出，非分页池 `'ciMF'` 失败报 `STATUS_INSUFFICIENT_RESOURCES`。私存借用的实例及可空文件对象。项目自有 `ResetGeneratedData` 清零 CBD 和 IOPB，恢复内嵌块指针、`0x10001` 和 KernelMode；复用如样本清空两个公开目标。仅分配方独占归还空闲 CBD。沿用私名 `FltpFreeCallbackDataMdlChain`（样本 `0x9F70`），经 099 解码当前槽，无槽或失败即跳过；对管理器自有链先存 Next，仅解锁 `MDL_PAGES_LOCKED` 节点，逐个释放并清槽，再原址重置或同标签释放整块。样本另有 `0x2000` 跳过释放及可选 IRP 复用分支；本片不接借用、换缓冲或在途链。
3. **查询。** 生成未提交时 `Query` 和线程为空，进程及两种 PID 为空或零，会话报 `STATUS_UNSUCCESSFUL` 且不写输出，同步为假；位数在 AMD64 问 `IoIs32bitProcess(NULL)`，i386 恒真。进程、同步为本片无 IRP 时的定义，样本则转交内核 IRP 查询。CREATE 原件和排空副本仍共享原快照。未开放活动操作表、锁页或同步／异步 I/O 提交。

**既有宿主实录。** 核 `fm105-crun-cc6c` 清单 19 项及 `fm105-clog-a69c/run` 外录，四令及外层退出均为 0。宿主只套 097–101、105；双架构 `Body.inl` 九段与全链补后源码、`Layout.inl` 与 096 头切片逐字节一致。每架构模型断言：尝试 26，分配／释放各 24，复用 44，MDL 释放 66、解锁 36，生成／CREATE 查询各 158／3 组。仅验证内存定义、归还和查询；池、MDL 和内核调用用桩，无系统真实 I/O、产品编链或客测结论。

- `commands.json` SHA-256：`1a1f1f0b859d91beb2152771d5fae08b14203c42ac5896bb39f8485e3dec5697`
- `SHA256SUMS` SHA-256：`91584bd06bcb714947268bbcf7d3a44e18eb9d9526ae4b6d456765f190db63bd`

`CreateOwner.c/.h` 保留 © 2026 Kundows contributors、MIT 标识及 C 文件内许可全文和 Dispatcher 改编说明；ReactOS `fltmgr.spec` 沿用 GPL，见 COPYING。三文件均有 Kundows contributors 于 2026-12-22 添加的修改通知。
