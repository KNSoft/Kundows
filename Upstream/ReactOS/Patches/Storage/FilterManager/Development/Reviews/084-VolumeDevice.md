# 第 084 层独立静审：FltIsFltMgrVolumeDeviceObject

**通过，准接 083。** 2026-12-22，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `VolumeDevice.patch` SHA-256：`921cf6d393ceb3c02855d4a7da14f679b3ea49a2386497a12ffaa769032eab43`
- 083 前树：`cb449ca3d940e7db28c89bb98f09a73eb99aac7d`
- 084 后树：`a7a7f6788649d76d86cd95548ca7e563c3b0880a`

**本次静核。** 树号据主核。与批准输入逐字节一致（三文件四块，2,612 字节，+28/−0）。对照 083 源码、WDK 22621/26100 声明及既有宿主记录。

1. **接口。** Vista 起声明 `BOOLEAN FLTAPI`，单参 `PDEVICE_OBJECT`，最高 `APC_LEVEL`。WS03 SP1 在 `RoutineAddress.c.in` 局部补声明，按模块 DEF 取址。项目按名导入，新增 `@191` 限 `0x600+`；静算 `0x502` 仍 92 项，`0x600` 由 97 增至 98 项。旧名号保留，`@188` 留空。据原审文，Windows 26100.9974 样本用 `@164`，本项目该号属 `FltGetStreamHandleContext`。
2. **设备身份。** 调用方全程持有已初始化的有效设备对象引用。先比 `DriverData.DriverObject`，再读扩展的 `IsFastFatVolume`。外部文件系统和存储设备、本驱动的控制及通信设备、控制设备上的附加层均为假。`FltpAttachWatchedVolume` 在附加前置位；持引用的卷过滤设备在发布前或绑定退役后仍可为真。无 I/O、加锁、遍历设备栈或引用变更，不能据此判定仍挂载。Native FAT 默认关闭，开启时仅回放已挂载的本地固定 FastFAT 卷。

**宿主证据。** 主核见证 `Predicate.c` 在 i386/AMD64 各 19 例通过，复核 `commands.json`、清单及与补丁相符的 `Body.inl`。18 组模拟字段核返回值和模型未改写，另测契约外 `NULL` 返回假。未覆盖真实附加、分离竞态或对象寿命；本层新树产品未编译、链接或客测。

ReactOS `Volume.c`（Ged Murphy）及 `fltmgr.spec` 沿用 GPL，见 ReactOS COPYING。`RoutineAddress.c.in` 保留 © 2026 Kundows contributors 及 MIT 全文。Kundows contributors 于 2026-12-21 增加卷设备判定及导出。
