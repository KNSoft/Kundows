# InstanceOrderR2 — 第 57 层独审

**通过，可在下列前像直接放行 `InstanceOrderR2.patch` 原件。** 仅审 `drivers/filters/fltmgr/` 下的 `DiskLifecycle.c` 和 `fltmgr.spec`；54–56 层各自准入。

```text
before_tree:  db2aefe7632da808f5769a2ef20f1bfaa24ea4ba
after_tree:   f04cc2940012d7ed872d17879774e6bae46dcffd
patch_sha256: f7f98a9066ac9084476c023c2192eb4abded6ddcbfdb68087e0670aa1338f7f6
reverse_tree: db2aefe7632da808f5769a2ef20f1bfaa24ea4ba
```

从 ReactOS `4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6` 经固定 18 项和 010 聚合恢复第 53 层 `d0722da4d6a00851faff516a13f4b61ca2654031`。原交件封签 13/13；单独实放到 `a7df04ca1866561387581678cb011820cc383edb`，full-index 差分逐字节等于原件。回到 53，核 SHA-256 后依序实放 FltmcCommandsR2、ExLocksR2、StreamHandleJoinR2，得到上列前像。对两种前像均在私有索引正放、逆回、再放本件，每步先 `git apply --cached --whitespace=error-all --check`，完整树精确复现。组合差分仅两对 blob ID 和起行变化：C 三段偏移 +11/+14/+14，spec +4；上下文、增删和模式全同，无需新差分。

## 契约与寿命（行号取第 57 层）

- Learn [FltGetTopInstance](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltgettopinstance) / [FltGetBottomInstance](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltgetbottominstance) / [FltGetUpperInstance](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltgetupperinstance) / [FltGetLowerInstance](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltgetlowerinstance)：Top 输出参数说明误写 bottom，按摘要与 Remarks 取最高。`DiskLifecycle.c:324–354,865–937` 卷发布链按有效高度降序，头的 Flink/Blink 取最高/最低，成员的 Blink/Flink 取紧邻上/下。四项 `NTSTATUS FLTAPI`，最高 `APC_LEVEL`；空卷、越界、仅 Setup 预约无行均为 `STATUS_NO_MORE_ENTRIES`（警告，非成功）。本线必需参数空返 `STATUS_INVALID_PARAMETER`，离卷、当前实例或相关 Filter 正在退订返 `STATUS_FLT_DELETING_OBJECT`；失败清空有效输出槽。
- 写方持独占 `FilterListLock`，发布才清 INITING，先标 DRAINING 再摘链。读方在同锁共享下先判状态再读链，锁内 `FltObjectReference` 成功才交付，所有锁内出口统一释放资源并退出临界区。每次成功须配一次 `FltObjectDereference`。`Object.c:41–79`、`DiskLifecycle.c:126–145,449–460`：实例 `PointerCount` 保住本代存储及双亲 rundown，末放才归还；不占回调 rundown，允许 detach 完成。同名重建不使旧引用重新入链。
- [FltCompareInstanceAltitudes](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltcompareinstancealtitudes) 返回有符号 `LONG`，第一项低/等/高对应负/零/正；跨卷可等，栈关系只在同卷成立。最高 `DISPATCH_LEVEL` 据 Learn；WDK 10.0.28000.0 `fltKernel.h:4215–4252` 与树头原型相符，比较声明未单列 IRQL。`Filter.c:210–235,553–586` 配置串在分页池；`DiskLifecycle.c:241–288,414–425,442–508,855–861` 在 Setup 前将默认有效数字复制到非分页实例尾，override 视图指向自有副本。按去前零的整数长度、数字及去尾零的小数逐位比较；无小数或全零时零长段不拷贝、不解引用。比较只读实例，无锁、无分配；同客户不同高度按实际挂载值排序，信息查询保留原拼写。

## 离线验证

MSVC 19.52，i386/AMD64：组合前后 `DiskLifecycle.c` Native OFF/ON 的 COFF 外部引用集相同，新增五定义及比较辅助函数均在 `.text$mn`。同树 `spec2def` DBG/非 DBG 只尾加上述顺序 @172–176；`0x600` **79→84**，`0x502` **76→81**，旧名号及空洞（含 167）保留。WDK/树头 `/WX` 探针对应 x86 `@8`、AMD64 无修饰；前像库恰缺五项，后像与 WDK 10.0.22621.0 库均按名链通。

两后像 × 双架构 × OFF/ON 同源桌面日志与封存件逐字节相同：每轮 128 次共享查询、111 次模拟 DISPATCH 比较，含两卷 5/2 行、长小数、同卷等高冲突、持邻居跨摘链重建和退卷等待点归还，池、设备引用、锁归零。组合 ON 补投同树 `nativefathandle.h`，仅宿主链接另供调用即失败的 `FsRtlRosGetFatHandleList` 桩，最终 map 未保留。AMD64 ON 另验 `000.000`、`0010`、`000.5000`、override `1.` / `.5`、改写调用方缓冲及 Filter 已标 DRAINING 但实例尚未摘链的窗口，通过。

PE 直接导出 76→81、同配置 IAT 不变仅据第 53 层单放收据。组合树未重链完整驱动；桌面模拟设备、IRQL 和同步，未验真实内核并发、装载或整机运行。
