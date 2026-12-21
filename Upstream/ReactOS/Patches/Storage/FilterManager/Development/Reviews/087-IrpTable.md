# 第 087 层独立静审：FltGetIrpName 查表

**通过，准接 086。** 2026-12-22，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `IrpTable.patch` SHA-256：`d06720453f644be6f759416db3a9b582405b6667ccbe027f99f84ad34901243e`
- 086 前树：`c99eb0824c1baaa9e528bb63224e657cd0a8adad`
- 087 后树：`048579294a45b609c96527a9ac914e3107c434f2`

**补丁核对。** 在 083 源码子集上按序套用 084–086 后核对本件。仅改 `Misc.c`，2 块（5,285 字节，+67/−61），前后 blob 吻合，逆向逐字节还原。树号据批准输入，未重算整树。

1. **索引与边界。** `FltGetIrpName`（项目 `@144`）将 `switch` 换为只读 `IrpNames` 表。`C_ASSERT` 校验表长 `22 + 0x1B + 1 = 50`。主码加 22 后转 `UCHAR`，`0xEA–0xFF` 映至 0–21，`0x00–0x1B` 映至 22–49。先验界再取表；其余 206 值（含 END `0x80`）返回 `<Invalid IRP Code>`。返回的 `PCHAR` 只借用，不得改写或释放。名称不表示支持注册或分派。
2. **静态对照。** 本次按 `iotypes.h`、`fltkernel.h` 展开旧分支，逐一核对 256 个输入，返回文本及大小写全部一致，包括 `0xF4–0xF8` 的 `IRP_MJ_RESERVED-12` 至 `IRP_MJ_RESERVED-8` 和 `0xF9` 的 `IRP_MJ_QUERY_OPEN`。据主核的静态对照，这 256 个结果也与 Windows x64 `fltMgr.sys` 10.0.26100.9974 一致。`WindowsSymbols.md` 记录微软公共 PDB 的 `IrpNames` 位于 `.rdata`，RVA `0x27230`；PE 导出表未列该名，本项目也未新增导出。符号记录只佐证名称与位置。本层产品未编译、链接或客测。

ReactOS `Misc.c`（Ged Murphy）沿用 GPL，见 ReactOS COPYING。原文件头署名 Kundows contributors，2026-12-21 增补八个名称并将 `Code` 首字母大写。查表补丁文件日期为 2026-12-22，未另署名。
