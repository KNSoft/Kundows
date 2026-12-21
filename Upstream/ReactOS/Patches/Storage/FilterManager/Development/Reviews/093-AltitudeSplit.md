# 第 093 层独立静审：过滤器与实例的高度列

**通过，准接 092。** 2026-12-22，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `AltitudeSplit.patch` SHA-256：`54d425dde6bf696b951ae24b150e443a04a7b5d4de785b3b253e589ccc24d60c`
- 092 前树：`8088216fe20927b639ae8e8d6ec87ea65968b45e`
- 093 后树：`9f31ff690c16a6c3966bb3af6dd050ffc4a39dbb`

**原片与还原。** `fm90-cli-190b` 原件 2,825 字节，仅 `base/applications/fltmc/fltmc.cpp`，4 块，+24/−9。按主核说明，091、092 未动该文件。核对 `fm90-rlout-66cf` 双架构源码及清单，在内存中逐块核行号、计数与上下文。正向 blob `c927d03ddf42470f22aae5340f7524f71bb67ec4` → `aefcbd5a394c7064e762259935ca4476e40e6eaf`，与两架构宿主留存的 090、AltitudeSplit 源码逐字节一致；逆向精确还原。树号由主核提供，未重算整树。

1. **首点与列宽。** 据主核提供的 Windows `fltMC.exe` 26100.9549 IDA 静态对照（`#AltitudeSplit`，RVA `0x2130`），整数段右对齐，首个点及余串左对齐。过滤器沿用 `%7.*ls%-5.*ls`，实例改用 `%9.*ls%-3.*ls`。7+5、9+3 是最小宽度；精度用各段实际字符数，保留前后零，长段可推后下一列。无数值转换，也不复制到定长数组。
2. **计数边界。** `FIELD::Read` 校验偶数偏移和字节长、行内范围及内嵌零；`Dot < Chars` 先于取字。无点时小数段为空，首点在开头时整数段为空，尾点仍随小数段。零长段传 `L""`，避免 CRT 读取行末。过滤器 Full 无高度时留空；实例 Standard 的 Mini、Legacy 及 Full 都在读名成功后分段。两段总长等于原高度长度，仍受 `PrintV` 原上限约束。
3. **宿主差分（每架构）。** 083→090 的 35 例输入、输出变化属于前版。090→093 仅 `instances-decimal`（+2 字节）和 `instances-400-1200`（+6 字节）改变 stdout，合计 24,721→24,729 字节。核对 `0037020.0500`、`8.1`、`42` 及 400/1200 位整数与中文实例名，过滤器 493 位整数也完整。stdin、315 条应答和退码分布（0/1/2 各 44/17/3 例）均相同。094 的退码变化另属下一层。

**证据边界。** `fm90-clilog-016c/run` 退出 0，`fm90-clirun-f1e3/run/summary.json` SHA-256 `df9ab0e204c7ef6d0073b952240d83f7be7edb59968a475172ae0374dabf3397`。核符清单 4,394 项及 544 份回执；083、090、AltitudeSplit、DisplayResult 四阶段各 x86/x64 各 64 例，共 512 例，逐例实退与管道字节符合计划且跨架构相同。`Rows.cpp` 用 Win7 布局、内存游标、模拟 FltLib 应答、资源串及系统消息，未用真实 `.res`。管道为无 BOM UTF-8、CRLF，stderr 均空；输出失败由 `OutputStatus` 经 `wmain` 退 1 仅据静审。此为既有宿主记录，不代表客体、驱动或实际控制台测试；本审未编链或执行待审程序。

ReactOS `fltmc.cpp` 保留 Copyright 2016 Ged Murphy（gedmurphy@gmail.com），GPL 见顶层 COPYING。保留 2026-12-21 Kundows 过滤器修订及 2026-12-22 Kundows contributors 卷列和文件系统标签通知；本层增加 2026-12-22 Kundows 共用高度对齐通知。
