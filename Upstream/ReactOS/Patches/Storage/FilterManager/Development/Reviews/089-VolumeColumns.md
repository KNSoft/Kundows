# 第 089 层独立静审：fltmc volumes 卷表列

**通过，准接 088。** 2026-12-22，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `VolumeColumns.patch` SHA-256：`6816fdf0aa4a62436c2fdc6952a8561b03bb00714b4ac8e91fce2868a1a52d59`
- 088 前树：`a8233555410d4033693e4ca8423f7fc9bbb5343f`
- 089 后树：`064237ab98155c7758ee9cde1c2d5d0483be7db7`

**证据。** 原件逐字节相符（3,355 字节，两文件两块，+29/−42）。据 083 双架构源码及 `SHA256SUMS`，按 084 至 088 顺序在内存中核至本件，各块上下文、前后 blob 及逆向还原均吻合。树号采用签定值，未重算整树。Windows 对照据主核此前核过的 `fltMC` 26100.9549 `FsTypes` 表（IDA `0x9000`，30 类）。本次独立核对枚举与显示表，未编译、链接或运行本层。

1. **类型。** `fltuserstructures.h` 在 `CSVFS=27` 后追加 `REFS=28`、`OPENAFS=29`、`CIMFS=30`。`PrintVolumeInfo` 校验类型宽度，按原始四字节复制到 `ULONG` 后判界。1 至 30 逐项对应，含 `LANMAN→SMB`、`RDPDR→TermSrv`、`MUP→Remote`、`RSFX→WinFS`；0 及越界值均显示 `<Unknown>`。
2. **记录。** 仅改 Standard 卷行。`VolumeEntry` 校验计长卷名，临时补 NUL，打印后恢复。`FilterGetDosName` 缓冲区由 16 增至 128 个 `WCHAR`（含终止符），失败留空，不扩容重试。仅 `Flags & FLTFL_VSI_DETACHED_VOLUME` 显示 `Detached`，否则状态留空。083 本地卷写出器的 Flags 为零，无分离快照；Basic 回退仍只列卷名。
3. **显示限制。** 前三列最小宽度 30、39、10，列间两空格。长名称会推移后列，未按终端显示宽度校正。类型及状态为固定英文；所核 en-US 表头的 `Status` 在八格状态栏内缩一格，未核其他语言布局。

ReactOS `fltmc.cpp` 保留 Copyright 2016 Ged Murphy（gedmurphy@gmail.com）及 GPL，见 ReactOS COPYING。ReactOS DDK `fltuserstructures.h` 保留 Amine Khaldi（amine.khaldi@reactos.org）署名、公有领域声明及免责条款。Kundows contributors：VolumeColumns。
