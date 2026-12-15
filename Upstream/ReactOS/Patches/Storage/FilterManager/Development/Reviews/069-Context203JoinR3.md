# Context203R3 · 正式第 69 层独审

**限开发源码通过。** 第 68 层组合另审获准后，可直接接 `Context203R3.patch` 原字节。入线用下列正式树号；原交 `layer-fields.json` 只描述直接接 66 的验证线。准入限 i386 / AMD64、Native FAT ON 的普通被动 2.03 上下文，不新增 DDI。

```text
正式 68 → 69
before_tree   874e481fb2de8b34fcc01915b8a539803fbc37ee
after_tree    01e721a14af16d212411770b39219900934e618f
inverse_tree  874e481fb2de8b34fcc01915b8a539803fbc37ee
repeat_tree   01e721a14af16d212411770b39219900934e618f
patch_sha256  f922c4316f520b89fc618479e5958cb71bc83217cea89e63d5939018a216e71c

原交 66 → Context203R3
before_tree   7d86d0b036730200c1471aea13d73f094cd9f913
after_tree    e08c8f3b09e68e2bb9579048c3e3db6ca010044d
inverse_tree  7d86d0b036730200c1471aea13d73f094cd9f913
repeat_tree   e08c8f3b09e68e2bb9579048c3e3db6ca010044d
patch_sha256  f922c4316f520b89fc618479e5958cb71bc83217cea89e63d5939018a216e71c
```

## 全树实放

私有对象库从 ReactOS `4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6` 完整目录重建 29,542 项索引，实取 blob 逐一验号，其余保留模式和对象号。`write-tree --missing-ok` 核回 `4235676edbfe14f665fbb72c5ad712d55e123d9f`。封包 Series 前 18 项逐树实放，接 010 聚合至 65。

| 层 | 核同输入 · SHA-256 | 实得完整树 |
|---|---|---|
| 65 | IntegratedToolingR3 清单 127/127 `ad3fa28ac80f65c034111ad7cc07ee99cbf84ea9c7da999ba6b4e2403600ea2c` | `2dc71eea5ce7003e6d80b32ddb0c19d6555733bc` |
| 66 | DeleteContextJoinR3 `47be986deea7b40a371703389e315a347ebbe77e44b9634b03b1ca31f1081ead` | `7d86d0b036730200c1471aea13d73f094cd9f913` |
| 67 | FltmcUnicodeR2 `d6c1319843763f671f87ced8ae90d5248718206279a35013ee5c9897cbb88862` | `1a3276d2805d7e495bf7fbd17b7acac8945aa91d` |
| 68 | FltmcResultJoinR3 `8658e84ea59a7280e08834b16f4a9a6a76039fa4ab9f5f2889d8f8c1ab7e1a4a` | `874e481fb2de8b34fcc01915b8a539803fbc37ee` |

核同 `FltmcUnicodeJoinR3.md` `23491f75aea1d979d60d0c35891d31d8a410d73edc5d38117c3449596f5a8b4d`、本件清单 8/8 `232d1322283c36d99ece221835c35650a140045a3e052e8978e6f13d149783ff`、`evidence.json` `0811362cb5585dd4da3ab708e34948bb20092d1c9d95fd1a2b5fea4a50751238`。

Git 2.50.1.windows.1，66 起 `apply --index --whitespace=error-all`，每步先 `--check`。正式线正放、`-R`、再放、再退，逆退 68、67 后直接接本件，正逆再放再补 67、68，仍得正式 69。逐次核全树、实文件、`diff-tree -r --check` 和正向 `--binary --full-index --no-renames` 原字节。两线前像间与后像间的差分逐字节相同，仅 `base/applications/fltmc/fltmc.cpp` +177/−36。

本件 12,449 B、14 块零偏移，均为 `drivers/filters/fltmgr/` 下 100644 文件：`Context.c` +44/−7、`Filter.c` +34/−7、`InstanceContext.c` +32/−13、`fltmgrint.h` +20/−0，合计 +130/−27。两线该目录树均为 `da04f3e6b7c101cd5dd6598037360ae576826620` → `f7c86ad6ed7b9cc733c6f9ae4f43766cd1a45709`。

## 准入与生命周期

- `Filter.c:72–160,314–339`：先置输出 NULL。小于 2.00 前缀报 `STATUS_INVALID_PARAMETER`，其余版本与全长不匹配报 `STATUS_NOT_SUPPORTED`。2.03 只收 Flags 0 或 1（禁止服务停止）；操作表必须 NULL，三名称及事务、扩展规范化、节通知全空，外层通过才看行。两版均在分配、读配置、接管卸载和发布前拒绝活动表；只有 2.00 接受仅含 END 的操作表。内部 SET 路径未打开。
- `Context.c:28–99`、`InstanceContext.c:81–135`：调用方须提供可读、以 `0xffff` 终止的原生数组。ON 的 2.03 空表归 NULL；卷、实例、流、流句柄各至多一行，任意序。END 只看类型，四行后仍须能读第五项类型，非 END 直接拒绝。对栈副本逐行验证：零型、多位、超 WS03 集（含 Section）、Reserved1 非空、无 Allocate 且 tag 为零 → `STATUS_FLT_INVALID_CONTEXT_REGISTRATION`；文件、事务、重复型、自定分配或释放、未知标志、非法尺寸 → `STATUS_NOT_SUPPORTED`。比 Windows 的零尺寸、多档及自管分配范围窄。
- `fltmgrint.h:42–55,115–119`、`Filter.c:399–475,482–505`：2.03 整表通过后才分配 filter。非空表按计数把已验行复制到非分页描述链，槽 0/1/3/4 指向链内，保存类型掩码；无原表或栈指针逃逸。失败回收，注销先退实例、还已摘卷槽，等 filter rundown 后才释放描述。2.00 在 ON 下新字段为零，仍按 END 扫描，保留登记结构检查和 Start / 分配能力检查两个阶段。
- `InstanceContext.c:141–292,1263–1328`：只收 `NonPagedPool` 实值 0。请求 1–65535 B；定长同范围，默认精确，`NO_EXACT_SIZE_MATCH=1` 允许较小请求，仍配登记量；变长仅 `(SIZE_T)-1`，按请求配，忽略该位。Win8 与 Win11 同为 2.03，统一在返回前清零变长载荷；定长与 2.00 无此保证。Set 成功另持槽引用，成败均须还分配引用；Get 及非空旧值各还一次，按对象删只放实摘的关联。最后一放在 DISPATCH 时排队，否则直接销毁：可选 cleanup → 释放池块 → 还 filter 引用。

## 同源实测与独立加测

正式后像 278 个 blob、5,267,390 B 与原交投影逐项相同，路径摘要 `df6ce999ee2ceb8dfa55d03d74fa62cc56419eb6f8f100bd3e0d6f86c84c9852`。核同 5 份完整源码、23 段原文及夹具。MSVC 19.52.37029 双架构 × OFF/ON 各实编 `Context`、`Filter`、`InstanceContext`、`DiskLifecycle`、`Misc`、`filtrctx`、`file`，共 28 个 `/RTC1` 对象；`FltpCaptureDiskContexts`、`FltpAcceptDiskContext` 仅 ON 定义、引用配对。

客户分别以同树 WS03 SP1 和 WDK 10.0.28000.0 的 WS03 SP1、Win8、Win11 BR 实编，隔离包含路径，核 12 个 DDI、8 个回调的 COFF 符号；链接图确认 DDI 来自宿主，生命周期与清理回调来自客户。桌面程序仅导入 kernel32、ntdll，**16/16** 输出命中收据。以 68 重编宿主对跑 OFF 全部四头、ON 两种 2.00 头，**12/12** 输出相同。

| 每个客户进程 | 2.00 | 2.03 |
|---|---:|---:|
| 前置拒绝 OFF | 510 | 553 |
| 前置拒绝 ON，i386 / AMD64 | 510 / 510 | 569 / 570 |
| ON 清零 / 保留池填充 `0xa5`（逐字节含尾外哨兵） | 0 / 1984 | 1188 / 796 |
| ON 矩阵分配数 = 唯一清理数，实例/卷/流/句柄 | 496/496/495/496 | 496/496/495/496 |

含 255 个非 END 操作值各 pre-only / post-only、AMD64 假变长 `0x00000000ffffffff`、80 种非空组合、24 种全排列。ON 110 次 Setup（含一次谢绝）、109 对拆除，覆盖重挂、卷先退和延迟归还。NullFilter 形状（无表、Unload + Query）两版登记均成功，ON 启动成功，默认 OFF 无源拒启。OFF 拒绝任何 2.03 非 NULL 上下文表（含仅 END）；2.00 单一定长实例、卷、流仍可分配，混合、变长、句柄拒绝。

另用双架构 Win11 头加测，仅改桌面夹具：68 ON 拒绝的四行表与仅 END 表在 69 获准；END 的 Flags、Reserved1 非零也可终止，第五个非 END 在结构检查前拒绝。每架构 108 轮在首次分配 filter 时清掉原表全部行及 END，永久链逐行字节、计数、掩码、槽指针均正确。实编 `POOL_NX_OPTIN_AUTO=1`，传入 512 被拒；filter、描述链、配置字符串分配失败及重复登记均回滚。104 轮双表借还（含交叠，40 轮四槽全中），逐对象连删两次后借用仍在，分表归还后再还空表；扩展矩阵分配与清理各 `574/574/573/574`，池和资源归零。

## ABI 与客体边界

- 核同 `Context203Contract.md` `499a29dbd99412536d9736828f1468dc547572d7fe65646fdea1c5821432d189`。实编断言：登记头 i386/AMD64 从 48/88 到 60/112 B，尾增三指针；行宽 28/56 B，关联对象与普通六槽表均 24/48 B。`FLT_ALL_CONTEXTS` 由 `0x3f` 到 `0x7f`，第七槽仅 EX 有。
- 核同 `Contexts.md` `748e002237d3e415554081eb63f7e19d89559f74618d204313dacecdd5bed595` 的 IDA MCP 记录。AMD64 `fltMgr.sys` 10.0.26100.9974，RVA `E140` 取低六位逐项借用，`4C30` 删除关联，同指针 `48C5D` Delete 后 `48C65` 再 Release。`4280` 逐项先还再清；本树 `Context.c:108–163` 先清全表再放四槽，文件、事务为空。归还责任一致，重入可见时序不同。
- MSVC + WDK 10.0.22621.0 私有重链 AMD64 同源 `ContextPairR3.sys`，两版逐字节复现：2.00 `1aebad0793b4ad065788ffb3480968cf06d9c088795d611c0edd5dd30939d028`，Pair203R3 `b6196aa80b1f61b5d5c6b79bce7b79c46537739aab9204f4eb882247270ef6d2`。后者 Native 6.02，RVA `21A0` 为 112 B、`0203`、Flags 0、五个生命周期回调，操作、名称和尾槽全空；`20E0` 为实例 8 B、卷变长（请求 21 B）、END，共用 cleanup。两版表与 IAT 相同，按名导入 FltMgr 14、NT 5 均命中正式树 5.02 DEF。

配套客户只接受手动 FAT 挂接，按掩码 3 借还。桌面 WDK 客户用自动 Setup，在 Setup、Query、拆除始末四次取还实例与卷；手摘先清实例，卷连删两次后再 Release 才清理。实际关联仍需同树同开关的 FastFAT 卷源、有效实例配置及已发布卷；流和流句柄另需合格的同卷打开，生命周期回调本身没有文件对象。以上只证源码、静态 ABI 和桌面顺序交错；未运行 SYS 或客体，不据此认定装载、真实并发或客体回执通过。
