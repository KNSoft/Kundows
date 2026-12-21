# 第 079 层独立静审：FltGetRoutineAddress

**通过，准接 078。** 2026-12-21，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `RoutineAddress.patch` SHA-256：`b201a8d282663bee2fb94fdeac672f1500f03883d743a438b8ff422215edd3d2`
- 078 前树：`0e8fc363e92e42486c0e98b6dad60b73db9476e9`
- 079 后树：`8acb50304f4e99371486630ae61d15280acd51bf`
- 078 `layers.json` SHA-256：`18646560d8180ab9e3665ce9bbaef3416b963a14e0e62b2652dcdc34835d7fd1`

**本次静核。** 源自 `OutDir/FilterManager-Completion/RoutineAddressR4/RoutineAddressR4.patch`（SHA-256：`50a37a5de996b7550c1264ce76dcac5f1f633b3c6c7008bcfd5d16c81b3fa4c0`）。原选件仅适用 070。本件仅接 078，保留其 `@189`，补局部声明并让生成单元跳过 PCH。四文件六块（+154/−0）正向核对 blob，逆向逐字节复原；078 → 079 → 078 整树重算吻合（29,566 → 29,568 → 29,566 项）。

1. **Windows 与调用约定。** 据 R4 静态记录，Windows x64 `fltMgr.sys` 10.0.26100.9974（`@135`，RVA `0x675A0`，`PAGE`）在本模块具名导出中区分大小写二分查找，命中返回地址，否则返回 `NULL`。项目 `PVOID FLTAPI FltGetRoutineAddress(PCSTR)` 按名兼容，i386 为 `stdcall`，AMD64 用平台 ABI；项目序号 `@190` 不与 Windows 序号互换。R4 所引 Learn 上限为 `DISPATCH_LEVEL`，本件按项目头及 WDK 22621、26100 限 `APC_LEVEL`。
2. **模板与调用方。** `RoutineAddress.c.in` 除局部声明外与 R4 相同。代码和只读表按常驻设计，按无符号字节精确比较。调用方须提供可读、NUL 结尾的窄串；空指针、空串返回 `NULL` 是本地防御。自身及已导出桩均可命中；取址不证明功能已实现，调用仍须遵守目标原型和 IRQL。
3. **生成与换档。** `RoutineAddress.cmake` 与 R4 逐字节相同。CMake 依赖脚本、模板和 `spec2def --ms` 筛选后的模块 `fltmgr.def`，仅接受本地 `名称 @序号`，拒绝别名、重名或缺少自身，按名称排序。仅生成单元显式跳过 PCH，避开 `__RELFILE__` 差异。WS03 SP1 公头隐藏 Vista 的 `FltGetFileSystemType`，模板在 `!FLT_MGR_LONGHORN` 时按 078 原型补声明，是否取址由 DEF 决定。静算 `0x502` 为 91 → 92 项，`0x600` 为 95 → 96 项；两档均增 `@190`，随 DEF 升降仅增减 `@69–71`、`@189`，原序号不变。

**签审边界。** Native FAT 默认关闭。未运行生成器、编译、链接或实测增量换档、内核调用；不覆盖 GCC i386 装饰别名 DEF。R4 验证结果不计入 079。

ReactOS `CMakeLists.txt` 沿用上游条款，`fltmgr.spec` 沿用 GPL，见 ReactOS COPYING。`RoutineAddress.cmake`、`RoutineAddress.c.in` 保留 © 2026 Kundows contributors 及 MIT 全文。Kundows contributors 于 2026-12-16 编写原选件，2026-12-21 接入 078 基线。
