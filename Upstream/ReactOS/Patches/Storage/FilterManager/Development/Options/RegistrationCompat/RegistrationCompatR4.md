# RegistrationCompatR4 独审 · 2026-12-15

**通过，可作为第 70 层的独立开发源码后继封装。** 只在下列前树应用一次；`Passive202R4`、`RegistrationSdkR4` 及其公头前身只供比对，不作父层或叠加项。原交 `--host` 退 **0**，同树桌面配对 **20/20**。签署范围为 i386、AMD64 的被动登记。

## 产品与来源

```text
ReactOS pin                     4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6
before_tree / inverse           a625574ba4f6af25b437f12b0eedde3b9d7286fa
after_tree / reapply            ad5d348f5ad407c3e241f0f9aaf4b9d1c6086c79
SHA-256
IntegratedNativeR4/SHA256SUMS   18317ff6e778fa071bf13247fbf49eff567541787aa33018b3ffaed38cd879d6  137/137
RegistrationCompatR4/SHA256SUMS 7a3994f6e4d4dbbdc535d3d123cf667d5e7ef128e1c28f2ca95465475dc4985c  9/9
RegistrationCompatR4.patch      2b747f465959afd5429ddc6920723528b4eb658e38f5ccde1f28f0f8b0194ec6  7,091 B
layer-fields.json               fd165803f071790c983e63151837aedd894284044b615d2c5299da1c8b02b5c9
proof/Verify.py                 10e5cb3136e60b4a23bf40f822a13ba89fe69951ba27595e5ee9bbc730bfcf41
```

私有 Git 自 pin 分别重放正式 70 层和 Series 18+010，均到前树，逐层逆退均回 `4235676edbfe14f665fbb72c5ad712d55e123d9f`。候选在 `--cached` 和 Windows CRLF 投影 `--index` 各严格预检、实放正逆正，逐次核全树 29,566 项；双向 `diff --check` 通过，full-index 补丁重生相同。另从前树分索引还原 `SourceUpdatesR4/Passive202` 和 `RegistrationSdk`，核各自封件、独审及全树。仅以下三项有差，均 100644，后像与对应选件逐字节相同：

| 路径 | 增/删 | 后像 SHA-256 |
|---|---:|---|
| `drivers/filters/fltmgr/Filter.c` | 19/5 | `49f02e735d2812619d519e5885354667828133d1e853fd46dc2500369b92b431` |
| `sdk/include/ddk/fltkernel.h` | 15/3 | `1d6183e9d7f86489de6fcf612dd3ad35858fb8587fc285e4c1a9e8d701d9a079` |
| `sdk/include/xdk/iotypes.h` | 9/0 | `38b820e67a5c338497b43d991d08f4aa7b7c0d2c753df865d1a6332193321e02` |

保留 Ged Murphy 的 GPL 与 Kundows 修改署名；DDK Amine Khaldi、XDK 响应随 `ntifs.template.h` 的 Amine Khaldi、Timo Kreuzer 公有领域声明。新增 SDK、封装及夹具为 Kundows contributors 2026 MIT。两份许可与基线一致。只读对照 WDK 26100/28000：Win8 起才有 Section 槽，原型 `NTSTATUS FLTAPI (PFLT_INSTANCE, PFLT_CONTEXT, PFLT_CALLBACK_DATA)`；保留不透明 `PKTRANSACTION`，C4200 的 push/pop 限 MSVC C++ 响应结构。

## 原测及跨翻译单元核验

原目录 `RegistrationCompatR4`：`python -IB proof/Verify.py` 退 **0**；`python -IB .\proof\Verify.py --host` 退 **0**，两次 stderr 均空。`Verify.py:185–194` 原流程仅在私有 `Host202.c` 应用已封 `Passive202RunR4/Fixture.diff` 的页界函数改名，核到唯一变化 `FreePage` → `P202FreeGuardPage`。本次无失败、无另修夹具。

- 原测私有索引与独立树相同。按路径及 Git blob 重算投影 278 项、5,268,780 B，核 28 项源码绑定、6 项内存边界及 6 项 proof 输入。每架构以该树 `hpp` 展开六头，`mc` 生成 `bugcodes.h`，七头两架构逐字节同。实用链含项目 `fltkernel.h`、生成的 `ntifs.h/ntddk.h/wdm.h`、`ntdef.h` 和 `bugcodes.h`。登记/客户各 57/58 个唯一路径，仅差 `Pair.h`；完整 Filter OFF/ON 各 89/90，Host 各 101/104，均无外部 SDK 头混入。
- MSVC 19.52.37029 Hostx64，先 i386 后 AMD64，每架构先 OFF 后 ON。逐条核 `commands.jsonl` 的命令、目录、退码和原日志哈希，各 **64/64 退 0**。独立完整 `Filter.c` `/TC /X /WX /RTC1` 四份均实编，仅作对象核验。实际链接的四份 `*-ws03.obj` 通过 `MultiBoundary.h` 各包含同一完整 `Filter.c` 一次及完整 `Context.c`、`InstanceContext.c`、`DiskLifecycle.c`；另核卸载等源码片段。模拟执行体、配置和内存。
- 独立读 10 个 `record-*.obj` 的只读登记及全字段偏移：指针对齐 4/8，Size、Version 后全零，无登记重定位。仅 0203 的四份 `R4SlotAddress` 指向登记 +56/104。10 个 `client-*.obj` 对 `R4Registration`、`FltRegisterFilter`、`FltUnregisterFilter`、`FltAllocateContext`、`FltReleaseContext` 均有未决引用。20 份 MAP 与 PE 逐格核实：登记来自 record，调用来自 client，四 DDI 来自相应 WS03，页界来自 pages；核关键函数代码及 2,484 处重定位目标。仅导入 kernel32、ntdll。

## 调用矩阵与裁定

固定 WS03 SP1 接收端 `05020100`，本地前缀 48/88 B。退码列依次为各架构 Native FAT **OFF / ON** 的进程原退码；每格编译、链接均退 0。

| 项目客户 NTDDI | 版本 | 字节 i386/AMD64 | 每进程前置拒绝 | i386 退码 | AMD64 退码 |
|---|---|---:|---:|---:|---:|
| WS03SP1 `05020100` | 0200 | 48/88 | 517 | 0/0 | 0/0 |
| VISTA `06000000` | 0202 | 56/104 | 525 | 0/0 | 0/0 |
| WIN7 `06010000` | 0202 | 56/104 | 525 | 0/0 | 0/0 |
| WIN8 `06020000` | 0203 | 60/112 | 526 | 0/0 | 0/0 |
| WINBLUE `06030000` | 0203 | 60/112 | 526 | 0/0 | 0/0 |

1. `Filter.c:75–174,328–350` 先清输出并捕获，再分配。短于前缀报 `STATUS_INVALID_PARAMETER`；其余错长、错版、Flags 2 或活动表报 `STATUS_NOT_SUPPORTED`。仅允许 Flags 0/1；仅 0200 可将仅 END 的操作表归空。0202/0203 要求操作表、三个名称回调和两/三尾槽均空，逐槽非空实拒。合计 10,476 次前置拒绝，含 255 个非 END 主码各 pre-only/post-only 共 10,200 次；输出 NULL，无池分配、配置读取或发布。
2. 四份独编和四份 Host 的捕获代码均证实 `Filter.c:121–130`：0202 从前缀后只拷 8/16 B，第三槽在本地清零；0203 拷 12/24 B。每格直接传只读登记一次、未提交页前精确放置两次，后两次登记成功即释放页，再核发布、Unload/Query 指针、服务停止开关并注销。共 60 次成功登记并注销，页末 40 次，其中 0202 为 16 次。末池块、资源均零。
3. 扩展版 OFF 拒非空上下文表（含仅 END）；ON 拒保留字段（`STATUS_FLT_INVALID_CONTEXT_REGISTRATION`）及重复行（`STATUS_NOT_SUPPORTED`）。仅 ON 有 `FltpCaptureDiskContexts` → `FltpAcceptDiskContext`。8 个扩展版 ON 进程在首笔 filter 分配时抹掉调用方卷行，仍按值登记，37 B 变长载荷逐字节为零；两个 0200 ON 进程保留 `0xa5`。10 次各清理一次。源码核到卷、实例、流、流句柄各至多一行，满四行仍须第五行 END 类型可读；本件成功实测为单卷行。`fltmgrint.h:116` 的“仅 2.03”注释已过时，两扩展版共用计数和掩码。

旧 `RegistrationCompat/Cases.c:248–250` 对精确 0202 的拒绝断言已过时；`Context203R3/Client.c:231` 则用 0203 长度配 0202。二者及旧 `Cases.inc` 均未进入本次链接。**未签** WDK 客户或 C++ 实编、其他架构或选件、完整驱动链接装载、真实设备或卷、并发、启动过滤及操作、事务或节通知分发。旧选件成绩不计入本件。

## 留证

- `RegistrationCompatRunR4/receipt.json` SHA-256 `b047de1944364473c894b55596a9ed1951a93dc138216109e9301ff3a1ab0fd6`。
- 原测 `G:\RC4-1j_47id3`，清单 `G:\vrc4-m2sooykp\host.sha256`（693 项）SHA-256 `eb4c6ed4e36d199fec5d9fa32c9ac048f96f9bf9ca38ff19539c095063c4cc3c`。
- 原命令输出、独立重放、包含链及对象核验 `G:\vrc4-m2sooykp\SHA256SUMS`（651 项）SHA-256 `90c03fadeb7ee0c22ccb3808d47da74a04dc6fdf4d42b548c70169cfb260af38`。两清单均已回读核全。

独审：OpenAI GPT-6.3 Astra。唯一 MSVC 构建槽已归还。
