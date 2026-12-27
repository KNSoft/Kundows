# 第 102 层独立静审：实例枚举访问

**通过，准接 101-OplockBasics。** 2026-12-22，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `InstanceAccess.patch` SHA-256：`38d693bc55affdedce566be6a6b543830db144cb6a828dcf8b96db48ddb29aba`
- 101 前树：`e714cad17f724462311a2916af32d8f6de01fd6e`
- 102 后树：`25d28e86889c35445bc0ffa7825ca71fd9e6a9f7`

**静核。** 完整 ReactOS 树号据主核。与 `fm102-instance-98b6` 原片逐字节一致（4,877 字节，三块，+75/−24）。097–101 未改 `management.c`。对 `fm96-rlout-197d` 双架构内存正套零偏移，blob `a70e3e293ac8` → `13eb5d802d5c`，逆套逐字节复原。

**访问。** 本机 Windows x64 `fltLib.dll` 样本版本为 `10.0.26100.1150`（PE 固定版本与 UTF-16 版本串一致）。IDA 与磁盘 SHA-256 同为 `c66bf3450aae154d5602e92c95fe49d81f3848c9113db607ff2abcaaa4b3bb24`。筛选器、卷的 FindFirst（RVA `2ED0/3680`）分别调 `FilterCreate`（`2390`）和私有 `FilterVolumeCreate`（`333C`）。`CreateFileW` 均以 `0xC0000000`、共享 3、OPEN_EXISTING 开 `\\.\FltMgr`，标志 `0x40000080/0x80`。本片自定义 `FilterpOpenInstanceManager` 固定开 `\FileSystem\Filters\FltMgr`，按本树换算访问 `0xC0100080`，选项 `0x40/0x60`（重叠/同步）。类型 0 缺筛选器在 OPEN 失败，保留计数；类型 2 缺卷在 FIND 失败，计数清零。首查成功才交出句柄。

**既有桌面实测。** 已核 `fm102-irun-b2cd` 的 commands.json、SHA256SUMS 全 15 项及 `fm102-ilog-69a3/run` 外录。`fm102-ihost2-b174/Cases.c` 的 17 个摘体逐字节吻合。每架构 FIRST/NEXT 各 44/20 次，退出码 0。I/O、事件和 pending 均模拟：事件建关 67/67，等待 16/11/10（OPEN/FIRST/NEXT），建事件失败 7 次，原宏双读 GetLastError 共 14 次。仅计宿主摘体，产品未编链或客测。

`dll/win32/fltlib/management.c` 保留 © 2026 Kundows contributors，MIT；2026-12-22 同署名修改实例枚举访问与 I/O 模式。
