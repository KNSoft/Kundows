# 第 094 层独立静审：显示命令与帮助的诊断和退出码

**通过，准接 093。** 2026-12-22，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `DisplayResult.patch` SHA-256：`01fddbec908cbbc8ee2b3d0eeca1bdbf89c9dc1d3123253541bba28b2e6e6ca0`
- 093 前树：`9f31ff690c16a6c3966bb3af6dd050ffc4a39dbb`
- 094 后树：`89511ba6e127bd7751668b78213d9729c31a09ed`

**原片与还原。** `fm90-cli-190b` 原件 3,926 字节，仅 `base/applications/fltmc/fltmc.cpp`，6 块，+31/−28。按主核说明，091、092 未动该文件。核对 `fm90-rlout-66cf` 双架构源码及清单，在内存中先接 093，再逐块核行号、计数与上下文。094 正向 blob `aefcbd5a394c7064e762259935ca4476e40e6eaf` → `09727c3817b0d965ee8d3f0a8d32f76ebe4162e8`，与两架构宿主留存的 AltitudeSplit、DisplayResult 源码逐字节一致；逆退 094、093 分别精确还原前版。树号由主核提供，未重算整树。

**判据。** Windows 对照限主核提供的 `fltMC.exe` 26100.9549 IDA 静态规格：`ListVolumesCommand` RVA `0x3760`、`DisplayError` RVA `0x259C`。

1. **枚举与清理。** 合法调用进入 `List` 后，最终枚举失败仍打印诊断；`filters`（含无参默认）退 1，`volumes` 和 `instances`（全部、`-f`、`-v`）在输出成功时退 0。只有成功且未打印才给空表提示。各有效游标仍按类型关闭一次并释放动态缓冲，关闭结果不覆盖 EOF 或先前的 Next 错误。子实例 EOF 后即使关闭失败，外层仍可继续取卷。
2. **诊断与输出。** `ReportError` 的过滤器缺文件特例仍用 `IDS_FLTMGR_NOT_LOADED`；一般诊断传完整 HRESULT。`PrintErrorText` 查消息时过滤器保留全码，另两类只对 `FACILITY_WIN32` 取低字，如拒绝访问取 5，`0x801F0013/14` 保留全码。`List` 先查 `OutputStatus`，`wmain` 在诊断、用法等输出后再查；格式化或写出失败仍退 1。控制台走 `WriteConsoleW`，重定向走无 BOM UTF-8、CRLF；沿用 093 高度列 7+5、9+3。
3. **语法。** 顶层 `/?`、`-?`、未知命令和 `help help` 均报无效词并给总用法，退 1。单独 `help` 或有效主题退 0；仅查首个主题。三种显示命令的 `/?` 或语法错误只给该命令用法，退 1。`instances -f` 缺值属语法错；四参数且开关为 `-f` 或 `-v` 时原样传值，不再用 `Value` 排除空串或带前缀的值。管理命令的帮助开关及语法错退 2 的路径仍独立。

**既有宿主记录。** `fm90-clilog-016c/run` 退出 0，`fm90-clirun-f1e3/run/summary.json` SHA-256 `df9ab0e204c7ef6d0073b952240d83f7be7edb59968a475172ae0374dabf3397`。核符清单 4,394 项、544 份回执及逐例实退和管道字节。083、090、AltitudeSplit、DisplayResult 四阶段各 x86/x64 各 64 例，共 512 例，跨架构一致，stderr 均空。

- 每架构相邻阶段按「任一项变化 / stdin / 退码 / stdout」计，依次为 `35/35/0/35`、`2/0/0/2`、`21/4/21/10`。本层 12 例 1→0、6 例 0→1、3 例 2→1，最终 50 例退 0、14 例退 1。stdout 总长 24,729→24,655 字节。
- 4 例输入变化均为非过滤器 EOF 后关闭失败：去掉 4 次 `message|6`，全实例另多一次外层卷 Next，应答数 315→312。Next 本身失败时保留其诊断。不能把这 4 例计作完全相同输入下的比较。
- `Rows.cpp` 在 Win7 布局下用内存游标和脚本应答替代 FltLib，管理入口禁用。取真实 `resource.h` ID，但标题、错误串和成功的 `FormatMessageW` 应答为模拟数据；如实例桩用 `%08x`，实际 `lang/en-US.rc` 为 `0x%08X`。未用真实 `.res`，未注入写失败；输出失败路径仅据静审。记录不代表客体、驱动或真实本地化资源测试；本审未编链或执行待审程序。

ReactOS `fltmc.cpp` 保留 Copyright 2016 Ged Murphy（gedmurphy@gmail.com），GPL 见顶层 COPYING。保留 2026-12-21 Kundows 过滤器修订、2026-12-22 Kundows contributors 卷列和文件系统标签、同日 Kundows 高度对齐通知；本层增加 2026-12-22 Kundows 显示与帮助诊断、退出码通知。
