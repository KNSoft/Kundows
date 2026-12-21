# 第 `71` 层独审 · `FilterQueryWinABI.patch`

**限内部开发源码准入。** `NT 5.2` 单帧、合法数据，驱动与工具同版。无产品构建或动态验证结论。

```text
before_tree   a625574ba4f6af25b437f12b0eedde3b9d7286fa
after_tree    4fb35654041681223eeffd90cca4bfa3c2cfa1d6
patch_sha256  2a0a68a105045f0a4153b9cf10f5a98174d4cd33e26b278912040db91f343f60
```

核对收据、外录和源码清单。补丁 `31830 B`，`5` 件 `20` 块（`+304/−174`），按标称行号在内存正反复原，零偏移，前后 `LF` 字节及对象号相符。按封签索引和前层清单重算 `29566` 项树，正向、逆回均吻合。

- **内核。** 对照 Windows `x64` 静态记录及公开头，`Full` 头 `14 B`，`Basic`、`Standard` 的 mini/legacy 头分别为 `24/12 B`、`28/20 B`。聚合逆走驱动表，帧内按高度降序；短缓冲报所需值，不写行、不推进。枚举无效类或 `Full` 耗尽保留长度，`Get` 无效类或聚合耗尽清零。偏移须可用 `USHORT` 表示；总长保留 `ULONG`，如 `28+8+65500=65536 B`，不仿样本的窄化。
- **实证。** Windows `FltLib` 采集仅见 mini：类 `2` 的首行及按名行 `54 B`，次行 `52 B`，短 `1 B` 未改缓冲，`Next` 原柄重试仍取次行。导出表只支持按名对照，三个内核序号不同。直接按名仅限 `PASSIVE_LEVEL`、仅 mini；`APC_LEVEL` 调用 `RtlUpcaseUnicodeChar` 及畸形 `UNICODE_STRING` 校验旧缺陷另修。
- **终端。** 据 `fltmc` 静态记录和列宽样本，`filters` 固定 `1024 B`，类 `2` 的 `First` 遇任一负 `HRESULT` 改试类 `0`，`Next` 不换类、不扩容。首点分列；`Full` 四列留空高度是安全近似，未见实样。legacy 本层高度为空，组映射及终端本地化另层。

**分发待补。** `fltmc.cpp` 保留 Ged Murphy 署名及 GPL，已记本次修改日期。`fltmgrint.h:43` 的 `2026-12-15` 仅指旧上下文改动；对外分发前须依 ReactOS `COPYING §2(a)` 另层补入本次显著修改声明和日期。`Query.c`、`Aggregate.c`、`AggregateIndex.inc` 沿用 Kundows 的 MIT。
