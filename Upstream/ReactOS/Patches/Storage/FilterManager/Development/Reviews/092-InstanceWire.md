# 第 092 层独立静审：按过滤器或卷枚举实例

**通过，准接 091。** 2026-12-22，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `InstanceWire.patch` SHA-256：`a8aeb80b0073de94f247c1afaaf69a339014b7f3a9e9a52009ee4df09ad19f1b`
- 091 前树：`14cc69b471d113a7356519e68919b3022ec0d42c`
- 092 后树：`8088216fe20927b639ae8e8d6ec87ea65968b45e`

**本次静核。** 与 `fm90-wire2-85cd` 原片逐字节一致（三文件 24 块，23,232 字节，+199/−96）。从 `fm90-rlout-66cf` 双架构源码在内存先套 091，再正套本片，零偏移，前后 blob 及 SHA-256 均符，逆套逐字节复原。以 077 全树原录及后续变更清单重算 091→092→091，29,568 项树号均符。主核 096 合编 `fm96-rlout-197d`（`SHA256SUMS` 的 SHA-256：`96bbcfe4cfbdaaac86b48c89df74d413edaad132b0231e4edb555c2288ae226b`）两架构均含本层三文件后像。

1. **绑定与查找。** 据主核 `fltMgr.sys` 26100.9974 IDA，Type 0 绑定过滤器身份，GET_INFO 与实例游标独立；Type 2 私存卷名（`FltpInitializeVolumeCcb`，RVA `0x517E0`），每次 FIND 按名走设备（`FltEnumerateInstanceInformationByVolumeName`，RVA `0x4A5D0`）。项目 Type 0 存 QueryId，同名替换不接续。Type 2 在 CCB 尾部复制计长卷名，OPEN 和每次 FIND 均校验同步调用及用户上下文；原生卷名直查已发布表，仅 DOS 名按当次调用者设备映射解析一层链接。查行或探测所需大小后即释放卷引用；GET_INFO 拒绝 Type 2。
2. **协议与游标。** 新 DLL 同步只读打开固定管理器，Type 0/2 的 FIND 按 Windows 格式仅传 4 字节 ULONG，逐次选 Basic/Partial/Full（0–2），本层未接 Standard（3）。旧 `0x1010/0x1011` 仍在 OPEN 绑定父 ID，FIND 要求 8 字节 `{匹配的 Type, 类}`；`0x1012` 命名实例的 GET_INSTANCE_INFO 仍用 8 字节。同一文件对象并发 FIND 报忙。合法重复 First 新制先归零，旧制失败保留原位；仅成功推进，短 Next 可换类重试，公开 First 失败关柄。

**既有宿主复核。** `fm90-ipair2-c071` 下 `fm90-iplog2-9f1c/run/stdout.bin` 与 `fm90-iprun2-1f17/run/summary.json` 的 SHA-256 分别为 `fa603aa208592613591870a358abaf576703132d7e56e3504964ebe7c0eb5ebd`、`c044d67670fadbfa420b836131199d31deb93bda5b431b528830349513806ca6`。回执及退出码 83/83，配对 8/8 符合预期；按 DLL/SYS 顺序 AA、AB、BA、BB 拼接，x86、x64 各 3,511 字节、48 行，逐字节相同。

A＝083＋早版 VolumeQuery，B＝A＋InstanceWire。AA/AB 各在 OPEN 查链接 14 次，BB 改在 FIND 查 72 次。BB 缺过滤器在 OPEN 失败并保留计数，缺卷在 First 失败并清零。BA（新 DLL＋旧 SYS）不兼容：Type 0 首次 FIND 返回 `0x80070006`，Type 2 在 OPEN 返回 `0x80070032`。仅为前版进程内模型，不计作系统或正式 096 实测；初版 COFF 误拒记录另存。

**通知。** ReactOS `Dispatch.c`（Ged Murphy）和 `fltmgr_shared.h` 沿用 GPL，见 COPYING；`management.c` © 2026 Kundows contributors，MIT。三处均保留原通知并新增 Kundows contributors 2026-12-22 修改说明。
