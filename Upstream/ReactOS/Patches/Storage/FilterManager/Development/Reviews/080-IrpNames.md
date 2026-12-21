# 第 080 层独立静审：FltGetIrpName

**通过，准接 079。** 2026-12-21，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码。

- `IrpNames.patch` SHA-256：`28516b712a99f2d037d1ff8e002d2058fa01f9af14d40aac2856746e09d8770b`
- 079 前树：`8acb50304f4e99371486630ae61d15280acd51bf`
- 080 后树：`30ecd9a5b754c2de17e3b9cc8e45a14f9a2f6d6c`
- 079 `layers.json` SHA-256：`8de0aacf29286d037caa5e5cd3116f4e471af7465e7eefd3a62db189fec58838`

**本次静核。** 源自 `OutDir/FilterManager-Completion/SourceUpdatesR4/IrpNames/IrpNamesR4.patch`（SHA-256：`05468b1613f57a4562c9f87902fc529a53319234fda34562c1da866057d79a95`）。原选件针对 070；本件仅接 079。仅 `drivers/filters/fltmgr/Misc.c` 两块（+13/−1），去掉新增的修改署名日期行，后像与 R4 逐字节相同。正向核得 blob `7b2082403dc3196d5e00837cb833e1b8ec486f46` → `3041f2b3dfe5d01af542d1f4d2a1075915b13624`，逆向逐字节复原；079 → 080 → 079 整树重算吻合（29,568 项）。

1. **诊断串。** 据 `WindowsStatusR3/IrpNames.md` 的 Windows x64 `fltMgr.sys` 10.0.26100.9974 静态样本，按项目头和 `switch` 逐值核对 256 个 `UCHAR`，前像差 214 项，后像零差。保留 42 名，新增 `EA–EB` 两个文件名信息名、`F4–F8` 的 `RESERVED-12` 至 `RESERVED-8`、`F9 QUERY_OPEN`。`1C–E9` 共 206 项（含 `80` 终止符）返回 `<Invalid IRP Code>`，与 Learn 的小写 `code` 有别。
2. **接口与限制。** `@144` 返回借用的只读 ANSI 串，调用方不得修改或释放。名称不授予注册或分发能力。075 仍拒绝活动操作表，`@145` 仍返回 `STATUS_NOT_IMPLEMENTED`；079 的按名取址不改变这些约束。不外推其他 Windows 版本或指针身份。

**回归缺口。** 旧 42/214、43/213、小写 `code` 及旧 PE 跳表布局断言不适用。建议 MSVC i386/AMD64、Native FAT OFF/ON 复编完整 `Misc.c`，核 `@144/@145` 及全部 256 项的大小写和结尾 NUL。本层未编译、链接或运行，R4 结果不计入 080。

ReactOS `Misc.c`（Ged Murphy）沿用 GPL，见 ReactOS COPYING；沿用 NativePublicOperationStatus。Kundows contributors 于 2026-12-15 编写 IrpNamesR4，2026-12-21 接入 079 基线并补修改声明。
