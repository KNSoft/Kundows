# MultiContextsR2 独立验收

**通过。第 60 层可直接采用 `MultiContextsR2.patch` 原件。** 入线用下列正式树号。Native ON 下，同一被动 2.00 客户可同时使用实例、卷、流、流句柄四型，每型一条，定长或变长。无新增公开接口。

```text
SHA256SUMS_sha256  3e2d779b869797761a581d774ee9c49c30b4946a5fa4ede9330c0f059665c436
patch_sha256       34283b746851646e5520429abe736bdf44e138e9c5bcb3fd4afe29a160681bee

正式第 60 层
before_tree   a9771402d68c3ec3cb10eff3c4c5ef7cb35186a4
after_tree    75c8845e0ae4dcc963eacdb610c8bc52055d9c20
inverse_tree  a9771402d68c3ec3cb10eff3c4c5ef7cb35186a4

原交付（单接 StreamHandleJoinR2）
before_tree   baf0857d2e0556aaa08c09d113713ef937960521
after_tree    bd98c9c4b67a33e350c2f11518e94d7482859c89
inverse_tree  baf0857d2e0556aaa08c09d113713ef937960521
```

**重放与锚点：通过。** 清单 11/11 相符。从 pin 按 IntegratedBootR2 锁表恢复至 53，依次实放 FltmcCommandsR2、ExLocksR2、StreamHandleJoinR2、InstanceOrderR2、RelatedContextsR2、FltmcParityR2。两前像均用私有索引 `git apply --cached --whitespace=error-all`，正放、`-R` 逆放、再放、再退均先 `--check`，逐次 `write-tree` 精确命中，`diff --check` 通过。

原交付 full-index 差分与原件 9,747 字节全同。正式线三文件 9 个补丁块均**零偏移**（+62/−42），按原行号独立重建亦相同。仅重生成差分第 2 行 `DiskLifecycle.c` 的 blob 号不同；InstanceOrder 的编辑在两处锚点之后。`InstanceContext.c`、`fltmgrint.h` 前后 blob 均与原交付一致。

## 逐项准入

- **登记与拒绝：通过。** `Context.c:29–63` 复制 END 终止表，按类型位建索引。无效位、非单一位、非空 Reserved1、无分配回调且 tag 为零在登记时拒绝。`FltpDiskContextTypes` 对普通被动表整表判定，顺序不限；同型重复（含不同尺寸）、自定义分配或释放、未知标志、文件或事务、零或超限定长可通过结构登记，但 Start 和已登记支持型的分配均返回 `STATUS_NOT_SUPPORTED`。空表沿用原路径。
- **尺寸与分配：通过。** 对照 WDK 10.0.28000.0 `fltKernel.h:1504–1597`、Learn [登记](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/ns-fltkernel-_flt_context_registration)与[分配](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltallocatecontext)。本树限 `NonPagedPool`，卷/实例/流/流句柄分别从槽 0/1/3/4 取大小、tag、cleanup。请求 1–65535 B；零报 `STATUS_INVALID_PARAMETER`，超限报 `STATUS_INVALID_BUFFER_SIZE`。定长默认精确，`NO_EXACT_SIZE_MATCH` 允许较小请求，仍配登记大小；`FLT_VARIABLE_SIZED_CONTEXTS` 忽略该标志，按请求量分配，哨兵不参与加法。缺槽或尺寸不合报 `STATUS_FLT_CONTEXT_ALLOCATION_NOT_FOUND`；失败清空有效输出并退还已取引用。
- **旧门禁：通过。** 默认 OFF 仅保留固定单型；无生命周期回调的实例、卷客户可启动，流可分配但无来源不能启动，组合、变长、流句柄均拒绝。ON 扩展限无名称回调、NULL 或仅 END 操作表；流与流句柄仍需合格 FastFAT 打开。`DiskLifecycle.c:93–96` 内部 SET 先返回，原 `IsFixedRegistration`、`FltpSupportsDiskInstanceContexts` 字节不变，仅空表或单一定长实例满足其上下文条件。公开活动表及 2.03 带上下文或操作表仍在分配前拒绝。
- **清理与退订：通过。** 每份分配独持 Filter rundown 至回调和释放完成。110 次 Setup，1 次谢绝后释放实例槽，109 次成对退订。手摘后实例槽保留至最后存储引用，卷槽按 Filter + Volume 独立存续。退订按槽 3、4 分别退流与流句柄，再按原序等待及通知 Start/Complete。FO、文件系统两路延迟归还与四份外借引用均结清后才释放登记副本、完成注销。

## 同源复核

原件 31 项源码绑定相符，单型流句柄、被动退订及 SET 快照收据与前序一致。MSVC 19.52.37029 在正式后像复核 x86 / AMD64、OFF / ON 的 `Context`、`InstanceContext`、`DiskLifecycle`。WDK 与同树头 17 项符号一致，同树和 WDK 10.0.22621.0 导入库均按名链接。DBG/retail DEF 前后字节相同：原线 76 项，正式线 86 项，含批量 @177/178。

两架构各三组客户映射和输出均与收据相符。ON 通过 80 种非空组合、24 种全型排列、10 张不支持表、分配回滚、KEEP/REPLACE/DELETE、同流异开、重挂及卷先退。原交付批量仅为测试追加；正式线直接取同树 `Context.c`，两批重叠 Get 后删槽、分批 Release 并再放空表：8 次单中、96 次多中（40 次全中）。每型分配等于清理，按实例/卷/流/流句柄，普通 ON 为 496/496/495/496，批量为 574/574/573/574，OFF 为 1/1/1/0；池块、资源归零。

AMD64 另核无 FO 的 Setup 同取卷与实例、先装句柄再装流，四槽同时存活时遍历 64 个掩码，128 次命中，32 次先单还清槽再整表归还，四型各清理一次。结论限同树配套、离线编链与顺序模型；未验证真实 I/O 或内核并发。
