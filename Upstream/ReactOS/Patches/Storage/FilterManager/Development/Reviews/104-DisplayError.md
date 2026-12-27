# 第 104 层独立静审：fltmc 系统错误与驱动未加载提示

**通过，准接 103-PagedContext。** 2026-12-22，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `DisplayError.patch` SHA-256：`7822577269a0e0cc1677328f9a835cc8cfaa08af24b3c4e5044db3a1b8a2ce9d`
- 103 前树：`3d897b09170c47f8865e812c04a460ec70e6461e`
- 104 后树：`3b9bc5037cee406866b86a7d22383686d4477d94`

**本次静核。** 完整树号据主核及独审。与 `fm104-display2-97aa` 原片逐字节一致（18 文件 50 块，26,854 字节，+93/−79）。核 `fm96-rlout-197d` 双架构 CLI、`fm73-msg-54ad` 17 语及清单。097–103 未改 fltmc。内存正套零偏移，前后 blob 吻合，逆套逐字节复原。

1. **私名与查错。** 本机 IDA 12619 与 Windows AMD64 `fltMC.exe` 的 SHA-256 同为 `a760fb38c2762cabb55eed536826b938a3120cccadf4b9920f7f02f6890de7bf`，PE 固定版 `10.0.26100.9549`。本片沿用私名 `DisplayError`、`DisplayMsg`、`PrintFilterInformation`（样本 RVA `0x259C/0x2644/0x38B4`）。普通错误先报 HRESULT，再以完整 32 位码调 `FormatMessageW`，仅 `0x1000`、语言 0、256 WCHAR、空参数。成功直写 stdout，不补换行；失败立即取 `GetLastError`，资源 34 按原码、查询错误码打印两个 `%08X`。
2. **六路特判。** 仅 filters、volumes、instances 全部或 `-v`、attach、detach 对 `0x80070002` 单报资源 33（Windows `0x40002737`），不查系统消息。17 语均只改此条为 FltMgr.sys 未加载，无占位符。`instances -f`、load、unload 仍走普通路径。`S_FALSE` 时 volumes、全部实例仅报主消息，`-f/-v` 和 detach 另查系统消息。枚举出错仅 filters 退 1；输出失败保留首错，退 1，不重试操作。
3. **差异。** Windows `PrintMsg`（`0x3D08`）重定向用 OEM，本片用无 BOM UTF-8、规范化 CRLF。英、简中 MUI 的 load/unload 权限首报用十进制 Win32 码，本片用十六进制 HRESULT，再按原始 Win32 码查错。项目 attach/detach 另检查权限，失败只报权限；资源格式和措辞也有差异。

**既有实录。** 核 `fm104-crun-11b0/run` 清单 2,162 项、268 份回执及 `fm104-clog-73c1/run` 外录（退出 0）。两架构各用本架构补后摘体，均通过 130 例（专项 66、回归 64；退出 0/1 各 81/49），逐例输出及退出码一致。FltLib、令牌、消息、资源和写入端为模型。17 语仅静核，非系统实测，无产品编链或客测结论。

- `summary.json` SHA-256：`a9c46a8fdf519ee4ded651e5f72738972ffb6a0b06c2780d36ebf3a39b26de37`
- `inventory.json` SHA-256：`892060c8164c9ca010428f9a8992d864ec6e378fe53cd022b0396e8fd8d53d4f`

ReactOS `fltmc.cpp`（© 2016 Ged Murphy）及 15 语沿用 GPL，见 COPYING；ro-RO、zh-CN 保留 GPL-2.0-or-later。保留译者署名，18 文件均补 Kundows 2026-12-22 修改通知。
