# ExLocksR2 — 095 显式 Ex 推锁独审

**通过，限离线源码与 ABI。** 接受 `ExLocksR2.patch` 原件，以下两条互斥。CLI 未获独立准入时只认 (a)；本审不授予 CLI 准入。

## (a) 直接接第 53 层

```text
before_tree: d0722da4d6a00851faff516a13f4b61ca2654031
after_tree: 1c27a88c0d045d1420ed53bf8f0d4c659c425444
patch_sha256: d9f2351e446c789ea3286061f923391f1ae1fbf334b3f40bf6ec77b10efacef7
reverse_tree: d0722da4d6a00851faff516a13f4b61ca2654031
```

## (b) 仅当指定 CLI 原件获准为第 54 层

```text
before_tree: 8207d76d925648172a2386c87d06d19eb8ee81cc
after_tree: bfb830cd44c40d380b8852b1dc3d1896efd529a4
patch_sha256: d9f2351e446c789ea3286061f923391f1ae1fbf334b3f40bf6ec77b10efacef7
reverse_tree: 8207d76d925648172a2386c87d06d19eb8ee81cc
```

从 ReactOS `4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6` 经固定 18 项和 010 聚合重建第 53 层。两路均在私有索引用 `git apply --cached --whitespace=error-all` 逐步预检、实放、逆放、再放，`write-tree` 精确回到各自前像、再现各自后像。`FltmcCommandsR2.patch`（SHA-256 `a72009106961d9804ff1516d0f8b70838184702eafe4934a73df4f2c53933b79`）的 19 个路径与 Ex 四路径无交集。两种顺序同达 (b) 后像，逆序均回第 53 层；两组边的 `--binary --full-index` 差分各自逐字节等于对应原件。

## 095 一致性与边界

- 封签 16/16 通过。原 095 及四件离线参考与 `f93b2a29e2a89f14f0cd3d555b8abfdee80eda2d` 逐字节一致。原 095 在 090 后正逆复放通过；本件仅更新 CMake 一行上下文（`Filter.c` → `InstanceContext.c`）、差分行号和索引。`drivers/filters/fltmgr/{CMakeLists.txt,PushLockEx.c,fltmgr.spec}` 与 `sdk/include/ddk/fltkernel.h` 分别 +1、+72、+4、+31，零删除，新增字节、MIT 署名及 SAL 完全一致。Native 默认 OFF，常规 C 单元 19→20，编译选项不变。
- MSVC 19.52、x86/AMD64，`DBG=1`、`_WIN32_WINNT=0x502`、`NTDDI_VERSION=NTDDI_WS03SP1`。WDK 10.0.26100.0 禁用宏重定向探针与本树头 `/WX` 编译一致：`VOID FLTAPI (PEX_PUSH_LOCK, ULONG)`，`ULONG` 4 字节，最高 `APC_LEVEL`。x86 新 `@8`、旧 `@4`，AMD64 无修饰。两档 COFF 的三个 `REL32` 分别直调 `Object.c` 原单参独占、共享、释放函数；保留临界区配对与 `Exf` 慢路径，无旧调用重定向。
- 两路 FltMgr 和 SDK 子树分别与封存收据的前后像（`7e913e39…` → `9a1ceeee…`）一致。用同树 `spec2def --ms --dbg` 重建双 DEF 和按名导入库，名称、序号、调用符号及 `__imp_` 均与 PE/COFF 收据相符。版本门在 `.spec` 的 `-version=0x600+`，两档头均可见声明。旧 76 名号全保留，含 64–68、`FltGetIrpName` 144、`FltRequestOperationStatusCallback` 145。

| `DLL_EXPORT_VERSION` | 历史 090→095 | 当前两架构 | 名号变化 |
|---|---|---|---|
| `0x600`（Kundows） | 35→38 | 76→79 | 仅 69 `FltAcquirePushLockExclusiveEx`、70 `FltAcquirePushLockSharedEx`、71 `FltReleasePushLockEx`，直接导出 |
| `0x502` | 35→35 | 76→76 | 69–71 仍空，双 DEF 及导入符号集前后相同 |

原 SRW 桌面模型每架构复跑 16 配对 + 16 双线程，覆盖新旧交叉、双读和写互斥；48 次获取/释放与模拟进入/退出配平，最终深度 0，无 FltMgr 导入，日志与封存件一致。

**AutoBoost FIXME 保留。** `0x1` 已弃用，`0x3` 仅为断言掩码。默认 `0` 与显式禁用 `0x2` 均走旧锁，获取线程须以相同模式释放；无持有者跟踪或优先级下限保护，仍可能发生优先级反转。桌面对照不证明内核调度、IRQL/APC 或驱动运行行为。
