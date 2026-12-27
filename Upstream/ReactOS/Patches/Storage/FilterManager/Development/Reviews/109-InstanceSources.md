# 第 109 层独立静审：按卷名或设备枚举实例

**通过，准接 108-StreamSupport。** 2026-12-28，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `InstanceSources.patch` SHA-256：`90c051a2d87555efcb3ead5fe34e4987fb14ba7abbc01376bcdf0f4687bd7027`
- 108 前树：`e88329746b0dc42fe51c11a7db9065fadc18530c`
- 109 后树：`ff529e730cd93d27ae5b4d77e7c870ffb73af4d0`

**静核。** 完整树号据主核。与 `fm109-igen-6180` 原片逐字节一致（21,357 字节，8 文件 23 块，+253/−49）。核 `fm102-rlout-b6a9` 双架构源码及 102 包清单，104 缺的 16 份语言资源取自 `fm73-msg-54ad`。按新 108 `fm108-fsd3-59c8` 在内存顺套 103–109 共 139 块，零偏移，前后 blob 均符，逆套逐字节复原。

**Windows 对照。** 据 2026-12-27 原审，IDA 12616 只读核对 AMD64 `fltMgr.sys` 10.0.26100.9974，与磁盘同哈希。`FltEnumerateInstanceInformationBy…` 中，#80 Volume 取卷 DO，#81 VolumeName 仅在名或路径未找到时回扫；两者均转 #78 DeviceObject 逐层下查，类 3 可计旧式过滤器。

1. **卷和设备。** 限单框架已发布 NativeFat。按设备查询只认直挂 FAT VDO 的本栈顶，不遍历外来 DO。原生名及设备查询最高 APC_LEVEL；盘符须 PASSIVE_LEVEL 且特殊 APC 可用，每次只查一跳。同名跳过退役卷，仅余退役卷时新 DDI 报 `STATUS_FLT_VOLUME_NOT_FOUND`。
2. **计数和返回值。** 类 0–2 仅计可引用实例，类 3 报 `STATUS_NOT_SUPPORTED`。无行（`STATUS_NO_MORE_ENTRIES`）保留 `BytesReturned` 哨兵。旧 ByVolume/ByFilter 仍按槽计数；旧 Type 2 IOCTL 先清零，保留 `STATUS_FLT_DELETING_OBJECT`，短缓冲报所需长度且不推进。
3. **声明和导出。** WDK 26100 `fltKernel.h:4497–4523` 及项目公头以 `FLT_MGR_WIN8` 为门槛，WS03 SP1 有私声明。项目 `.spec` 以 `-version=0x600+` 导出 VolumeName @212、DeviceObject @213，0x502 不导出。

**既有 Host 实录。** `fm109-run-cdde/commands.json` 的 `declared_trees_102_109` 仍列旧 108、109 树（前缀 `cfd5fa2f2bc1`、`260c34bbef12`）。`fm109-cases-93c3/Cases.c:10–14` 也指向 `fm108-fsd2-12e4` 和旧 109。按旧片复核 35 路径逐层摘要；改用新 108 后，108、109 后像均仅差 `InstanceContext.c:1223` 的 `List = NULL`。109 补丁和 `fm109-host-cdde/Host.py` 的 `CUTS` 均不含此文件。

核原录清单 17/17，两架构各一次构建、一次运行及 `fm109-log-cdde/host` 外录均退出零。两份 `Cases.c` 均与原件相同。按第 18–26 行从新 109 的 8 个文件顺序重取 31 段，逐段核对范围和摘要，拼接结果与两份实际构建输入 `Body.inl` 逐字节一致（1,368 行，53,770 字节）。桌面串行模型用桩模拟设备、命名空间及 I/O，不覆盖内核调度或真实 IRP 完成。

**证据边界。** 原录仍列旧树，仅复用双架构串行宿主对同一摘体的通过结果。未编跑新整树，无产品编链或客测结论。

- `Body.inl`：`f0e542c50a85dc9d7dae6dc38043e4b02f9cfdda0f029d547ef421b13937c822`
- `SHA256SUMS`：`d863bdf72098e09155258ba85550d834d27e28e77681490d89c444af7e8761b1`
- `commands.json`：`4886f110e41147e049c8d3d5fb64fa113e02cd5f25dc2d7894689ad4f617cea9`

ReactOS FltMgr 的 `Dispatch.c`、`Filter.c`、`Volume.c`（Ged Murphy）、`VolumeName.c`、`fltmgr.spec`、`fltmgrint.h` 沿用 GPL，见 COPYING。`fltkernel.h`（Amine Khaldi）属公有领域。`RoutineAddress.c.in` 保留 © 2026 Kundows contributors 及 MIT 许可。修改：Kundows contributors，2026-12-22。
