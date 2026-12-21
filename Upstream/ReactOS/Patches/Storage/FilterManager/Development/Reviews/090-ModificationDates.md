# 第 090 层独立静审：补齐两处文件内修改通知

**通过，准接 089。** 2026-12-22，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `ModificationDates.patch` SHA-256：`f4f892ce191d011a10f597c6a516242da50f9d96227d5b3bfea099283f0dec30`
- 089 前树：`064237ab98155c7758ee9cde1c2d5d0483be7db7`
- 090 后树：`8aaffd2e1c5f2ea9f8fc7e0500839eea5f642f40`

**核对。** 083 封包 `SHA256SUMS` 163 项相符。以 070 全树原录和 083 `target_git_files` 重建 083，结合源码在内存中逐层正套 084–090、逆回 083。全长 blob 索引及模式吻合，各块零偏移，逐层重算整树（29,568 项）一致，逆向逐字节还原。本件 1,307 字节，两文件两块，+2/−0；第 11、23 行各保留一个空格作空行上下文。

**通知。** 两文件仅在头注释第 8 行补入 Kundows contributors 的 2026-12-22 修改记录：`Misc.c` 对应 087 的 `FltGetIrpName` 改查 `IrpNames` 表，`fltmc.cpp` 对应 089 的卷列及文件系统标签调整。保留两处 2026-12-21 旧记录及 ReactOS GPL 声明（见 COPYING §2(a)），保留 `Misc.c` 的 Ged Murphy（gedmurphy@reactos.org）署名和 `fltmc.cpp` 的 Copyright 2016 Ged Murphy（gedmurphy@gmail.com）。

088 的 `Lib.c`、`fltmgr.spec` 已有同日通知；089 的 `fltuserstructures.h` 保留 Amine Khaldi 署名、公有领域声明及免责条款。无需其他修改。087–089 为中间层，不独立分发。090 无功能变化，未编译、链接或测试，不移记其他版本成绩。
