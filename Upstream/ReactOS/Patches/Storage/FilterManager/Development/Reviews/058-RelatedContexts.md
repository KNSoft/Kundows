# RelatedContextsR2 独立验收

**通过。** 所列前像获准后，`RelatedContextsR2.patch` 原件可直接用于第 58 层；略过 InstanceOrderR2 时可直接用于第 57 层。两层交换顺序，最终树相同。

## 三组实放

从 pin 按 IntegratedBootR2 锁表逐层恢复至 53。核摘要后依次实放 FltmcCommandsR2、ExLocksR2（55：`bfb830cd44c40d380b8852b1dc3d1896efd529a4`）、StreamHandleJoinR2、InstanceOrderR2。以下三组共用同一原件：

```text
patch_sha256  952d71ddeadc39f8e07c06c6317d5d9d11ca7adc0d674670b12e3dee43bb5366

第 58 层
before_tree   f04cc2940012d7ed872d17879774e6bae46dcffd
after_tree    0b4bedee1f168da8a6116be2b53119f5265d79f7
inverse_tree  f04cc2940012d7ed872d17879774e6bae46dcffd

略过 InstanceOrderR2
before_tree   db2aefe7632da808f5769a2ef20f1bfaa24ea4ba
after_tree    b5cbbc30b81accf7a1d2ce4685de8e79697f6dca
inverse_tree  db2aefe7632da808f5769a2ef20f1bfaa24ea4ba

原交付（接第 53 层）
before_tree   d0722da4d6a00851faff516a13f4b61ca2654031
after_tree    a7c135d64ff41f21ef105c2ef21d2082bcbd32d5
inverse_tree  d0722da4d6a00851faff516a13f4b61ca2654031
```

私有索引 `git apply --cached --whitespace=error-all`，正放、`-R` 逆放、再放、再退均先 `--check`，逐次 `write-tree` 精确复现，`diff --check` 通过。仅 `Context.c` 尾增 63 行、`fltmgr.spec` 在 @152 后增 2 行。原交付 full-index 差分与原件 3,332 字节全同；两条合流线重生成时仅补丁第 73、76 行的 spec blob 号和起行（ExLocks 使 61 → 65）不同，无内容冲突。

## 逐项准入

- **字段：通过。** WDK 10.0.28000.0 `fltKernel.h:1365–1442,3815–3829` 与同树头一致。WS03 SP1 下 `FLT_CONTEXT_TYPE` 为 USHORT，`FLT_ALL_CONTEXTS=0x003f`。[六槽](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/ns-fltkernel-_flt_related_contexts)按位 0–5 排列：卷、实例、文件、流、流句柄、事务；偏移为位号乘指针宽，x86 / AMD64 共 24 / 48 B。文件、事务保留为空。
- **查询与借还：通过。** [FltGetContexts](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltgetcontexts) 只读关联，先清六槽。卷需 Filter + Volume，实例需 Instance，流与流句柄需 Instance + FileObject。按位独查，不保证原子快照；未选、缺关联或失败留 NULL，互不覆盖。零掩码全空，忽略高位。输出区必需，NULL 早退仅为防御。每个命中转交单项 Get 锁内取得的一份引用；逐项 `FltReleaseContext` 后须清槽，或整表归还。
- **归还与 IRQL：通过。** 两个 `VOID FLTAPI` 的头文件上限均为 APC_LEVEL。[FltReleaseContexts](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltreleasecontexts) 虽标 `_In_`，表须可写；先复制到栈、清空原表，再逐一归还四个有效槽中的非空引用，空表可再放。Learn 允许全非分页且表驻留时在 DISPATCH_LEVEL 归还；有分页项限 APC_LEVEL。归还路径驻留，最后一放在 APC 及以下同步清理，在 DISPATCH 用内嵌工作项延后清理。
- **导出与 ABI：通过。** 双架构 DBG/retail DEF 原交付 76→78、第 58 层 84→86、略过时 79→81。仅增本树 `FltGetContexts @177`、`FltReleaseContexts @178`，旧项逐字节保留，@167 仍空。x86 修饰为 `_FltGetContexts@12`、`_FltReleaseContexts@4`，AMD64 无修饰。原交付及第 58 层 WDK 探针对前像库恰缺两名，对后像库、WDK 10.0.22621.0 库均只按名导入这两项。
- **同源收据：通过。** 清单 8/8，MSVC 19.52.37029 双架构复现 `evidence.json`。原后像命中卷、实例、流，流句柄仅有异树旁证。第 58 层重取同树源码，OFF/ON 两入口 `.text$mn` 代码、四个 Get 与四处单项归还重定位均吻合。桌面夹具按合流后像启用流句柄，核实包含路径及链接映射。
- **四型生命周期：通过。** 第 58 层 WDK / 同树头客户分别跑四型。ON 每型 64 掩码、无 FO 的 Setup/QueryTeardown/TeardownComplete、同流异开（流共享、句柄隔离）、双借后删槽、持引用跨 detach 和退卷均通过；每型分配/清理 3/3、工作项 1、池块及资源归零。默认 OFF 无卷源，四个生命周期客户启动均返回 `STATUS_NOT_SUPPORTED`，无关联查询全空。

**范围：** 被动 2.00，每过滤器一个定长 `NonPagedPool` 类型；流与流句柄限支持的 FastFAT 打开，ON 需同树同开关的内核、导入库、私有头与 FltMgr。未准入多型同时登记或活动操作表。带 FO 关联和 IRQL 为桌面模拟，结论限源码、编链与顺序回归。
