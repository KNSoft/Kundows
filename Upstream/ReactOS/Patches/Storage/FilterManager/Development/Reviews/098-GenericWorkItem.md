# 第 098 层独立静审：通用工作项

**通过，准接 097-NativeFileSupport。** 2026-12-22，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `GenericWorkItem.patch` SHA-256：`eeca4a777f44b34b0e375e486f529bb8456db3f16ab8ad034929338ad3d2ace3`
- 097 前树：`244a5a68a382bea81a7a6d4ddbdb91b7dae9293e`
- 098 后树：`fb427eb26e6c1a56268b0115efeac90d400598bd`

**本次静核。** 树号据主核。与 `fm98-generic2-38d2` 原片逐字节一致（六文件十四块，14,878 字节，+259/−3）。核 `fm96-rlout-197d` 清单，双架构内存顺套 `fm96-nativefile-6493/NativeFileSupport.patch` 及本片，零偏移，前后 blob 吻合，逐层逆套字节复原。

1. **接口。** 核 WDK 22621/26100 及本机 Windows x64 `fltMgr.sys`（IDA 反汇编、反编译）。实际样本版本为 `10.0.26100.9974`（PE 固定版本与 UTF-16 版本一致），IDA 与磁盘文件的 SHA-256 均为 `5afe3647c4903af4f5d49cad57ee89bb136ab8f44d10db81fa95f85600e85dd8`。`FltAllocateGenericWorkItem`、`FltFreeGenericWorkItem`、`FltQueueGenericWorkItem` 的 RVA 依次为 `0x19100`、`0x18D90`、`0x1D3B0`。最高 `DISPATCH_LEVEL`，项目 `@199–201` 无版本门，Native OFF/ON 共用。静算取址表 `0x502` 95→98、`0x600` 105→108。`FltpProcessGenericWorkItem` 沿用样本私名（`0x64670`），与本树专队列辅助函数均不导出。
2. **寿命。** 调用方管理非分页工作项。仅收有效过滤器或实例，卷报 `STATUS_INVALID_PARAMETER_2`。过滤器用基础 rundown，实例在 Setup 前另开 `GenericWorkItems`，独立于查询和 CREATE/SET。单有 `DRAINING` 仍可投递；rundown 已关则撤销占用，报 `STATUS_FLT_DELETING_OBJECT`。`PASSIVE_LEVEL` 回调前保存参数、清占用，允许释放或跨对象复投；返回后只释放本次保护。Windows TeardownComplete（`0x70A4F`）先于对象等待（`0x70A92`）。本树 Setup 失败或 Complete 后，所有者持实例和双亲，在列表锁外关闭投递、等清再放引用。回调不可自等待，如同步分离自身实例或注销所属过滤器。
3. **队列。** Windows 直传 `QueueType` 给 `ExQueueWorkItem`；本树 Critical、HyperCritical 同路。为避开系统 Delayed 上的 `DiskWorker`、`RetireFrame` 和卸载等待，Delayed 用独立 `KQUEUE`、固定两条系统线程（基准增量 +4）。两线程都等同队后续工作会死锁。不传递提交者 I/O 优先级和 ActivityId。仅注册开放前回滚：按已建线程数投齐停止项，逐一等退出、关句柄，再 `KeRundownQueue` 并释放。

**既有宿主。** 核 `fm98-gdrun-af12`、`fm98-gcrun-980b` 清单、命令、用例及 `fm98-gdlog-877e/run`、`fm98-gclog-d045/run` 外录，退出码均为零。四份 `Body.inl` 与原片 118–336 行去首 `+` 字节一致（8,265 字节，SHA-256 `02b27f0e6ea0e21516d624d50a8abe2ebac3646d4785300222f6f205f768a450`）。每架构单栈两轮四种回滚、12 组二次提交（含同址复用），全程 33 次取还配平。Win32 并发各 `callers=3 workers=2 callbacks=4 denied=8 joins=5 live=0`；复投项已释放时旧保护仍在。队列及 rundown 为桩，未作 Windows 动态对照；本层产品未编译、链接或客测。

`GenericWorkItem.c`、`DiskLifecycle.c` © 2026 Kundows contributors，MIT。ReactOS `Filter.c`（Ged Murphy）、`CMakeLists.txt`、`fltmgr.spec`、`fltmgrint.h` 沿用 GPL，见 COPYING。五个既有文件均有 Kundows contributors 于 2026-12-22 添加的修改通知。
