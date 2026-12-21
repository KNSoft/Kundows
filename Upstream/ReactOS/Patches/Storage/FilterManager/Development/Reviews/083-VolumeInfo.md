# 第 083 层独立静审：FltGetVolumeInformation 与卷枚举

**通过，准接 082。** 2026-12-21，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `VolumeInfo.patch` SHA-256：`ce7a6d1765f29aa3bf583c29741e1b30337d1026fb53319ef02d820d03f11c73`
- 082 前树：`a2181f92604cd90d18dd59b5c2a9db984de07217`
- 083 后树：`cb449ca3d940e7db28c89bb98f09a73eb99aac7d`
- 082 `layers.json` SHA-256：`f55eff50019353efc447db95b19bac5f8363ccd55032b06f7ee7e53fb35ed448`

**本次静核。** 源自 `OutDir/FilterManager-Completion/VolumeInfoR4/VolumeInfoR4.patch`（SHA-256：`c014419c0b1ea7aa3dabc973b59d7d4b2e90d10a95deac4d4c4676932714ac59`）。原选件仅适用 070，与 VolumeCursorR4 二选一。本件仅接 082：沿用 R4 写出器和索引函数，适配 072 独立卷分支及 079 取址模板，修正内核枚举末尾计数。六文件 14 块（16,562 字节，+180/−38），逐块核对前后 blob，逆向逐字节复原；082 → 083 → 082 → 083 整树重算吻合（29,568 项）。

1. **接口与寿命。** 两个 DDI 均限 `APC_LEVEL` 及以下。五参 `FltGetVolumeInformation` 从 Vista 起声明，项目 `@187` 限 `0x600+`。WS03 SP1 在 `RoutineAddress.c.in` 局部补声明，按模块 DEF 取址；静算 `0x502` 仍 92 项，`0x600` 由 96 增至 97 项，原序号不变。调用方全程持卷引用；五参在 VPB 锁内核对当前挂载设备对并取临时引用。六参 `FltEnumerateVolumeInformation`（`@136`）和管理查询在卷表共享锁内只借指定行，不跳过退役行。两路均解锁后复查退出状态、写出并还引用。
2. **单条记录。** 设备名长 N 字节，Basic(0) 需 `2+N`，Standard(1) 需 `18+N`，均为计长 UTF-16，无尾 NUL 或填充。Standard 的 NextEntryOffset、Flags 为零，帧号和文件系统类型取自卷，+16 为名称字节数。短缓冲含 `NULL+0` 报 `STATUS_BUFFER_TOO_SMALL` 及全需，不写记录。仅支持已发布的本地已附卷；检测到退役时连探长也拒绝，不提供分离快照。Native FAT 默认关闭，开启时仅回放本地已挂载的固定 FastFAT 卷。
3. **游标与末尾。** 据 `WindowsStatusR3/VolumeInformation.md` 的 Windows x64 `fltMgr.sys` 10.0.26100.9974 静态记录，R0 `@136` 两类在空表或索引越界时返回 `STATUS_NO_MORE_ENTRIES`，保留调用方 `BytesReturned` 原值。仅此入口在该状态下不回写；管理路径仍返回零字节，均不写记录。`FilterVolumeFindFirst/Next` 每次用私有选择码 `0x1001/0x1002` 选类，卷游标仅成功推进。短 Next 可同柄换类重试；卷表变动时不保证同卷。旧端首次拒绝 Standard 时，`fltmc` 回退 Basic。
4. **系统对照。** 复核 Windows x86/x64 系统 FltLib 实测记录：`Volume.c` 第二项名长 46，Basic 给 47 需 48，Standard 给 63 需 64，均返回 `0x8007007A`，同柄换另一类给足后与第二项基准逐字节相同。`End.c` 两类第 12 次 Next 均为 `0x80070103`，长度从 `0xDEADBEEF` 清零，缓冲区和尾哨兵未变。仅为系统 R3 样本。

**回归缺口。** 原 `VolumeCursorR4` 的 `Client.cpp:87` 和 `VolumeInfoR4` 的 `VolumeInfo.inc:275` 对新 R0 的 EOF 应核原哨兵，后者仍须核未借卷；旧 R0 Basic 和管理 EOF 仍核零。旧 Standard 拒绝用例在新端应改测类 2；复用旧夹具还须处理 072 的 `FltpQueryFilterSearch` 依赖。本层产品未编译、链接或运行，未作客体测试。

ReactOS `Volume.c`、`Dispatch.c`（Ged Murphy）及 `fltmgr.spec`、`fltmgr_shared.h` 沿用 GPL，见 ReactOS COPYING。`management.c`、`RoutineAddress.c.in` 保留 © 2026 Kundows contributors 及 MIT 全文。Kundows contributors 于 2026-12-15 编写 VolumeInfoR4（含 VolumeCursorR4），2026-12-21 接入 082 基线并修正枚举末尾计数。
