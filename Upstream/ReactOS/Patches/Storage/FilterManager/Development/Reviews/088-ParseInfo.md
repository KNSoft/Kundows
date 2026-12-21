# 第 088 层独立静审：FltParseFileNameInformation

**通过，准接 087。** 2026-12-22，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `ParseInfo.patch` SHA-256：`a7c6c846b3aafe5980ec8c5bf763bc05c1fa3e84d85e1fd3e4b2fe71ea7a2023`
- 087 前树：`048579294a45b609c96527a9ac914e3107c434f2`
- 088 后树：`a8233555410d4033693e4ca8423f7fc9bbb5343f`

**证据。** 原件逐字节相符（4,216 字节，两文件三块，+79/−0）。据 083 双架构源码及 `SHA256SUMS`，在内存中依次核对 VolumeDevice、Contexts、PassiveEnd、IrpTable 和本件，各块上下文、前后 blob 及逆向还原均吻合。树号采用签定值，未重算整树。Windows 对照限主核提供的 `fltMgr.sys` x64 26100.9974 公开解析规格（IDA `0x54EB0`、`0x52FB0`）。本层未编译、链接或运行。

1. **入口。** `Lib.c` 实现单指针 `FLTAPI`，限 `APC_LEVEL` 及以下。`fltmgr.spec` 新增无版本门槛的项目序号 `@194`，按模块 DEF 生成取址表；静数 `0x502` 为 92→93 项，`0x600` 为 100→101 项。只解析已构造、可写且由调用方保持有效的记录，结果借用原名缓冲区。名称取得及目标名查询仍返回 `STATUS_NOT_IMPLEMENTED`。
2. **解析。** 空记录指针报 `STATUS_INVALID_PARAMETER`；四位已齐直接成功，名长等于卷长时仅补标志。末分量、扩展名、流缺任一项就调用 `FltParseFileName` 重算三项；仅此时 `OPENED` 在局部副本去掉一个非根尾反斜杠。仅缺父目录时沿用原名长和已有末分量。非 `SHORT` 才补父目录，从卷和共享前缀之后起算；成功经内存屏障置齐低四位，保留其余位。
3. **UNC 例外。** 仅到共享名且无尾反斜杠时，前缀已占全名。若还须计算父目录且末分量非空，直接相减会下溢。本件返回 `STATUS_INVALID_PARAMETER`，不发布新标志；此前重算的三项可能已经写入。

ReactOS `Lib.c`（Ged Murphy，gedmurphy@reactos.org）及 `fltmgr.spec` 沿用 GPL，见 ReactOS COPYING。Kundows contributors 于 2026-12-21 修正尾点扩展名指针，2026-12-22 新增本层解析及导出。
