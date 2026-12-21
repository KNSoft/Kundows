# 第 072 层独审：legacy 筛选器高度

**通过，准接第 071 层，限 NT 5.2 SP1 开发源码。** `Aggregate.c` 归 Kundows contributors（2026，MIT）；`Dispatch.c` 保留 ReactOS 原作者 Ged Murphy 及 GPL 声明（见 ReactOS COPYING），本层修改由 Kundows contributors 于 2026-12-21 完成。

```text
LegacyGroupAltitude.patch SHA-256  c1071d0dcf1ad927fef1996723e439b5caf119eee5eb22dcc5a72b727e2101bf
071 前树  4fb35654041681223eeffd90cca4bfa3c2cfa1d6
072 后树  9db3ff9a9d61e1e9bc623805fd5bd31c485d1976
```

回执、外录（退出 0、标准错误为空）与六件源码清单一致。以 071 源码及可逆转为 LF 的 `Dispatch.c` 前像，在内存逐块正放、逆放、再放，两个文件共 14 块，字节吻合。按固定索引和第 070 层目标记录重算前后树。以下为源码及 Windows x64 样本规格的静态对照，未编译或实测内核、并发及回调。

- 仅 `FilterAggregateStandardInformation` 的 legacy 行查服务 `Group`。按 `ServiceKeyName` 单段取键，显示名取 `DriverName` 尾段。忽略大小写整串比对，22 项吻合：`hivesys.inf` 的 20 组，加 Virtualization `139998.99`、Imaging `174998.99`。`FSFilter Infrastructure`、未知组、对象路径、读键失败或异常值均为空；行长 `20+N+A` 字节，空高度偏移仍为 `20+N`。
- Windows 样本用 `ControlSet001`、`KEY_READ`、`_wcsicmp`；本层用 `CurrentControlSet`、`KEY_QUERY_VALUE`、`RtlEqualUnicodeString`，拒绝奇长、缺尾零或含内嵌零的 `REG_SZ`。
- 只留命中槽的驱动引用，释放列表锁和游标快互斥锁后查询，写行后归还引用。普通同步查询可恢复到 `PASSIVE_LEVEL`；非被动级、APC 被禁或有顶层 IRP 标记时高度为空。开键至关键包在临界区内，阻止同线程回调递归查键；已有普通临界区也会跳过，包括按需加载时的 `DriverEntry`。
- 复制柄共享文件对象及 CCB。锁内取索引和代次，锁外枚举，代次一致才提交。First 失败复位，Next 短缓冲不推进，成功有行才前进。代次冲突与驱动表扩容各至多尝试四次（含首次），耗尽返回 `STATUS_RETRY`，不回拷旧行。并发变更不保证跨行快照；回调重入同一同步文件对象仍可能在派发前等待文件锁。
