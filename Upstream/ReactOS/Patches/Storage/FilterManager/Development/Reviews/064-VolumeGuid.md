# 独立验收 · VolumeGuidR2 · FltGetVolumeGuidName @179

**准入意见：可用原件接入拟第 64 层，限 MSVC i386 / amd64 开发源码。** 四种前像均完成严格正放、逆放、再放。完整组合只增一个具名导出，旧序号均保留。范围限普通调用、已发布的既有本地 FastFAT 磁盘卷、此树 MountMgr 所报的在线 NT GUID 链接。前四件只作组合前像；本审不替它们签收。

```text
origin        VolumeGuidR2/VolumeGuidR2.patch
sha256        451e955f9e45fcff6f6b97e37dca00c57f2f9f3bea514fe574eab0d982ca35e5
SHA256SUMS    f5e80f143ea62cfb4e5e86b54cad80292249a8fed8e3150f546e6ddb6c1fe5f4
before_tree   831ea88bae67d7b0f24b9a419be82446e9eab71a
after_tree    81f87b5e2f77311fc599fa256f5b906974e15604
inverse_tree  831ea88bae67d7b0f24b9a419be82446e9eab71a
reapply_tree  81f87b5e2f77311fc599fa256f5b906974e15604
```

## 前像与原件可接性

`IntegratedManagementR2/SHA256SUMS` SHA-256 `0307ae83c54c0773d9dd4b1f50dcf75b9b8d2d05a0ed4cc29d19de258fe0d291`，逐件 102/102；本件清单 7/7。固定主库 `bcfeceb2b8d2def8737bce9ffb3c7e93756b2589` 的 ReactOS gitlink 为 `4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6`，pin 树 `4235676edbfe14f665fbb72c5ad712d55e123d9f`。Git 2.50.1.windows.1，临时独立库、索引及八文件投影，原对象库只读。按封签 `layers.json` 从 pin 逐层 `apply --cached`，核各件 SHA-256、字节数和每步 `write-tree`，59/59 到 `a9771402d68c3ec3cb10eff3c4c5ef7cb35186a4`。

| 顺序 | 输入（相对 FilterManager-Completion） | 原 SHA-256 | 实放后树 |
|---|---|---|---|
| M · 60 | `MultiContextsR2/MultiContextsR2.patch` | `34283b746851646e5520429abe736bdf44e138e9c5bcb3fd4afe29a160681bee` | `75c8845e0ae4dcc963eacdb610c8bc52055d9c20` |
| P · 61 | `ParseFileNameR2/ParseFileName.patch` | `7eff980f93229b1f8ee2254876f6db4dc1a93dbb70854618cd37ba011ca6ddbf` | `fad230d327a00e18b0c78ecfe4652a33e1ff5fa3` |
| S · 62 | `SetupDependenciesR2/SetupDependenciesR2.diff` | `5ebe250b5f44c8d0ce5d44e33a6256b963c006837db458873cbffb3ba2267524` | `c8fbd31ad7776ee0fa9f929087249a5f2fee7fe8` |
| R · 63 | `ResourcePoolR2/ResourcePoolR2.patch` | `9a4455a5c80d6c38a1e7c163c3e38ae40a33f5a3038cd7560e4ecc285c03d854` | `831ea88bae67d7b0f24b9a419be82446e9eab71a` |

自第 59 层按原 `.gitattributes` 落盘。M、P、各入选后缀及本件均逐次 `git apply --index --whitespace=error-all --check` 后实放；本件再用相同条件 `-R` 逆放、正向重放，每步核完整树和实文件字节。无三方合并、上下文放宽、空白修正或改件。其余三组实测如下：

```text
MPR（省 Setup，拟第 63 层）
before_tree   43ed4bcd723e5aea683afbead588cef53ea21864
after_tree    ba4c17637b150df1f8599fc3fbd26f8e0b723435
inverse_tree  43ed4bcd723e5aea683afbead588cef53ea21864
reapply_tree  ba4c17637b150df1f8599fc3fbd26f8e0b723435

MPS（省 ResourcePool，拟第 63 层）
before_tree   c8fbd31ad7776ee0fa9f929087249a5f2fee7fe8
after_tree    ad99566fc99a724cbfb383559856d8f572f9fbe2
inverse_tree  c8fbd31ad7776ee0fa9f929087249a5f2fee7fe8
reapply_tree  ad99566fc99a724cbfb383559856d8f572f9fbe2

MP（两者均省，拟第 62 层）
before_tree   fad230d327a00e18b0c78ecfe4652a33e1ff5fa3
after_tree    1f34e4c2cadfb1b81a92cee4351a5c766cfa2177
inverse_tree  fad230d327a00e18b0c78ecfe4652a33e1ff5fa3
reapply_tree  1f34e4c2cadfb1b81a92cee4351a5c766cfa2177
```

**封装时保留原 SHA，树取对应实测行。** 原 `fields.json` 是第 53 层 `d0722da4d6a00851faff516a13f4b61ca2654031` → `5661d5e18be88983a14170206611576e026bef9a` 的独放记录。四组均只改 `drivers/filters/fltmgr/{VolumeName.c,fltmgr.spec}`。C 文件 blob 均为 `40fb54c39be22834a3e9667e92388c777980031d` → `cc8eb19943dcf53bbd9a9150f97c2693501b2874`；spec 原片段完整匹配，含 R 时正放平移 +11 行，实际 `b73c47a7227d52ff9eb5f8bf54580a365257527f` → `d000a1e3f846af639430caa9b1542ae7dcbe0e51`，无 R 时 +5 行，实际 `2dec2eb4faf968b0c131a28d3dc051ac32e4a571` → `0d3cba495c9e5f8f063ac14fc7bf51a075ccec9c`。重生 full-index diff 的 spec 索引与行号已不同，不能以重生件替换原件。沿用原署名 Kundows contributors, 2026；GPL，见 ReactOS COPYING。

## 名称与输出契约

- [Learn：FltGetVolumeGuidName](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltgetvolumeguidname) 与 WDK 10.0.19041.0 `km/fltKernel.h:4331–4339`：`NTSTATUS FLTAPI (PFLT_VOLUME, PUNICODE_STRING, PULONG)`，第二参 `_Inout_opt_`，第三参 `_Out_opt_`，卷必需；第二参空时第三参必填。项目 `sdk/include/ddk/fltkernel.h:1745–1752` 的 `_Out_` 标注较窄，类型相同；实现按 WDK 允许探长，项目头仍有静态注解差异。
- 格式为 `\??\Volume{xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx}`，无尾斜杠。`mountmgr/symlink.c:48,399–444` 的前缀 10 WCHAR，加带花括号的 GUID 38 WCHAR。WDK `km/mountmgr.h:176–194,253–263`、项目 `ddk/mountmgr.h:81–88,156–159` 区分 NT 名 96 B 与带单尾 `\` 的 98 B。`VolumeName.c:309–326` 只接受这两类，另用 [RtlGUIDFromString](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nf-wdm-rtlguidfromstring) 校验 76 B 花括号段（`sdk/lib/rtl/unicode.c:1606` 校验十六进制），取原拼写前 48 WCHAR。拒绝 Win32 `\\?\`、盘符、坏十六进制、双尾斜杠或计入长度的 NUL。
- [UNICODE_STRING](https://learn.microsoft.com/en-us/windows/win32/api/ntdef/ns-ntdef-_unicode_string) 以字节计长，Length 不含终止符；[MountMgr 返回名](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/mountmgr/ns-mountmgr-_mountmgr_mount_point) 本身不带 NUL。故此实现 `Length = BufferSizeNeeded = 96`，不把头、可选 NUL 或尾斜杠计入。Learn 未单列固定数值或强制终止符；下表为契约推导与实测行为，并非 Windows 实机观测。

| 有效卷且查得在线名并通过复核 | 状态 | 输出 |
|---|---|---|
| 空结构指针探长、Buffer 空或 MaximumLength < 96 | `STATUS_BUFFER_TOO_SMALL` | 有所需指针则写 96；有结构则 Length=0，缓冲区不动 |
| MaximumLength = 96 / 97 | `STATUS_SUCCESS` | 写 96 B，无 NUL；第 97 字节不动 |
| MaximumLength ≥ 98 | `STATUS_SUCCESS` | 写 96 B，另补一个 WCHAR NUL，Length 仍为 96 |

`VolumeName.c:407–448` 保留 Buffer、MaximumLength，允许有结构而省略所需指针。空卷或两输出均空为 `STATUS_INVALID_PARAMETER`；网络、远端、无盘或非磁盘为 `STATUS_INVALID_DEVICE_REQUEST`；非 FAT、挂载中、待 setup 通知或不合格绑定为 `STATUS_NOT_SUPPORTED`。失列、同名异对象、无在线 GUID 为 `STATUS_FLT_VOLUME_NOT_FOUND`；退役、VPB 失配或 rundown 拒绝可为 `STATUS_FLT_DELETING_OBJECT`。可用的 Length 和所需值入口清零，只有查得且复核通过才报 96；探长也会失败，不凭格式预报成功。

## MountMgr 实际数据流与大小

1. **按盘名关联，按链接取值。** `DiskLifecycle.c:1163–1201` 保存 `FltpGetObjectName(Disk)`（`Object.c:418–474` 用 `ObQueryNameString`）。`drivers/storage/partmgr/partition.c:31,46–52,89,900–923` 用同一 `\Device\HarddiskVolumeN` 创建设备并回答 `IOCTL_MOUNTDEV_QUERY_DEVICE_NAME`。`drivers/storage/mountmgr/mountmgr.c:413–459,904–944,1176–1227,1289` 将返回名存入 `DeviceInformation->DeviceName`，链接另存 `SymlinkInformation->Name`。全长忽略大小写比对第一字段，返回首个合格的 `SymbolicLinkName`。UniqueId 为不透明字节（普通 MBR 12 B、GPT 24 B，`partition.c:946–981`），不拿它、分区 GUID、卷对象 ID 或文件系统设备名当结果。
2. **在线含义限此 pin。** `symlink.c:754–788` 可只置 `Online=FALSE`；`point.c:389–442` 中同一设备的各行共享盘名和 ID 数据，离线行仍带盘名和链接，但 ID 偏移和长度都清零。实现跳过 `UniqueIdLength==0`，非零须验界。它取的是 MountMgr 当次内存表的在线标记，不探测符号链接能否实际打开，也不保证跨查询持续在线或多个别名的永久顺序。
3. **查询不促挂。** 仅用 [IoGetDeviceObjectPointer](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nf-wdm-iogetdeviceobjectpointer) 以 `FILE_READ_ATTRIBUTES` 打开 `\Device\MountPointManager` 控制设备，发 24 B 零三元组 [IOCTL_MOUNTMGR_QUERY_POINTS](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/mountmgr/ni-mountmgr-ioctl_mountmgr_query_points)（`0x006d0008`、METHOD_BUFFERED、FILE_ANY_ACCESS、非 Internal）。`mountmgr.c:1562–1585,1718–1724`、`device.c:1677–1813,2682–2696,2782–2795`：在 DeviceLock 下走 `QueryPointsFromMemory(..., NULL, NULL)`，`point.c:252–268` 跳过按名 `QueryDeviceInformation` 的重新打开。没有开目标卷、根目录、解析盘符、促挂、分配链接、写库或重扫请求。既有 `FltGetVolumeFromName` 的打开路径不在调用链。
4. **32 与 8 各有用途。** 两套头双架构实测 `MOUNTMGR_MOUNT_POINT` 24 B，链接/ID/设备名的偏移与长度成员位置分别 0/4、8/12、16/20；WDK 显式 Reserved 对应项目填充。容器 `sizeof=32`，首行 `FIELD_OFFSET=8`。`point.c:299–308,335–359` 实算 `32 + 24×链接数 + Σ每设备(盘名+ID) + Σ链接名`，含一行额外空间，空表 32；成功 `Information=Size`，溢出 `Information=32`、`Size` 报总需求。解析按容器起点的字节偏移，先以 `(Size-8)/24` 限行数，再以 `8+24×N` 作最低数据界；按 `offset≤Size && length≤Size-offset` 验三个字段，宽串偏移与长度须偶。允许共享与空隙，不要求数据紧贴行表。只检查扫描到的非零 ID 行；此前不相关在线行若格式越界也可使整次返回 `STATUS_DATA_ERROR`。
5. **增长有界。** `VolumeName.c:334–386` 从 PAGE_SIZE=4096 起，成功或溢出均核 IOSB 状态一致、`32≤Information≤容量`；成功还要 `Size==Information`。短报、计数/范围错误或异常成功码为 `STATUS_DATA_ERROR`。仅 `STATUS_BUFFER_OVERFLOW` 且总需求严格增长至多 1 MiB 才重分配，否则 `STATUS_INVALID_BUFFER_SIZE`；共三次仍增长为 `STATUS_RETRY`。上限针对整张查询表，非单卷配额或总池耗上限。其它下层错误透传。

## 调用、等待和引用

- 调用方全程持有效卷，普通可等待线程，PASSIVE_LEVEL、特殊内核 APC 可用、无顶层 IRP。`KeAreAllApcsDisabled` 检查特殊 APC/IRQL（`ntoskrnl/ke/apc.c:985`），与 [IoGetTopLevelIrp](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/ntifs/nf-ntifs-iogettoplevelirp) 门禁失败返回 `STATUS_INVALID_DEVICE_STATE`。入口可分页，门禁不是高 IRQL 调用许可。Learn 明禁挂载前/后回调，Vista 前也不能从 InstanceSetup 调用；MountMgr 可已持锁。这是调用方约束，状态位和顶层 IRP 不能检测所有回调或锁重入。
- `VolumeName.c:238–265,427–441` 先查、成功查询并放掉控制文件后再查，第二次通过才给出长度或复制。`Filter.c:267` 的 FrameZero，`Volume.c:198–270` 在临界区、卷表共享锁下匹配，VPB 自旋锁下核当前 RealDevice/文件系统 DO、MOUNTED 且非 REMOVE_PENDING/RAW、未 Detaching/Draining，取临时卷 rundown。`Object.c:41–79,387–397` 与 `DiskLifecycle.c:1273–1312` 对应退役等待。成功借到哪个 `Published` 就归还哪个，含同名替代和后续拒绝；不消费调用方引用，不跨 I/O 持临时卷引用、表锁、自旋锁或借用的 VPB。
- OFF 检 `IsFastFatVolume && !DiskSawMount`；ON 在释放卷表锁后另持 `FilterListLock` 共享，`DiskLifecycle.c:1097–1112,1663,1685–1702` 还核 `DiskPublished`、owner、storage、Fs/下接对象，排除已入表但仍 Publishing 的窗口。两次校验是两个时点的当前卷与挂载对检查，不锁定同一 VPB 地址，不提供跨 MountMgr/卷表的原子快照。
- [IoBuildDeviceIoControlRequest](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nf-wdm-iobuilddeviceiocontrolrequest) 每轮新建事件和 IOSB。仅 PENDING 时以 [KeWaitForSingleObject](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nf-wdm-kewaitforsingleobject)（Executive、KernelMode、不可警醒、无超时）等终态再取 `Iosb.Status`，三次上限不限制每次等待时长。`ntoskrnl/io/iomgr/irp.c:328–395,913–985,1076–1084` 的缓冲完成允许非 NT_ERROR 的 OVERFLOW 回传表头，IOSB 先于事件。I/O 管理器释放已发送 IRP；每轮释放带标记 PagedPool，建 IRP 失败也释放，池或 IRP 不足报 `STATUS_INSUFFICIENT_RESOURCES`。打开成功后一份文件引用覆盖所有轮次，查询后成功失败均 `ObDereferenceObject(File)`，无独立设备引用待还（`iomgr/device.c:342–389`）。

## 实编 ABI、NT 5.2 与同源验证

主组合前后实编 `VolumeName.c`，MSVC 19.52.37029 `/TC /W3 /WX /O1`、`_WIN32_WINNT=0x502`、`NTDDI_VERSION=0x05020100`、Native OFF/ON。另用项目头和 WDK 各编函数指针与布局断言。用组合树 `spec2def`（源码 blob `2a648f4245ac400ac780bf8c417b4d9ca31b8932`）的 `--ms` 生成 DEF 及 0x502 导入库，核 COFF、库成员、链接只读检查用的无入口消费者并查导入表。

| 架构 | 实单元定义 = 两头引用 = 两库函数符号 | 两库导入指针 | UNICODE_STRING |
|---|---|---|---|
| i386 `014c` | `_FltGetVolumeGuidName@12` | `__imp__FltGetVolumeGuidName@12` | 8 B |
| amd64 `8664` | `FltGetVolumeGuidName` | `__imp_FltGetVolumeGuidName` | 16 B |

两库消费者均按名导入 `fltmgr.sys!FltGetVolumeGuidName`。`FLTAPI=NTAPI`，三个指针，NTSTATUS/ULONG 4 B，WCHAR 2 B。`@179` 是项目导出号，非 Windows 序号承诺。两架构 DEF 去掉 `@136` 后新增的 `FltGetVolumeGuidName @179` 即逐行还原；序号唯一，`@167` 仍空，`@172–178`、`@180` 与已入选 `@181–185` 保留。

| spec 组合 | 默认 0x502 | 0x600（另含 @69–71） |
|---|---|---|
| MPSR / MPR | 89 → 90 | 92 → 93 |
| MPS / MP | 84 → 85 | 87 → 88 |

完整组合两架构 0x502 DEF SHA-256 均为 `f11b31d9dbf03252d83cc4f59d4dd5ab82230bd16f20c641ff57f90408f50abc` → `cf05f6d8225ea9c66c982b41b6318c06d5cf52a0cd1c9438bb64da37864daf94`。原证据的 76 → 77 不适用于组合。

**NT 5.2 边界是 WS03 SP1。** `fltmgr/CMakeLists.txt:26,36–40` 已列实单元、ntoskrnl/hal 和 WS03SP1。WDK `fltKernel.h:37–40` 的基线及 `wdm.h:22530–22538`、项目 `xdk/kefuncs.h:943–963` 的 [KeAreAllApcsDisabled](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nf-wdm-keareallapcsdisabled) 门槛一致，不外推到 5.2 RTM。逐一比对新增 `__imp_` 与 0x502 ntoskrnl/hal 的 spec2def 修饰桩及 WDK 库：i386 OFF/ON 11/15、amd64 10/14，均命中。共用池分配/释放、IoBuildDeviceIoControlRequest、IoGetDeviceObjectPointer、IoGetTopLevelIrp、IofCallDriver、事件初始化/等待、RtlEqualUnicodeString、RtlGUIDFromString；i386 另有 HAL KeGetCurrentIrql。ON 增临界区进出与共享资源取还；KeAreAllApcsDisabled、ObfDereferenceObject 为原单元已有。FltpDiskFrame、ON 的 FltpCheckDirectoryVolume/FilterListLock 均有树内定义。未见新增 Vista 专用依赖。

**离线复核。** 取封件 `proof/Verify.py` 的头生成和源码截取逻辑，以本次组合树取材，独立驱动编译、断言和比对。`guid.inc` 为后像完整新增段，SHA-256 `50a7ed35be2166e3f9cf0edfcb45fed7f3ac5951765ddc65a2907eb21b7e7d6b`；`pin.inc` 含实际 MountMgr 查询/填表、RTL 解析、卷查找、引用与 Native 复核，SHA-256 `056dfe1f62c25ca96b6c630925b1f53039c994b93fd41837b16d8c11585bb477`。均与封件相同。宿主程序仅导入 KERNEL32.dll，设备、IRP 完成、等待、锁及 rundown 底层为模拟。

| 每架构 | OFF | ON | 两架构 stdout（LF）SHA-256，依次 OFF / ON |
|---|---:|---:|---|
| 封件 Probe.c 逐行复现 | 51 | 53 | `495feefa8d49e0d272ef44bc6669b8a32f991e0a0051d592d256f825093d9885` / `04aced3864298a933b8f2ae196b5b0474808f40679c4fd8fd8ada023d4f74548` |
| 独审补充夹具，同一对源码段 | 29 | 31 | `9d179c375af3f7e1d73f17ff05332091af79449ebd525b6c3aed864013fce1a4` / `5536fd80e78457da1bee31b4ba5fc468d3e10ff8c6abbd09729e4eadd470b7fa` |

补测含 0/1/99/65535 容量及哨兵、先离线后在线、双在线、24 B ID、额外分隔符和计入 NUL；由真实填表函数生成 4096、4098、1048576、1048578 B 总表，分别一次成功、两次成功、两次成功、一次拒绝。另测二次分配失败、IOSB 不符、挂起期间同名替换（探长和短缓冲皆不报 96）、放文件时撤列、第二次借用失败、RAW/分离及 ON 换 owner/关闭。逐笔核借还对象相同、发请求和等候时零临时卷借用，退出无遗留池、文件、锁或借用。

**限制。** Native 默认 OFF，`DiskSource.c:41–68` 依赖 `DiscoverDisk`，该组合未见 OFF 提供者赋值；模拟发布行不证明默认配置能枚举出卷。ON 依赖同树同开关的内核、导入库、私有头与 FltMgr，沿用 `NativeVolume.c:53–85`、`iomgr/file.c:3237–3309` 的既有固定本地分区准入。本审止于上述源码、单元、导入与离线状态模拟；未作整驱动、实际卷、内核调度并发或 Windows 系统行为签收。
