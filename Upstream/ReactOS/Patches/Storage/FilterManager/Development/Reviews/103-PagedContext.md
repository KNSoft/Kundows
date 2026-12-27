# 第 103 层独立静审：分页上下文与常驻索引

**通过，准接 102-InstanceAccess。** 2026-12-22，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `PagedContext.patch` SHA-256：`857bd07e0c230b9de99ff51701718259ba821ce6e44c3614433e28afeecfebb7`
- 102 前树：`25d28e86889c35445bc0ffa7825ca71fd9e6a9f7`
- 103 后树：`3d897b09170c47f8865e812c04a460ec70e6461e`

**本次静核。** 完整树号据主核及独审。与 `fm103-context2-2b42` 原片逐字节一致（三文件 21 块，17,722 字节，+223/−62）。核 `fm96-rlout-197d` 双架构清单及 097–102 封片、树链。仅 097 改过 `InstanceContext.c`、098 改过 `fltmgrint.h`；本片各块零偏移，三文件前后 blob 均吻合。

1. **接口与私名。** 核 WDK 22621/26100、本机 IDA 12616 及 Windows AMD64 `fltMgr.sys`。PE 固定版本 `10.0.26100.9974`，磁盘与 IDA 的 SHA-256 同为 `5afe3647c4903af4f5d49cad57ee89bb136ab8f44d10db81fa95f85600e85dd8`。`FltAllocateContext`、`FltReferenceContext`、`FltReleaseContext`、`FltDeleteContext` 的 RVA 依次为 `0xA0A0/0x163C0/0x3920/0x4C30`，项目沿用 `@96/97/98/186`。样本用 96 字节前缀，私有 `DoReleaseContext`（`0x4780`）收头指针，DISPATCH 末次释放走限流的 Delayed 队列。本片 `DropContextReference` 收载荷地址；沿用私名 `DoFreeContext`（`0x5560`）、`DoFreeContextMemory`（`0x12C60`），均不导出。
2. **分配。** 最高 `APC_LEVEL`。实例、流及原生 FAT 流句柄可用 `PagedPool`，卷只用 `NonPagedPool`。不分配文件、事务或节上下文。普通路径限单一定长注册，允许非精确匹配时小请求按注册大小分配；原生 FAT 被动路径可变长，按请求清零。限 1–65,535 字节，不支持自定义分配回收或附加池标志。两池均拒绝零、`' GIB'` 和带 `PROTECTED_POOL` 的标签。非分页载荷内联；分页载荷另配，失败回收常驻头并归还过滤器引用。
3. **引用与清理。** `DriverEntry` 在开放注册前初始化 256 个常驻桶。索引不持引用，借头靠调用方或锁定的槽保活；锁序为槽锁→单桶。替换或删除只转交或归还槽引用，摘下后不可重挂。桶锁内减至零并摘链，锁外清理。`DISPATCH_LEVEL` 只按地址查头，不读分页载荷；公开释放分页上下文须 ≤ `APC_LEVEL`。内部实例退役可在 `DISPATCH_LEVEL` 归还任一池的末次引用，用头内工作项投 `CriticalWorkQueue`；≤ `APC_LEVEL` 则直接清理。先回调，再释放独立载荷和常驻块，最后归还过滤器 rundown。

**既有桌面实跑。** 核 `fm103-prun-df5b` 的 `commands.json`、`SHA256SUMS` 全部 17 项及 `fm103-plog-c4a7/run` 外录。宿主只套 097、098、103；双架构 `Body.inl` 与补后源码八段拼接一致（32,196 字节）。两份 `Cases.exe` 均静默退出零。**每架构模型断言**：分配调用 51，非分页/分页成功 15/16；过滤器引用取还各 43、拒绝 1；清零 7，清理回调 30（APC 6），同桶重入 1，排队和手动执行各 3。串行桩模拟池、锁、IRQL 和队列，流及流句柄仅测未挂接对象。非真内核，未测并发、真实驻留或文件系统挂接；本层无产品编链或客测结论。

`InstanceContext.c` 保留 © 2026 Kundows contributors 及 MIT 许可全文。ReactOS `Interface.c`（Ged Murphy）、`fltmgrint.h` 沿用 GPL，见 COPYING。三文件均有 Kundows contributors 于 2026-12-22 添加的修改通知。
