# StatusAbiR2 独立源码验收

**通过，可纳入后续开发整机输入。** 按允许的 `STATUS_NOT_IMPLEMENTED + FIXME` 验收，未发现阻断差异。交付范围是可按名链接、明确拒绝的 ABI；状态通知仍未实现。

```text
before_tree: 8c5c08c1e12cab51caa953e15b1619ee853507f5
after_tree: c8df66c1038a7585efa2f3fd1037edf01e40dc99
patch_sha256: 90fb3d81da91d0d3656f7eada1967e2018117d069fe46c2467326470c1cc2b3c
```

- **重放**：[清单](../StatusAbiR2/SHA256SUMS) 14/14 相符。临时私有索引严格正放、逆放、再放均命中目标树、原树、目标树；完整差分与[补丁](../StatusAbiR2/StatusAbiR2.patch)逐字节一致。仅 `drivers/filters/fltmgr/Misc.c`（新增拒绝函数，旧三处仅补 FIXME）和 `drivers/filters/fltmgr/fltmgr.spec`（新增 `145 stdcall FltRequestOperationStatusCallback(ptr ptr ptr)` 并更新注释）。
- **原型与结果**：核对目标树 `sdk/include/ddk/fltkernel.h:763–768,1029–1036` 与 [WDK 无强转探针](../StatusAbiR2/Abi.c)，请求为 `NTSTATUS FLTAPI (PFLT_CALLBACK_DATA, PFLT_GET_OPERATION_STATUS_CALLBACK, PVOID)`，上下文可空，最高 `DISPATCH_LEVEL`。FIXME 说明缺申请时 IOPB 快照及退订安全的回调保障。函数不留指针、不排队、不调用客户。每架构桌面收据 CREATE、OPLOCK、NOTIFY × 空/非空上下文均为 `0xC0000002`，`NT_SUCCESS=0`，回调 0，CBD、IOPB 及标记完好。
- **二进制收据**：[i386](../StatusAbiR2/evidence/i386.json) / [AMD64](../StatusAbiR2/evidence/amd64.json) 的 WDK 与本树 COFF 一致，申请符号分别为 `_FltRequestOperationStatusCallback@12` / 无修饰名。前库仅此符号未解，后库与 WDK 库均链接成功，探针 IAT 仅按名导入该函数及 `FltGetIrpName`。逐行复核两架构 Native OFF/ON：旧 75 项名、号、RVA 及同配置驱动 IAT 名摘要均保留，仅补本树 `@145` 至 76 项；`@144` 保留、`@167` 仍空。

**官方 AMD64 样例**：对照封存清单核实两份 SYS 的摘要、登记头（均 `112 / 0x0203`）及[逐项导入](../StatusAbiR2/evidence/clients.json)，按名复算 [FLTMGR EAT](../StatusAbiR2/evidence/amd64-eat.tsv)，OFF/ON 一致：

| 样例 | 静态配对 | 登记源码判断 |
|---|---|---|
| PassThrough | 4/5 → 5/5；唯一补齐第 3 项，IAT RVA `0x2010`，hint `226` 不是序号。`ntoskrnl!DbgPrint` 不计入。 | 39 项 + END，非空表在 `Filter.c:97–98` 返回 `STATUS_NOT_SUPPORTED`，早于分配。 |
| NullFilter | 3/3 → 3/3 | 操作表为 NULL，不触发该拒绝。 |

静态配对不证明样例已装载、登记或运行成功。
