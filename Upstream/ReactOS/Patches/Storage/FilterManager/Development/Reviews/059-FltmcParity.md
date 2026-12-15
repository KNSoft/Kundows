# FltmcParityR2 — 系统 fltmc 后缀独审

**通过。** 四条候选线均可在对应前像获准后采用 `FltmcParityR2.patch` 原件。仅改 `base/applications/fltmc/fltmc.cpp`（+43/−26）。结论限离线源码和模拟调用。

从 ReactOS `4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6` 按前 18 项及 010 聚合恢复第 53 层 `d0722da4d6a00851faff516a13f4b61ca2654031`，依次加 FltmcCommandsR2、ExLocksR2（`bfb830cd44c40d380b8852b1dc3d1896efd529a4`）、StreamHandleJoinR2。以下列出第 56 层后、接入本件前的选件。

```text
第 59 层：InstanceOrderR2 → RelatedContextsR2
before_tree   0b4bedee1f168da8a6116be2b53119f5265d79f7
after_tree    a9771402d68c3ec3cb10eff3c4c5ef7cb35186a4
patch_sha256  fdd33a8b68434e882be85d75f94c88c21c4aa9aba2334334ee809c2707361b96
inverse_tree  0b4bedee1f168da8a6116be2b53119f5265d79f7

第 58 层：仅 InstanceOrderR2
before_tree   f04cc2940012d7ed872d17879774e6bae46dcffd
after_tree    1d65c5a701d7883ea26ed8f0c3edb11643a9763a
patch_sha256  fdd33a8b68434e882be85d75f94c88c21c4aa9aba2334334ee809c2707361b96
inverse_tree  f04cc2940012d7ed872d17879774e6bae46dcffd

第 57 层：两项均省
before_tree   db2aefe7632da808f5769a2ef20f1bfaa24ea4ba
after_tree    a0ff1d29605957b21dae0f3b7433648bb8f6a7b9
patch_sha256  fdd33a8b68434e882be85d75f94c88c21c4aa9aba2334334ee809c2707361b96
inverse_tree  db2aefe7632da808f5769a2ef20f1bfaa24ea4ba

第 58 层：仅 RelatedContextsR2
before_tree   b5cbbc30b81accf7a1d2ce4685de8e79697f6dca
after_tree    f802c5981ce33787f7aa7a3928d3f02e44d28440
patch_sha256  fdd33a8b68434e882be85d75f94c88c21c4aa9aba2334334ee809c2707361b96
inverse_tree  b5cbbc30b81accf7a1d2ce4685de8e79697f6dca
```

封件 13/13 相符。四线及原交付对照均在私有索引以 `git apply --cached --whitespace=error-all` 逐步预检、正放、`-R` 实退、再放再退。每步 `write-tree`，两次逆回均精确还原前像；完整差分逐字节等于原件，`diff --check` 通过。

## 调用契约与用例

- `fltmc.cpp:56–114`：原 helper 仅在 `AdjustTokenPrivileges` 返回 FALSE 时取错，漏判 TRUE + 1300。同树 `dll/win32/advapi32/wine/security.c:374–405` 确认仅非零且紧随的 `GetLastError()==0` 表示调整成功。打开失败不关；打开成功后，查找失败或调整完成均先存错、再尝试关闭一次。首错优先，单独关闭失败也报错；FALSE 无错误码按 `ERROR_GEN_FAILURE`。前置失败打印 `IDS_ERROR_PRIV` 和 HRESULT，退出 1，管理调用为零。`0x80070514` 与前置通过后管理器返回的 `0x80070522` 可区分。
- `load`、`unload`、`attach`（含 `-a`）、`detach` 通过语法及名称长度检查后各调用一次原 helper。过滤器、卷、实例上限分别为 255、1024、255 个 UTF-16 码元；卷支持范围仍由 FltLib 判定。默认列表、三类查询、帮助及参数错误均不进入前置。进程、访问掩码和权限名沿用原值，`Dispatch.c:418–422,593–594` 仍独立检查。
- 四线后像的 CLI 子树相同。先核文件替身只导入 Kernel32，再用它复跑。x86、AMD64 各 **121/121**，逐例退出码、调用数及 UTF-16 输出摘要与收据一致：40 查询、7 帮助、39 参数错误、11 前置失败、24 到达管理接口。原 107 例输出和退出码相同，仅 19 例挂脱前增四步。替身独立指定调整结果与错误码，关闭覆盖旧错，逐步核参数、顺序、余项和句柄。AMD64 前像对照中，新增 14 例有 12 例触发调用断言，另两例确认原有帮助和残缺参数早退。
