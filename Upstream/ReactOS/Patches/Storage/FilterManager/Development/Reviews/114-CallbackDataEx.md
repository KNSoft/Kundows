# 第 114 层独立静审：回调数据与可选 IRP 预分配

**通过，准接新 113-FileVolumeQuery**　2026-12-28，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。只审分配、复用和释放空闲回调数据（CBD）的路径

- `CallbackDataEx.patch` SHA-256：`eb20cddc63b9ab494a9c3c909385d2320c074d57a2bd90d53bf25ad48ed6883b`
- 113 前树：`d8c1c18ca08978b6a752d22a83e63968aeba00bf`
- 114 后树：`bfbaf7bb5b709e94a26af2e6a33aade05ef7b343`

`CallbackDataEx.patch` 与 `fm114-cbdex-972d` 原件逐字节相同，6,305 字节，3 文件 7 块，+82/−7。完整树号据主核，112 起点为 `926c58d6021117d6e6b44124af7b2e85177e2744`

**前像与正逆核对**　核 `fm112-rlout-2b65` 清单、检查及回执和 `fa112-952b/package/report.json`。逐件核对 i386 489 份、AMD64 454 份 `src`，各有 75 份可与包记录交叉核对。两架构分别在内存顺套新、旧 113 各接 114，每链 4 路径 5 节 10 块，零偏移，前后 blob 均符，逐层逆套还原原字节

宿主用旧 `fm113-fsquery-072b`。新 `fm113-fsquery2-77cb` 仅补丁第 2、61 行不同：`InstanceContext.c` 后像 `841123bf563c` → `8cb2e634654f`，`union` → `union DECLSPEC_ALIGN(8)`。`fltmgr.spec` 节逐字节相同，两链 113 后像均为 `96637e5c130a`；接 114 后仍仅该联合体对齐不同

**导出与 ABI**　路径均在 `drivers/filters/fltmgr`，公头未改

- `fltmgr.spec`（`96637e5c130a` → `1723da4ee4c4`）保留 @209–211 和 @216，追加 `217 stdcall -version=0x600+ FltAllocateCallbackDataEx(ptr ptr long ptr)`。按 spec2def 规则静算 113→114：`0x502` 111→111 项，`0x600` 123→124 项；无重名、重号或旧序号漂移。`RoutineAddress.cmake` 从筛选后的 DEF 按名称排序，只有后者增加查址项
- `RoutineAddress.c.in`（`f9edc1cff518` → `660c5a92849a`）第 63–75 行补私有声明。`CMakeLists.txt:33–54` 指定 WS03 SP1，生成单元跳过驱动 PCH。`fltkernel.h:43,464–467,2825–2835` 在 Win7 起公开类型、常量和原型；WS03 SP1、Vista 由两个单元各在 `!FLT_MGR_WIN7` 下补 `ULONG` 类型，实现另补位 0 常量。与 WDK 22621/26100 相符
- `NTSTATUS FLTAPI` 四参依次为实例、可选文件对象、32 位 Flags、必写 CBD 输出指针。宿主 OBJ 核得 i386 `_FltAllocateCallbackDataEx@16`、AMD64 无修饰名。分配和复用最高 `APC_LEVEL`，释放最高 `DISPATCH_LEVEL`。112 双架构 `libntoskrnl.lib` 均有 `IoAllocateIrp`、`IoReuseIrp`、`IoFreeIrp` 导入对象，未见 `IoAllocateIrpEx`

**私有 IRP**　`CreateOwner.c`（`a1346117030c` → `d7212ce1ee73`），第 216–373 行

1. 先清空输出，再 `PAGED_CODE()`。旧入口以 Flags=0 转调。只看 `FLT_ALLOCATE_CALLBACK_DATA_PREALLOCATE_ALL_MEMORY`（位 0），其余位忽略。未置位沿用普通分配，实例非空是调用前提，仅有断言；置位且 `FLTMGR_NATIVE_FAT_VOLUME` 未定义（OFF）立即返回 `STATUS_NOT_SUPPORTED`
2. ON 且置位：实例为空或缺实例类型位返回 `STATUS_INVALID_PARAMETER`；缺卷、帧设备或 `StackSize` 不在 1–126 返回 `STATUS_INVALID_DEVICE_STATE`。调用方须在 CBD 生存期维持实例及所传文件对象有效，本片不增减引用。`DiskLifecycle.c:121–141,455–489,1148–1158,1225–1226,1309–1313` 可追到实例持卷、卷持帧设备及逆序归还。类型位检查不判定挂载或拆卸状态
3. 先 `IoAllocateIrp(StackSize, FALSE)`，再取 `NonPagedPool` 的 `ciMF` 块。任一步失败返回 `STATUS_INSUFFICIENT_RESOURCES`，第二步失败先归还 IRP。私有 `OwnedIrp` 仅见于本文件；按 i386/AMD64 顺序，其偏移为 `0x64/0xB8`，私有块大小 `0x68/0xC0`，公开 CBD 大小仍为 `0x2C/0x58`。初始化后才发布，`Query` 为空，公开 Flags 为 `0x00010001`，`KernelMode`，IOPB 两目标为空
4. 仅分配方独占交回自己的空闲 CBD。两入口先用 `FltpFreeCallbackDataMdlChain` 处理当前可解码槽中的自有 MDL 链，按锁定位解锁、逐项释放并清槽。复用对自有 IRP 调 `IoReuseIrp(..., STATUS_SUCCESS)`，再重置 IOPB 与 CBD，保留私有指针；释放先 `IoFreeIrp` 再还池。无借入、换槽遗留或在途链处理

**栈深**　单独静核 `I:\kw96s31\src\ntoskrnl\io\iomgr\irp.c:647–732,1698–1773,1886–1907,2003–2025`（SHA-256 `bf3a834f936e35e6b5017aeaac75023c65547a0045bd940158f8a4fdae030489`）。有符号字节 `CurrentLocation = StackSize + 1`，故排除 127；126 层 `IoSizeOfIrp` 为 4,648/9,280 字节，均在 `USHORT` 内。复用按原大小和深度重建并保留分配标志。内核对 2–7 层按 8 层容量分配，逻辑深度不变；宿主桩按请求深度计大小，本片不读取包大小

**Windows 静态对照（据主核）**　AMD64 `fltMgr.sys` 10.0.26100.9974，SHA-256 `5afe3647c4903af4f5d49cad57ee89bb136ab8f44d10db81fa95f85600e85dd8`。`FltAllocateCallbackDataEx`（#11，RVA `0x13710`）可经 `IoAllocateIrpEx` 预分配，失败回滚；`FltReuseCallbackData`（`0x18AF0`）、`FltFreeCallbackData`（`0x7720`）涉及 `FltpFreeCallbackDataMdlChain`、自有标志 `0x01000000` 及相应的 IRP 复用或释放。本片以非空 `OwnedIrp` 表示所有权，不写入公开 Flags；仅保留空闲 IRP，不保证后续低内存 I/O 成功，未实现发送、完成或生成 I/O 回调

**既有宿主实录**　核 `fm114-hout-5d2b` 清单 37/37、46 项输入和 20 项工具及库，`fm114-hlog-5d2b/host` 外录参数及目录吻合，退出 0、双流空。四组构建和运行共 8 条命令，前后摘要一致，均退出 0；仅构建 stdout 为 `Cases.c\r\n`。按 `Cases.c:46–78` 从两架构新链各重取 `Layout.inl` 147 段（1,223 行，35,543 字节）、`Body.inl` 9 段（549 行，18,841 字节），逐段范围与摘要吻合，两文件及 `Cases.c` 与四组构建输入逐字节相同。摘体不含 `InstanceContext.c`，可复用相同模型的结果

每架构遍历 256 种栈深字节、标志组合和 11 种 IOPB 视图。OFF 共 648 次分配调用，302 次拒绝，342 次成功并释放，382 次复用，无 IRP 分配；ON 共 681 次，529 次成功并释放，591 次复用，IRP 尝试 190 次、获还各 187 次（含 3 次回滚）、复用 208 次。宿主用 `NTDDI_WIN11_GE` 公头分支和桌面桩，未运行 WS03 补声明路径、真实内核分配或并发拆卸。未编跑新整树，未实链或客测

**关键 SHA-256**

- `fm112-rlout-2b65/SHA256SUMS`：`a12248ff011a3340be6beee6c6e89f93ef637384cc4a9e1e595cb919706807f2`
- `fa112-952b/package/report.json`：`8c8a796fafb7f14cae1d6612a46b3c031f4f393c229b1a393875cdfcf18eb013`
- 旧、新 `FileVolumeQuery.patch`：`832aa8f6fc2eeedcab03317a9bd39d5a4809670314077cc269a759d0d4665baa`、`055033a6663c0089bc4f7a54948b16859a799dfa17ba66f93fa22241ccd59a1a`
- `fm114-hout-5d2b/SHA256SUMS`：`c56d375ee006c92908997e35b75f6d4cc33a248b71a34a13b253c2f4d5567e33`
- `commands.json`：`58340a2defab0925ecf0be148c7799e143c0cee353a5a660f5d5ed7b54ceec34`
- `fm114-host-88ae/Host.py`：`5047b418df502a1772db9845efffbd747093872dc612e9d102bd13c6ec22d45e`
- `fm114-cases-d902/Cases.c`：`329edd813ef68fe2da6df8cb74596afaa81a400e1c75bcee5f08080e64eeb606`
- `Layout.inl`：`1360c10fcd1859a3d3bb339ce759f46141a40c40bdc8512ecec50b889aa70473`
- `Body.inl`：`0e91cf20a653fc862486e706ded28e4bf2e744d5e6c761dcea6561b156895587`

**署名与许可**　`CreateOwner.c/.h`、`RoutineAddress.c.in`、`Cases.c` © 2026 Kundows contributors，MIT；保留 `Modules/FilterManager/Dispatcher/src/dispatcher.c` 的 MIT 改编说明、原许可和历次修改通知。2026-12-22 的生成 CBD 生命周期由 Kundows contributors 于 2026-12-28 扩展私有 IRP、声明和导出。`Host.py` 沿用 MIT。ReactOS `fltmgr.spec`、摘体 `Misc.c`（Ged Murphy，gedmurphy@reactos.org）和对照 `irp.c`（Alex Ionescu、Gunnar Dalsnes、Filip Navara、Pierre Schweitzer）沿用 GPL，见顶层 COPYING。DDK/PSDK 公有领域声明及 Amine Khaldi、Timo Kreuzer、Casper S. Hornstrup 署名保留；打包对齐头 © 2017 Colin Finck，CC0-1.0
