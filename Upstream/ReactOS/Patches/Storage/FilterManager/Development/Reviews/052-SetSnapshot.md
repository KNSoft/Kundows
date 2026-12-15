# SetSnapshotR2 独立源码验收

**通过。** 可在 [StatusAbiR2 已审后像](StatusAbi.md) 上直接复用 [SetSnapshotR2 原补丁](../SetSnapshotR2/SetSnapshotR2.patch)。验收范围为 Native 内部 SET Basic / EOF 持表、选层和退订租约。公开活动登记仍拒绝，尚无 SET 客户回调交付。

```text
before_tree: c8df66c1038a7585efa2f3fd1037edf01e40dc99
after_tree: 7e913e39148f279172baf72d8e95a0278f211c4f
patch_sha256: e4d9f265cf1f8bf44a4b590b718ad685e43b90fd2e0cca2d8bac65f789f05c70
```

## 重放与同源证据

- [清单](../SetSnapshotR2/SHA256SUMS) 19/19 相符。原始 `8c5c08c1e12cab51caa953e15b1619ee853507f5` → `a335d0bdd0bfc6fff8bf3d754d32803a2d6b289c`，逆回、再放均精确命中。上方 SHA256 即原补丁摘要。
- C 盘私有对象库及索引，每步先 `git apply --cached --whitespace=error-all --check`，实放、逆放（`-R`）均核 `write-tree`。自原树实放 StatusAbi 至 `c8df…`，再放 SET 至 `7e91…`，逆回 `c8df…`、再放 `7e91…`，逐层撤回 `c8df…`、`8c5c…`。两处 SET 的完整 `--full-index --binary` 差分均逐字节等于原补丁，仅 `drivers/filters/fltmgr/{DiskLifecycle.c,Filter.c,SetSnapshot.h,fltmgrint.h}`；`a335…` 至 `7e91…` 的差分逐字节等于 StatusAbi 原补丁（`Misc.c`、`fltmgr.spec`）。
- 在 `a335…` 复跑 [MSVC 小范围编译及桌面模型](../SetSnapshotR2/Verify.py)（19.52.37029，i386 / AMD64）。[53 段生产者源码](../SetSnapshotR2/evidence/source.json) 逐段复算；[i386](../SetSnapshotR2/evidence/i386/lifecycle.json) / [AMD64](../SetSnapshotR2/evidence/amd64/lifecycle.json) 各 17 个文件的长度、blob、SHA256 对树，临时根归一后编链命令一致，8 份运行日志逐字节相同。Native 默认 OFF，三处旧文件 OFF 投影忽略注释和空行后相同；`DiskLifecycle.obj` 五个 SET 定义仅见于 ON。75 项 DEF 对照只属原交付；叠放后沿用 StatusAbi 的 `@145`。
- 每架构无订阅 15 对结果一致；CREATE 对照 ON 为 pre/lower/post/upper/handback `6/6/5/9/6`，OFF 保留登记拒绝。[SET 模型](../SetSnapshotR2/SetCases.inc) 是单客户被动登记后、首次 Start 前直接调用静态持表器；用协作切换、模拟 IRQL 和 rundown，卷离开前已关 FO，仅余内部租约。分配失败、内核并发和 IRQL 结论取自下列源码与对象核对。

## 合同核对（行号取 `a335…`）

**登记与归还。** `Filter.c:92–127,297–316`：2.03 连 END-only 也拒绝；2.00 NULL / END-only 归空。活动表含 post-only 在分配、配置、卸载接管和发布前返回 `STATUS_NOT_SUPPORTED`。公开路径因此到不了持表分支。

- `Filter.c:147–193,367–446,459–485`：`FltpHoldOperations` 在未发布对象上按单字节主码限长，非分页复制、补 END，校验副本后才提交表和 SET 行；分配失败不留指针，校验失败原地释放，后续失败由 Quit 收回。注销由 `Unload.c:129–179` 唯一摘链者退实例、还上下文、等 Filter rundown 后释放表。
- `DiskLifecycle.c:88–101,121–138,432–517`、`Object.c:41–79`：内部 SET 实例要求已配置、无上下文或单一受支持固定实例上下文、无名称回调。实例先引用 Filter 再引用 Volume，第二步失败退第一步；最后存储引用释放才归还双亲，覆盖独立摘链者与外借实例。

**原请求与同卷。** `ntoskrnl/io/iomgr/iofunc.c:28–137,3257–3395,3511–3605`：原 `NtSetInformationFile` 已查权限、锁同步 FO、捕获非分页 SystemBuffer、入线程队列并记账；仅合格用户态 PASSIVE、精确长度、普通非分页文件 Basic / EOF 经独占边交接。`Interface.c:288–305` 目前仍转 `FltpForwardReadSet(Lower, Irp, NULL)`，无订阅只 skip/down 一次。非 pending 由原调用方升 APC 完成；pending 沿原标记、完成 APC、FO 事件和 FinalStatus，系统缓冲及用户 IOSB 仍归 I/O manager（`irp.c:327–389,521–549,1397–1455,1572–1609`）。同步 FO 的错误不保证回填用户 IOSB。

`DiskLifecycle.c:48–56,313–343,1256–1362`：`FltpSnapshotSet` 共享持有 FilterListLock，先查 Published、`!DiskSawMount`、未离开，核 Frame、Lower、DiskOwner、存储和文件系统 DO；VPB 锁内比对 FO 与当前磁盘同一已挂载 VPB、RealDevice 和 VDO。两遍仅走本卷已发布实例降序链，跳过关闭层及 `SKIP_NON_DASD_IO`，保留 post-only；普通非分页 SET 不因 `SKIP_PAGING_IO` 或读写的 `SKIP_CACHED_IO` 被排除。零层不分配。尺寸或分配失败返回 `STATUS_INSUFFICIENT_RESOURCES`；先借 `DiskCreateOwners` 再逐层借 `SetOwners`，中途失败或末检离开按已借数逆还，返回 `STATUS_FLT_DELETING_OBJECT`，无部分链。

**关门与 Start。** `VolumeDetach.c:108–126,176–202`、`device.c:1399–1420`：先置 Detaching、断物理边并清路由，根回调只等断边。RetireFrame 调用逻辑关闭；`DiskLifecycle.c:1597–1619,1163–1202` 锁内置 Closed，锁外先等发布 `DiskAdmission`，再摘卷、整批摘实例。

每实例 Start 前等查询、`CreateCalls`、`SetCalls`，Start 返回或为空才置 `CreateStartDone`；批内全部 Start 后才等请求。卷退订先等共享绑定 `DiskCreateOwners`，涵盖被别处摘走的层；Complete 前等 `CreateOwners`、`SetOwners`，回调返回才退名称与高度预留和成员引用，卷等自身 rundown 归零才释放。手摘与注销同用这两阶段（`DiskLifecycle.c:168–224,608–718`）。CREATE 选层和执行代码原样，仍先降序、再逆序回卷、上层完成后还租约（`CreateOwner.c:284–475`）。

**DISPATCH 判定：持有快照时支持 `FltpEnterSetCall`、`FltpLeaveSetCall`、`FltpReleaseSet`。** 两架构实编 COFF 中三入口、`VolumeLeaving`、`ReadAcquire` 均在 `.text$mn`。`DiskLifecycle.c:111–116,1212–1251` 先筛实例再取执行租约，复查实例、Filter、卷及边的单向关闭；失门自还，已入门由该层 Start 等退出。所读对象、表、快照和 DO 扩展常驻（`DiskLifecycle.c:432,1062,1328`，`Filter.c:163,312`，`iomgr.c:256–287`、`device.c:1190–1247`）。归还仅逆放实例租约、释放非分页池、最后还绑定；无资源锁或等待。

`ntoskrnl.spec:61,142` 绑定 `ExfAcquire/ReleaseRundownProtection`；`ntoskrnl/ex/rundown.c:34–56,195–238,322–377` 用指针宽 CAS，关门后末次归还递减等待块计数并 `KeSetEvent(..., FALSE)`，等待块在 KernelMode 等待者的常驻栈上（`internal/ke_x.h:782–798`，`ke/eventobj.c:160–211`）。`ExFreePoolWithTag` 对非分页池允许 DISPATCH（`mm/ARM3/expool.c:416–426,2494–2679`）。等待及 RundownCompleted 留在退订侧。

## 后续合流约束

只在原 `SourceMajor == IRP_MJ_SET_INFORMATION` 合格交接、首回调前 PASSIVE 取一次快照；仅 `STATUS_NOT_FOUND` 沿用空链。请求方持 IRP、FO、CBD 和欠付，续办不重选。post-only 正向过门才记欠付；每次正常调用成功入门后，返回即 Leave，不跨 pend。已欠未调且失门的 post 留快照，由独立 PASSIVE 续办等 `FltpWaitSetStart` 后给一次 draining 副本；Start 内归还不得等自身，已调 retained post 不重调。最后使用者退出后只 Release 一次。公开 SET 仍需独立验收整表准入、回调结果和请求完成链；持表成功不能作为开放依据。
