# ADR：保留已验收的 ReactOS 控制面，把通用操作调度作为下一条实现边界

**决定（2026-12-02）：保留 ReactOS 的注册、查询与卸载控制面；通用操作调度采用[独立的 MIT C 核心](../../../../../../Modules/FilterManager/Dispatcher/README.md)。** 不另起一份系统驱动，也不把 070/080/081 和 110 的诊断分派扩展为通用分派。已经独立验收的 090/100 与这项选择无耦合。本次交付的是核心源协议、静态库和宿主测试。将来只有在适配器能保证真实请求的准入、完成和退役时，才将它编入**同一个** `fltmgr.sys`；当前系统构建没有选择它。

这里的替换对象是向既有 WDK 二进制提供 `Flt*` 的系统 **Filter Manager**。ClawSandbox 是导入它的一个外部 minifilter；再写一个 ClawSandbox 客户端、改它的 IAT/编译目标、或写一个自己挂栈的 SFilter，都不能替换提供者。

## 哪些代码、哪些客体验收

基准为 [ReactOS `4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6`][pin]（下称 P）。以下分清 **Kundows commit**、应用补丁后的 **ReactOS tree** 与介质/PE 的 **SHA-256**：

| 快照 | 源与交付身份 | 能继承的证据 |
|---|---|---|
| 专题 `work/fltmgr-compat` | `294b3788c5d219d05adbd9453cc8e9d660bb591b` 为 005/045/两份 090；其后 `50a98576bf49f52308dc8dab1f38c2f86754e504` 又单收 100。后者 17 个其他 All + 这 5 层，整树 `d21cf37e6165c0784cac03203053106ebc03bb85`。 | 已提交的专题不等于七层；短树没有 010/030/050 的发布/查询行为。 |
| **C：封版七层** | `qa/fltmgr-rc2` 的 `d4a4a07cdc4318dd4a8301e824de51276739fe45`：005/010/020/030/045/050/060。17 个其他 All + C = `937d0e601c4136e61f02ea190272c0abb267e538`。安装 ISO `47e19c5f4dba960a78b8ef16dc6df4b25669fb8bf097bac2bb5fbd8239e3bc71`。 | [空盘 RC2 的 FIRST、PAIR、LENGTH、AGG、UNLOAD][qa] 均通过。双游标短 Next 重试同一行；混合时 Full/Basic 为 2/3 行，只有 Basic 出现 legacy peer；可选卸载能拒绝、再允许并注销，同名可重载。全量探针仍是 **10 failures / 3 incomplete**。 |
| **C′：仅换 020 的差分** | 旧 `ba7ea35294d24c7d4fab27e2929da542f71c3f0de09739ab427721e9ac0cb98c` → `ae16b74d42a0ac41de85aacb2536cfcf2ab599e1799d17442658aed0cadeb373`，其余六份相同。17 + C′ = `5ff159188e21cd8b6457d46fda0ef5273f83ec00`。 | 独立的 RC2 检查点副本只换 MP 内核、`services.exe`：回调在途时 STOP 为 **FALSE/5**，可选卸载拒绝后仍可查；同一加载上重试为 **TRUE/STOPPED**，强制回调一次。B4 有客体对照，N1 读取失败有宿主对照；这两项都不能代替 010 的 N2 终审。该树不在本次交付中。 |

### 固定 QA 快照

下表的路径相对于 `Upstream/ReactOS/Patches/Storage/FilterManager/`。用 `git show <提交>:<仓根相对路径>` 即可只读取原件，无需切换分支。这些是 **Kundows** 提交，不是 ReactOS 源树、PE 或 MIT 核心的测试记录。

| QA 分支、固定提交 | 可复核的原件 |
|---|---|
| `qa/fltmgr-rc2` · `d4a4a07cdc4318dd4a8301e824de51276739fe45` | `Analysis/RC2Guest.md`、`Analysis/Lifecycle.md`、`Analysis/UserMode.md`、`Tests/RC2/README.md`；后者索引 PAIR/AGG/UNLOAD 判定器。 |
| `qa/fltmgr-volume` · `a06b2b590a186a6841175b0c0548d7b9aadd45d3` | `Analysis/VolumeGuest.md`（OLD/NEXT）、`Analysis/FileCallbackGuest.md`、`Analysis/FileCallbacks.md`（FC110 客体与宿主边界）、`Tests/Diagnostics/profiles.json`（V/D 源树）。 |
| `qa/fltmgr-volume` · `ad526c444ad39598f19fc57750868be6f5f8a3e0` | `Analysis/VolumeArrivalGuest.md`（ARR1 FIRST-MOUNT）、`Tests/Diagnostics/arrival-receipt.json`、`Tests/Diagnostics/ReplayArrival.py`。 |

例如：`git show ad526c444ad39598f19fc57750868be6f5f8a3e0:Upstream/ReactOS/Patches/Storage/FilterManager/Analysis/VolumeArrivalGuest.md`。

**实验的真实上限：**

* **070/080/081（V）：OLD、NEXT、FIRST-MOUNT 均已通过客体验收。** [OLD/NEXT][qa] 分别是先挂载再启动 mini，以及固定盘已有 FAT、有序卸卷后启动 mini 再重挂；命名实例手动 `0→1→0`，B 的旧行消失，重挂后重新接受或拒绝。[FIRST-MOUNT][qa] 则从**已连接固定盘上的全零分区 B** 开始：两只 mini 均已运行，B 的卷行/Accept 实例/Select 实例为 `0/0/0`；首次格式化为 FAT16 并挂载后，081 记录 `generation=2 new=1`。两只 mini 各收到一次新卷 offer，Accept 挂接、Select 拒绝，B 为 `1/1/0`；`FIRST.ID` 冲刷、关闭、重开后逐字节读对 43 B。这里新出现的是 FAT 卷，分区对象和 GUID 原已存在；该轮未加载 110，也未判定触发挂载的第一笔 CREATE 是否经过回调。
* **严格 NEW-DISK（服务启动后才接入新物理盘）仍是测试环境缺口。** Gen1 合成 SCSI 热加未在客体枚举为磁盘；另一次传输预检未到接盘阶段，两者均不能给热加路径判通过或失败。070 以该 FastFAT 根流的 FsRtl context 退役物理边，080 管逻辑实例，081 还需 `FLTMGR_WATCHED_FAT_QA=ON`、`Enable=1` 和启动时核验的两个 NT 盘名。严格热加另需在盘到达后核验其当次身份；不能用 FIRST-MOUNT 或预猜盘号代签。
* **V + 两份 110（D）**：[FC110 客体][qa]在已挂载且 `armed new=0` 的 B 上，对已有文件、缺失文件各观测到 **高 pre → 低 pre → 实际下层 → 低 post → 高 post**，`Status/Information` 分别为 `00000000/1`、`C0000034/0`。两只被动 mini 各获两对 pre/post，注销返回；前后对照的句柄/字节或失败结果一致。使用 110 SYS `dac8e261…` 和 081 的 `0x600` MP/FastFAT。服务、数据盘、文件名和同步 CREATE 均受 QA 条件限制。宿主模型中的 pending 下层与 unregister 竞态不是客体的异步客户端证据，更不是本次 MIT 核心已在内核执行。
* **090/100/105 另算**：两份 090 分别是默认端口 SD 和五个**普通**锁；[RC1 + 090](ClawSandboxGuest.md)在内存实核 35 个具名导出，原产品首个缺名从 `FltInitializePushLock` 移到 `FltAcquirePushLockExclusiveEx`，仍在 `DriverEntry` 前。100 [同客体同探针换 DLL](VolumeDosNameGuest.md)：DOS 卷名从 15 项 `E_NOTIMPL` 到 15/15，全量 10/3 → 9/3。105 的 R3 实验改善了缺名端口的返回值，但已发布且授权的端口仍为 `800703E6`、无句柄，两端通知计数均为零；须与 R0 接收方配套验收。

## 数量：比较两棵真实源树，而不是给补丁计行

在独立 bare 对象库/索引从 P 严格顺序 `git apply --cached --whitespace=error-all`，`write-tree` 后对**端点**做 `git diff --diff-algorithm=myers --no-renames --numstat`。计 C/H/inc、`.spec`、CMake、SIF 等实际产品输入，含注释、许可和条件编译文本；不计 `.patch` 外壳、上下文、重复修改、说明、QA 程序、ISO、生成物或其他议题。列“新增”是相对左端点原来没有的路径及其最终行数。各行有交集，**不能相加**。

| 端点（只加本专题，不加其他 All） | 右端 tree | 不同路径 | 加 / 删行 | 其中新增路径 / 行 |
|---|---|---:|---:|---:|
| P → 专题 005/045/090×2/100 | `069fc04a0c31149245ce27ffddd1445350c6b13e` | 9 | 274 / 41 | 1 / 95 |
| P → C | `acb6272dab0de7023ff93fd853bd7e59fc23035d` | **28** | **1,982 / 1,166** | 5 / 1,004 |
| C → C′（换，不叠加 020） | `a532a92923cf197cd5c6897d43050834299d225c` | 4 | 102 / 71 | 0 |
| P → C′ | 同上 | **31** | **2,052 / 1,205** | 5 / 1,004 |
| C → V（070/080/081） | `2bf0217f4d0e2302c3eca680655c51354a2fca5b` | 13 | 1,783 / 91 | 4 / 1,458 |
| V → D（decoder 后接 watched dispatch） | `6910bb1b949c3bdf23b3b4752eb9c19c8408c1dd` | 7 | 347 / 8 | 2 / 299 |
| **C → D**（条件数据面） | 同上 | **15** | **2,123 / 92** | **6 / 1,776** |
| C → 仅两份 090（R0） | `3dc3a6a710b5d43b4e5bee0b05c4228db30c949b` | 3 | 72 / 4 | 0 |
| C → 100 / C → 105（各自 R3） | `34db691a6d2a` / `9edffead3101` | 3 / 2 | 96 / 13；64 / 76 | 1 / 95；0 |
| C → 100 + 105 | `d85a17b5808349b5aa9269512bad4c5ce4e39b53` | 5 | 160 / 89 | 1 / 95 |
| P → U（16 份全部，旧 020） | `00955840c3aad5e50d4b39c182ee2914f3670d50` | 38 | 4,308 / 1,322 | 12 / 2,875 |
| P → U′（同组合，终修 020） | `ae6faf3a2785cd6ceca48a6a1a2045424ce18649` | 41 | 4,378 / 1,361 | 12 / 2,875 |

**U/U′ 只是源码维护量的上界，不是发布建议。** 对 P 的互斥分组如下（每格为“路径数，+行/−行”）：

| 所有者 | C（空盘） | C′（含终修） | U′（含全部实验） |
|---|---:|---:|---:|
| R0 `drivers/filters/fltmgr/` | 15，+1491/−1043 | 同左 | 23，+3668/−1121 |
| R3 `dll/win32/fltlib/` | 6，+262/−104 | 同左 | 8，+411/−182 |
| 公共记录头 `fltuserstructures.h` + 两端共享私有 `fltmgr_shared.h` | 2，+22/−2 | 同左 | 同左 |
| `ntoskrnl/`（含 `.spec`） | 3，+202/−17 | 5，+269/−56 | 同 C′ |
| `sdk/include/ndk/iotypes.h` | 1，+4/−0 | 同左 | 同左 |
| SCM `base/system/services/driver.c` | 0 | 1，+3/−0 | 同 C′ |
| Setup `boot/bootdata/txtsetup.sif` | 1，+1/−0 | 同左 | 同左 |

换提供者不能直接省掉上表 C′ 末四行的 **8 个系统路径，+277/−56**。也不能把 U′ 的 4,378 行当作重写成本：P 的 FltMgr 单目录本就有 10 个 C 单元、4,619 行 C（连头共 5,450 行），FltLib 有 3 个 C 单元、669 行 C。C 在 23 个原有路径上是 +978/−1,166；D 相对 C 却有 **1,776/2,123（84%）新增行在六个新文件**：`DiskLifecycle.c` 758、`DiskSource.c` 126、`VolumeDetach.c` 314、`WatchedFat.c` 279、`FileCallbackQa.c` 254、`CreateIopb.h` 45。其中 533 行在两个默认 OFF 的 QA 翻译单元，不能当常驻产品代码；其余也并非都与 ROS 私有状态独立。

## 冲突在哪里，换 pin 要付什么成本

* U 的 38 个路径中 **14 个被至少两份补丁编辑**。FltMgr 的 `CMakeLists.txt` 7 层，`Interface.c`、`fltmgrint.h` 各 6，`fltmgr.h` 5，`.spec` 4，`Filter.c`、`Object.c` 各 3。CMake 虽只有 +21/−0，却反复改变源列表上下文；`Interface.c` 终态 +150/−465，`Filter.c` +218/−315，涉及分派、附着、start 准入。070–110 本身对 FastFAT/ntoskrnl 的 diff 为零，仍依赖其运行契约。
* **已发生的冲突**：原 030 新建 `Query.c`，060 改同文件尾部，破坏了 030 的单层逆检；七层封版将相关函数析入 `AggregateIndex.inc`。另一次 070 改变 010 的 CMake/头后像，080 替换了 `FltStartFiltering` 的语句，还与 030 的 `.spec`/私有头相交。[卷诊断][qa]从新目录严格正向重放，并不因此适合产品 loader。R3 完整组合将 050 放在 100 前，仅裁去 050 的一行未改 CMake 尾上下文就能重入，100 原件和最终源码不变。**逐层正向成功和已安装树能重入，是两项检查。**
* **实测 pin 样本，不预测冲突数**：从主仓历史 gitlink `1103f43a0c0eae4906828b708a8726587888ef5f` 到 P，这 41 个路径只相交 SIF（上游 +31/−1）；16 份（终修 020）在旧 pin 的私有索引也能正向、反序还原。另查 [P 到 `539b424a612d` 的固定上游比较][compare]：36 commits、109 个变化文件，与 41 路径仍只相交 SIF（上游 +20/−0）。核对该新 SIF 的真实 blob `92aad0f37e9a2649b65088bc032f2d3c3a7a341b`，用它替换 P 索引的这**一个输入**后，16 份仍能严格重放/还原。这是新 pin 的**受影响路径**验证，没宣称重建过该 pin 的完整系统。现有冲突主要在本地层间覆写，不是“上游已大面积改坏”。
* **每升一次 pin**：先列这组端点 diff 和文件交集，再审 *未直接改过的依赖*：FSD 的根流最终释放与 VPB 提交、下邻/IRP 完成语义、I/O manager 的 load-owner 引用与 SCM 返回、SDK 门控和导出编号。按真实 loader 对干净/已应用两种状态 `List → Apply → Apply`、反序还原、比最终 blob；在 i386/amd64 链实际 PE 和两套 import lib，ARM64 若只跑选择器就只记选择器。随后核对普通/OEM 介质并回跑相应客体。一次文本零冲突不能豁免其中任一行为验收。

## 构建与安装契约：替换哪一个目标

| 角色 | P 的 CMake 与公共 ABI | 替换时必须保持 |
|---|---|---|
| **R0 提供者** | `drivers/filters/CMakeLists.txt` → [`fltmgr`][mgr-cmake]：`MODULE`、`kernelmodedriver`、native `DriverEntry`、`${PSEH_LIB}`、`add_importlibs(fltmgr ntoskrnl hal)`；`spec2def(fltmgr.sys fltmgr.spec ADD_IMPORTLIB)` 同时生成 DEF 和目标 **`libfltmgr`**。 | 文件名 `fltmgr.sys`、原具名导出/ordinal、x86 `FLTAPI`/stdcall 参数宽度，x64 ABI；用 WDK `FltMgr.lib` 编成的外部 SYS 无须重链。R0 管 `PFLT_FILTER/VOLUME/INSTANCE`、注册/回调、rundown、真实 IRP/卷。可构建的 `FltMgrLoad_drv`、`fltmgr_create`、`fltmgrreg_drv` 反过来 `add_importlibs(... fltmgr ...)`；它们不是供应者。 |
| **R3 DLL** | `dll/win32/CMakeLists.txt` → [`fltlib`][lib-cmake]：`MODULE`、`win32dll`、`spec2def(fltlib.dll fltlib.spec ADD_IMPORTLIB)` → **`libfltlib`**，链接 `wine`，导入 msvcrt/kernel32/ntdll。 | `Filter*`、`WINAPI`、HRESULT、句柄、重试字节数和结束状态。DLL 经 `\\.\FltMgr` 向管理 DO `\FileSystem\Filters\FltMgr` 发查询/装卸；连接走另一个 `FltMgrMsg` DO/链接，不能当作管理游标。R3 不链接 `libfltmgr`；R0 客户不导入 `fltlib.dll`。 |
| **调用者** | `base/applications/fltmc` 是 `win32cui UNICODE`，用 `libfltlib` 等导入库，CLI 目标 `_WIN32_WINNT=0x601`。pin 两系统模块则各自 `NTDDI_WS03SP1`；公开声明是 `sdk/include/ddk/{fltkernel.h,fltuser.h,fltuserstructures.h}`。 | CLI、已有普通应用和独立 WDK mini 都可作原封不动的调用者。两端私有 wire 头不等于公开 SDK；应能区分“索引/槽数”和“字节数”、Full/Basic 记录、32/64 位名字/EA 格式。WS03 注册前缀 `0x0200` 并不自动接受现代 `0x0203` 的任意操作。 |

核的是模块 **和** import lib：`sdk/cmake/{msvc,gcc}.cmake` 的 `spec2def` 从 `CMAKE_CURRENT_SOURCE_DIR` 取相对 `.spec`，两套定义都用版本参数；`add_importlibs(X Y)` 实际链接 `libY`。pin 的 FltMgr 23 个具名导出，C 为 30（保留 23 对名字/序号），加普通锁到 35（64–68）；含 080 后相应为 34/39。FltLib pin 有 28 个名字，050 修 `FilterFindNext` 的参数，不能从名字存在推出实现正常。`DLL_EXPORT_VERSION=0x600` 与上述 NTDDI 不是一件事。实测 [090 ABI](ClientDDIs.md)、[Ex 的 WDK 目标矩阵](ExtendedDDIs.md)；出库查真正的 EAT/IAT 和独立链接的客户，不能只数 `.spec` 行。

**介质核对。** 驱动 `add_cd_file(TARGET fltmgr DESTINATION reactos/system32/drivers NO_CAB FOR all)`；DLL 和 CLI 均 `reactos/system32 FOR all`，无 `NO_CAB`。`all` 展开到 bootcd/livecd/regtest，BootCD 也带 Live 树。实际只读检查 `OutDir/amd64/Debug/VS`：`CMakeCache.txt` 的 `CMAKE_HOME_DIRECTORY` 指向 `OutDir/S/amd64-Debug`；`.vcxproj` 取该树的 `.c/.spec`，同时有 `fltmgr`/`libfltmgr`、`fltlib`/`libfltlib` 项目。`boot/bootcd.Debug{,.oem}.lst` 都有 `amd64/system32/drivers/fltmgr.sys` 和 `reactos/system32/drivers/fltmgr.sys`，`boot/bootdata/packages/reactos.dff` 中 DLL 和 CLI 是 `2`，SYS 不在内。这是既有生成图的路径验证，不是新编的替代模块。

此前回读的旧 plain (`2bffbc71…`)、旧 OEM (`a84f54a1…`) 盘中均有散装 SYS，但 **SIF 复制行均为 0**；RC2 (`47e19c5f…`) 恰有一行 `fltmgr.sys = 1,,,,,,,4,,,,1,4`（field 7 不预载，8/13 的 `4` 为 `system32\drivers`）。三盘的 `amd64/reactos.cab` 都无 SYS，`reactos.inf` 的 `fltlib.dll=2`、`fltmc.exe=2` 解到所选 `%SystemRoot%\System32`；CAB DLL 与各自 Live DLL 字节相同。RC2 散装 SYS 56,320 B、CAB DLL 17,408 B，哈希分别为 `a4409075…`、`9b79aabe…`，与 [FIRST 系统盘][qa]一致。[安装路径](Installation.md)及 `hivesys.inf` 的契约是 `Services\fltmgr`：Type=2、Start=3、ErrorControl=3、组 `FSFilter Infrastructure`、相对 `ImagePath=system32\drivers\fltmgr.sys`；首次 STOPPED，显式 start。客户依赖 FltMgr，不在 FltMgr 服务上反写依赖，不以 Windows 的 boot-start 值替换本次按需策略。

**将来主仓源如何进图。** [构建入口][build]和 [OEM 投影][stage] 在 Configure 先 Apply，再为每个 arch/config 投影上游 `git ls-files --cached --others --exclude-standard` 等输入到 `OutDir/S/...`；**无品牌也如此**。主仓任意新目录并不在这个列表，不能在子模块 CMake 中猜 `../../../` 或手拷到共享/生成树。生成缓存里的 `KUNDOWS_UPSTREAM_DIR` 指向原 ReactOS 子模块，不是自有源根。

独立库的源位置是 `Modules/FilterManager/Dispatcher/`。**未来接入**采用显式源清单，在 Configure 及每次 Build 按字节投影选中的源和许可，查碰撞、缺件、哈希及旧文件清理；未选择维持原目标，已选择却缺源则失败。只迁单元时只换必要的 `target_sources` 和调用点，移除同名旧定义。即使另议整个驱动，也须保留唯一的 `add_subdirectory`、目标 `fltmgr/libfltmgr`、相对 `.spec`、`add_cd_file` 及原 hive、005、CAB/ISO 规则。用同配置 plain → OEM → plain 核实源、EAT、CAB/散件与系统盘。独立库现有的 CMake 入口不执行这项投影。

## 三条路的取舍与切换点

| 路线 | 得到什么，代价是什么 | 决定 |
|---|---|---|
| 继续按职责修 ROS | 已有完整控制面往返、混合枚举和真正的 SCM 生命周期；旧导出/调用者可回归。少量 090、单点 R3 不必推翻它们。代价是在少数所有者文件协调 patch 顺序/准入。 | **当前选它**：把 C 和 C′ 的身份/获验范围对齐，在同一发布镜像回归；另收已独审的 090/100。105 等 R0 配套后才验系统端口，不为减少负例个数默认开启。 |
| 只把独立单元放主仓 | 100 的 `volume.c` 95 行只依赖公开 Win32/`fltuser.h` 的卷名语义，不读 frame，不用 #5100 helper；其余源码差异只有 CMake +1、旧 `stubs.c` −13。110 的 45 行 `CreateIopb.h` 也是纯借用、无导出、单用 WDK 可测。相比之下，`DiskLifecycle.c` 的 758 行直接掌握 membership/rundown；`FileCallbackQa.c` 依赖它和真实 watch 身份，搬目录并不会解耦。 | **采用这条路承接新的通用调度**，见下。上述投影入口首次接入时，用 100 作为第一个可独立验证的 R3 单元：同一源 blob、同一 DLL/导出/探针通过后移除 `.patch` 中的文件副本；无需为搬 95 行重打已签收的短专题。如果不做调度且尚无第二个主仓单元需求，100 维持已提交形态。 |
| 全新 MIT 系统提供者 | 可以自行定义内部对象及调度模型；只需一套生产图。但须从规格重新实现控制/消息端点、注册/帧/实例、所有引用与 I/O 完成，承担 SDK、PE、安装、回归和来源审计。只是把原 C/头移到主仓，既不是独立编写，也没有减少内核责任。 | **现在否决**。若连续两次实际 pin 升级都须在至少两个核心所有者（注册与卸载 / 卷发布 / I/O 完成）手工重写语义，而非裁上下文；或新设计已必须同时替换这三者，重新提案。附每次冲突文件/失败的外部用例、可复用行为规格、内核依赖责任人和下列替换验收。仅换单元足以解决时不触发整包替换。 |

**给下一份数据面工单的边界：** 110 有可用的排序与返回值基准，缺的却是“客户端可以持有请求”这一整段生命周期。当前栈上的 CBD/IOPB 只活到同步调用结束；`FltObjectReference(Instance)` 保住存储，不能保证 post 所需的回调代码仍可运行，`DiskAdmission` 也不是 I/O rundown。故在首次做一般客户端的 pre/pending/cancel/post 或其他 major **之前**冻结接口，而不是等第三种服务名出现：

1. ROS 卷/注册适配层提供“该代已准入、按 altitude 排序且持有 operation rundown 的实例和回调快照”，给出下传、恢复完成、放还快照的成对调用。070 仍独占实际下邻与拆边，080 仍独占 membership；不得在表锁内调用 mini、等待下层或排空。没有可证明的到达/退役所有者时，不发布该卷。
2. [MIT 源协议](../../../../../../Modules/FilterManager/Dispatcher/include/kfd/dispatcher.h)负责回调顺序、completion context、下层一次完成、逆序 post 与等待/归还的记账。provider 负责真实 callback data（CBD）、IOPB、请求者来源、参数有效期、取消仲裁、线程/IRQL 和有进展保证的退役；核心只收到不透明请求及已持引用的完整快照。110 的 decoder 是可单测的行为参照，不进核心。若适配仍须让核心遍历全局表、自己解边或猜原 IRP，**接口未成立，不切换**。
3. 准入须能用同一组公开 WDK 客户和普通进程比较：不匹配专用服务名/文件名也能区分接受/拒绝；两层及跳过 post、pre 完结、下层同步/延迟完成；在途注销/撤卷与 cancel/resume 各只完成并放还一次，已承诺的 post/drain 完成后才能释放回调。保留 OLD、NEXT、FIRST-MOUNT 三种卷到达回归及 FC110 的成功/缺文件对照；新支持的 WRITE、改名、请求者线程/进程、触发挂载的第一笔打开时序各需自己的观测。物理 NEW-DISK 单列：须有能在 mini 已运行后真正枚举新盘的拓扑，并在当次到达时核验盘身份。通过调度准入后由新单元独占它接管的 major，不可把同一 IRP 再交旧 QA 路径执行一遍。

**换路也跨不过的系统边界：**

* `FltUnloadFilter` 可选请求与 SCM mandatory STOP 必须就**同一已引用 driver**争取一次退役资格。Type 2/demand、非 PnP、无设备的 worker load 持有单独引用，默认名在 `\FileSystem`；不能从服务键、一次 unregister 或目录名推测所有权。[七层生命周期][qa]的内部握手不是客户 ABI。C′ 在 entry 前传递 Type/Start 资格、claim 后才取 unload 例程，SCM 保留未递送的 STOP 错误；这还不能证明 010 的注册策略已提交。核心的 `kfd_retire` 不负责驱动对象最终删名或解除映射。
* 三个 WinBlue `Flt{AcquirePushLockExclusive,AcquirePushLockShared,ReleasePushLock}Ex` 都是无失败返回的双参数 DDI。原产品 20 处均 `Flags=0`：默认允许 AutoBoost，要在**等待者仍被阻塞时**给当前持有者（可有多个读者）维持优先级下限，释放时按来源撤销。旧 `Exf*` 的锁字/等待链、临界区及唤醒别的线程均不足；`DISABLE` 才能选择不跟踪。先在执行体/调度器验共享与排他持有、默认/禁用、两把锁叠加及逐一撤销；再同步 SDK、`.spec` 与 import lib，不能用旧单参数别名或抬全局版本冒充。[Ex 原语与测量标准](ExtendedDDIs.md)。此外原 SYS 直接向 `ntoskrnl.exe` 要 `PsSetCreateProcessNotifyRoutineEx`、`SeLocateProcessImageName`、`ZwGetNextProcess`、`ExAllocatePool2`，换 `fltmgr.sys` 不提供这四项。`FltGetRequestorProcessId` 则须先有真实 operation 来源与有效期，不能一律返回当前进程。
* 到达/离开也有外部所有者：FS 注册通知给 CDO，不等于 VDO/mini 实例；FSCTL dismount 不等于最后一次 close，Ob 引用不保住 FAT 私有状态。070 的根流标记只对指定 pin/FSD 的有序退役有证据。若一般第一笔 I/O 或任意 FSD 的最后离开需要 I/O manager/FsRtl 提供保证，把缺少的通知/排空单独提案。消息端口同理：R3 正确编码不足以保证 R0 捕获 native/WOW64 名字与 context、验证 DACL、连接计数、断开与 CCB 收回；对**同一已发布端口**验证授权/受限 token、失败后可再连、最后一次 close 回调，再独立测收发/回复。

## 验收可以复用到什么程度

* **可复用黑箱**：同一 SDK/WDK 编译的探针和 mini 二进制、同一卷与输入，分别启动只装一种提供者的系统。先证明空盘普通 Setup、系统盘 PE/加载路径、按需启停，再跑 [PAIR、AGG、UNLOAD][qa]、长度/独立句柄短缓冲重试、竞争 STOP。100 单测要比 Windows 原生/WOW64 和 ROS 15 项的字节/字符容量、空映射与不存在的区别；应用私有 DLL 过关后再验 CAB 安装的系统 DLL。R3 可在原生 Windows manager 上交叉验证，不能借此给 ROS R0 打分。对未实现的类/功能如实报不支持及全量 failures/incomplete。
* **不可原样当黑箱的部分**：`fltmgrreg_drv` 包含私有 `fltmgrint.h`；提取 C 函数的宿主夹具、检查 ROS 表/锁/调试打印的断言不限定新实现的布局。VQ/FC110 的 WDK 回调与普通用户打开可原封重用；FC110 原评分还要求 manager 的 lower/gen 串口见证。换内部实现时保留独立的客户端输出与相同语义的下层见证，标明诊断适配，不能把自己合成的事件算作下层完成。
* **第三方兼容性**：仍须支持未经修改的第三方 minifilter。当前以[微软原版 Ctx](FastFatIo.md) 为重点，用 NullFilter 核验控制面。在 FastFAT 上须用真实 I/O 分别核验回调、名称查询和上下文生命周期。
* **原版 ClawSandbox 退出本次验收（2026-12-31）。** 该驱动依赖 NT 6 及后续版本引入的多项内核导出，ReactOS 暂未提供。停止 ClawSandbox 专项工作，不为此专门补充内核导出。此项不计通过，也不阻塞交付。

  [ClawSandbox 工单](../Tests/ClawSandbox/README.md)保留供历史复核，样品为 `17a64e8cadac2ca925a1a1305977de0a69b218db` 的原 amd64 SYS `ad2a4e27e63b9e4ed28292b9f9d5140b9b09c8ee2ebb2c1e1ce853dbe32f2704` 与同批 CLI/DLL。[RC1 和 RC1 + 090](ClawSandboxGuest.md) 均因 FltMgr 缺名在 `DriverEntry` 前加载失败。FltMgr 导入名静态匹配数：RC1 + 090 为 **14/19**，带 080 的组合为 **15/19**；[后续 Layer 70 离线比对](DeliveryAcceptance.md#layer-70--oem-build-and-setup)为 **19/19**，但原 SYS 向 MP 内核导入的 20 个名字中仍有 4 个缺少对应导出。[Windows 对照](ClawSandbox.md)记录了客户端状态和签名核验；未加载该驱动，未验证其文件 I/O。

## 来源与许可边界

按 [本仓新源文件规则][building]、[Windows 重实现规范][method]，区分可以引用的**行为事实**与可以复制的**表达**。核对的是 P 的 blob、有关文件历史及实际应用后的文件头，不把目录名、`.patch` 的作者或 GitHub 整仓的 license badge 当逐文件许可：

| 范围 | 实核来源 / 保留义务 |
|---|---|
| R0 原文件 | `Context/Dispatch/Filter/Interface/Lib/Messaging/Misc/Object/Registry/Volume.c` 文件头均为 Ged Murphy、`GPL - See COPYING`（根 COPYING 是 GNU GPL v2 正文）；沿用文件及改编保留原声明。`fltmgr.h`/`fltmgrint.h`、`.spec`、CMake 等有些无单独许可头；`git log --follow` 可追到 Ged Murphy 的 `9b329d580db`、`4466aba674d`、`0674b88a504` 等；后续还包括 Pierre Schweitzer 等人的导出改动。无头不等于无主或公有领域。 |
| R3 原文件 / Wine | pin 的 `fltlib.c`、`message.c`、`stubs.c` 是 Ged Murphy 的 GPL/COPYING；`fltlib.h` 可追到 Ged 的 `4baf3f8e4fb`。`.spec` 和 CMake 有 Amine Khaldi 导入 Wine 的 `8fc3f61465b` 及后续历史；Ged 的 `35623f5db9c` 改成 ROS 控制设备实现。仍在 DLL 目标内的 `rsrc.rc` 明记 **Stefan Leichter, 2014，LGPL-2.1-or-later**。CLI 源 `fltmc.cpp` 明记 Copyright 2016 Ged Murphy，GPL/COPYING。不是整套“Wine MIT”或整套同一许可。 |
| **ReactOS [PR #5100][pr]** | 2023-02-24 由 **RatinCN** 提交、2023-08-15 关闭未合并（`merged=false`），唯一 [commit patch][prpatch] `a585448721ff23f3c92060b15d821b5483c5c402` 作者 **Ratin Gao**。该 `fltlib.c` 明记 **GPL-2.0-or-later**，同时署名 Ged Murphy 与 Copyright 2023 Ratin Gao。045 采纳/调整的是 `FilterHResultFromNtStatus` 状态映射与 `FilterpDeviceIoControl` 同步完成思路，保留该许可和二人署名；不是从 PR 获得枚举或整个消息实现。[045 逐项比较](FltLibStatus.md)。作者与本项目有关、PR 未合并或代码拆到新文件，都不构成独立 MIT 授权。 |
| 跨系统文件与头 | `iomgr/driver.c` 署 Alex Ionescu、Filip Navara、Hervé Poussineau；`iomgr/volume.c` 署 Alex、Hervé、Eric Kohl、Pierre Schweitzer；`internal/io.h` 署 Alex；SCM `driver.c` 署 Eric Kohl（2005–2006），均指 GPL/COPYING。`pnpmgr/devaction.c` 明记 GPL-2.0-or-later，Casper S. Hornstrup、Hervé Poussineau、Thomas Faber、Victor Perevertkin。`ndk/iotypes.h` 为 Alex Ionescu，按 [NDK 单独的使用条款][ndk]（开源 GPLv2 或 LGPLv2.1 选项及原版义务），不是 MIT。`ntoskrnl.spec`、`txtsetup.sif` 的历史分别可追至 Hervé、Eric；hive 的五行服务值 blame 到 Ged `245e4929bde0`。保留上游及后续贡献者记录。 |
| 客户头、样例及实物 | ROS DDK `fltkernel.h`、`fltuser.h`、`fltuserstructures.h` 各自明记 Amine Khaldi、**offered … in the public domain**；`fltmgr_shared.h` 则是 Ged `6cc00bad387` 起的 ROS 私有协议头，无这个公有领域声明。pin 的 FastFAT 是 [上游第三方清单][third] 所记 Microsoft 样例 `16022c5`、**MS-PL**，本专题未改其源码。外部 [ClawSandbox 的 LICENSE][claw-license] 是 Copyright 2026 KNSoft、MIT：用来验证客户所见的行为，不是管理器实现。WDK 声明/库用于合法编译和 ABI 测试，不复制分发整份 WDK。 |
| 真正独立的新单元 | 当前 12 个新增路径中，`management.c`、R3 `volume.c`、R0 `Aggregate.c`、`Query.c`、`Unload.c` 和上文六个数据面文件带 Kundows contributors / MIT 文字；第 12 个 `AggregateIndex.inc` 只注 MIT 并指向包含它的 `Query.c` 的完整许可，是打包时析出的函数，不是另一份独立授权。独立分发须带完整 notice。新写的源按本仓规则放版权、SPDX、MIT 全文并记来源；文件可以单独按 MIT 提供，不等于链接了 GPL/LGPL 组件的系统 SYS/DLL、其衍生代码或整张 ISO 可以改标 MIT。 |

独立实现的输入应是一份可审计的**行为规格**：列公开 Learn/SDK 的原型、结构前缀/版本，实测系统及 PE/PDB 身份，各输入的返回值、所需长度、句柄/引用所有权、回调次序、权限、IRQL 与未决结果。Windows 静态分析只帮助提出或核对这些可观察约束，不能把私有布局、反编译伪码、汇编的逐句翻译，或 Windows 源码带入实现。公开样例也有各自许可。由实现者根据规格独立设计状态机，逐文件记作者、依赖和来源，复核者用外部二进制验收；不能证明来源的代码留在原许可路径，不作 MIT 移植。保留对应源、补丁、构建脚本和第三方 notices 随发行履责；如另投上游，还要独立符合 [ReactOS 贡献规则][contrib]。

<details>
<summary>历史计数的输入指纹与复核入口</summary>

按顺序列观测的 SHA-256 前 12 位；七层**完整**值也可从固定 QA commit 的 blob 重算。020 的两个完整值见上表。遇到不同输入不要沿用以上数字。

```text
005 0f5df5f42501   010 4022fce52c65   020 ba7ea35294d2   030 a660071298ae
045 770abaa68453   050 ed14a2511297   060 bdfc462ed30d   070 34f98a7bfa75
080 43e93ccd547d   081 f7bdb60f775b   090-SD ba3d3f97a5b6   090-lock eba0473134e7
100 792301f78b2a   105 aecf1e07e066   110-IOPB e7ec3e238f1e   110-watched d66ee2540e06
```

从[固定 QA 快照][qa]取原件即可复核 C/V/D：`Tests/Diagnostics/README.md` 给出 `Source.py prepare volume` 和 `prepare fc110` 的独立重放方法。按 `profiles.json` 核对各层目标树后，在含两个端点的私有 ReactOS 对象库运行 `git diff --no-renames --diff-algorithm=myers --numstat <左树> <右树>`；`--name-status` 的 `A` 表示新增路径。安装树另按对应 Kundows 提交中 `Series.tsv` 的 All 行及**同一提交**的文件字节从 P 重放。

C′/U′ 的计数还依赖上列 SHA 的替换 020 或端口实验原件，属于历史比较，不是本分支的复跑前提。独立核心的[构建、测试及证据边界](../../../../../../Modules/FilterManager/Dispatcher/README.md#运行与证据)均不依赖 ReactOS 子模块或 QA 补丁。
</details>

[qa]: #固定-qa-快照
[pin]: https://github.com/reactos/reactos/tree/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6
[compare]: https://github.com/reactos/reactos/compare/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6...539b424a612dca6260fc2b027455063895040c5d
[mgr-cmake]: https://github.com/reactos/reactos/blob/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6/drivers/filters/fltmgr/CMakeLists.txt
[lib-cmake]: https://github.com/reactos/reactos/blob/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6/dll/win32/fltlib/CMakeLists.txt
[build]: ../../../../../../Build/ReactOS.cmd
[stage]: ../../../../../../Build/OEM/stage.py
[building]: ../../../../../../Docs/Building.md
[method]: ../../../../../../Docs/windows-reimplementation.md
[ndk]: https://github.com/reactos/reactos/blob/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6/sdk/include/ndk/readme.txt
[third]: https://github.com/reactos/reactos/blob/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6/media/doc/3rd%20Party%20Files.txt
[pr]: https://api.github.com/repos/reactos/reactos/pulls/5100
[prpatch]: https://github.com/reactos/reactos/commit/a585448721ff23f3c92060b15d821b5483c5c402.patch
[claw-license]: https://github.com/KNSoft/ClawSandbox/blob/17a64e8cadac2ca925a1a1305977de0a69b218db/LICENSE
[contrib]: https://github.com/reactos/reactos/blob/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6/CONTRIBUTING.md
