# SetupNoticeR3 独审 · 第 65 层

**通过源码准入。** `SetupNoticeR3/SetupNoticeR3.patch`（620 B）可原样紧接第 64 层，`origin` 填 `SetupNoticeR3.patch`，`review` 填 `SetupNotice.md`。本件补齐第 62 层的文件内修改声明。

```text
patch_sha256   62d55e9943f334d4950d8832969fcdfab07a761eb1e020c6b493cf130d61a182
report_sha256  46993ca4e81a0da1904bde2bdcb514e176516f119a4bded894845f6d1b92e955
before_tree    81f87b5e2f77311fc599fa256f5b906974e15604
after_tree     2dc71eea5ce7003e6d80b32ddb0c19d6555733bc
inverse_tree   81f87b5e2f77311fc599fa256f5b906974e15604
reapply_tree   2dc71eea5ce7003e6d80b32ddb0c19d6555733bc
```

**前像。** S `bcfeceb2b8d2def8737bce9ffb3c7e93756b2589` 的 ReactOS gitlink 命中 pin `4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6`。`IntegratedContextsR3/SHA256SUMS` `d2c8234fc2f765865b24db30434639e17ce4a17aea656cadbd05007fcf2c9515`（106/106），逐层与前 18 项加 010 聚合均到 `fad230d327a00e18b0c78ecfe4652a33e1ff5fa3`。续接三件的原补丁摘要、实放前后树均命中各独审主线：

| 层 · ReviewR2 | 独审 SHA-256 | 实放后树 |
|---|---|---|
| 62 · SetupDependencies.md | `d0a1fb5dd8145988705f7424805ed46f67ae7c8b6368358992ba7c24d9c36860` | `c8fbd31ad7776ee0fa9f929087249a5f2fee7fe8` |
| 63 · ResourcePool.md | `9ba8eeeeee3808b92fcf4ae867fda58353845ba9e77ae97b65474e8dc4bcd29a` | `831ea88bae67d7b0f24b9a419be82446e9eab71a` |
| 64 · VolumeGuid.md | `7a801c5c09d25091efc051ab66240b2666d828842cf866e1b23d414d288bc198` | `81f87b5e2f77311fc599fa256f5b906974e15604` |

**实放。** 私有完整索引、五文件 LF 投影，62–65 用 `git apply --index --whitespace=error-all` 先检后放。65 正放、逆回、再放逐次核 `write-tree` 和实文件字节；`diff --check` 通过，`diff --binary --full-index` 与原件逐字节相同。收据中直接接 62 的结果已复现，仅作参照。

**归属与内容。** 仅 ReactOS `setupapi.dll` 的 `dll/win32/setupapi/install.c`（100644，+6/−0）。原 Copyright 2002 Alexandre Julliard for CodeWeavers、2005–2006 Hervé Poussineau、LGPL-2.1-or-later 及免责原文与 pin 前 895 B 一致；唯一高位字节仍为零基偏移 115 的 CP1252 `E9`。首个 `#include` 前仅插入 217 B ASCII 块注释及空行，此后至 EOF 字节全同，无新增代码。

**声明与发行。** 文件头明示修改者 `Kundows contributors`；日期 `2026-12-15` 与第 62 层原差分本地修改时间（当日 00:06:02，UTC+8）相符。按字段读取 INF AddService Dependencies、由逗号单串改为双 NUL 结尾的 MULTI_SZ，准确概括第 62 层，满足 `COPYING.LIB` §2(b) 的显著修改及日期声明要求。

ReactOS 根 `COPYING.LIB` 从 pin 到 65 同一 blob，SHA-256 `42a43212349af1e133ee4d6c5324f474e79f4214d1a382135a5d78b90c8e88ea`。固定 S `Build/OEM/stage.py:204`、`media.py:24–26` 从投影源码根列入 `/licenses/COPYING.LIB`，`verify.py:66,87–88` 要求与上游原字节相同。仅核源码规则；对外分发该 DLL 仍须依 §4 配套完整对应的机器可读源码（含 62、65、接口定义及编译安装脚本），指定地点下载时可在同址提供等价源码下载。
