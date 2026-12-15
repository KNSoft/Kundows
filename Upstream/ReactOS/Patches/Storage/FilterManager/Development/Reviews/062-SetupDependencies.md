# SetupDependenciesR2 · 系统 SetupAPI 独审

**通过源码准入。** 在相应前像获准后，本件可进入正式 MSVC i386 / amd64 ISO 集成构建。仅批准下列字节对 `dll/win32/setupapi/install.c` 的改动；60、61 只用作组合前像。**对外分发待补 LGPL 修改声明及对应源码交付**，不签成品、安装或运行结果。

**允许逐字节复制改名。** 原始来源 `OutDir/FilterManager-Completion/SetupDependenciesR2/SetupDependenciesR2.diff`，2,154 B、LF，封单 `SHA256SUMS` 为 `9701d8903d666e4b30fedc05a0751adfd907708b264669832ae96125e460b80f`（4/4）。保留原件；在新描述符旁放同字节的 `SetupDependenciesR2.patch`，`origin` 必须填 **`SetupDependenciesR2.patch`**，`sha256` 填下列 `patch_sha256`，`review` 填 `SetupDependencies.md`。原 `.diff` 路径由本独审及 `scope` 保留；不能把它或带目录的路径直接填入 `origin`。第 59 层 `Build/IntegrateFilterManager.py:123–131,144–177` 按文件名、原字节和复核散列接收，主线归档为 `Layers/062-SetupDependenciesR2.diff`，随 010 聚合生效。

## 精确重放

Kundows `bcfeceb2b8d2def8737bce9ffb3c7e93756b2589` 固定的 ReactOS `4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6`，根树 `4235676edbfe14f665fbb72c5ad712d55e123d9f`。私有 Git 库、索引及 LF 小投影；先放默认前 18 项至 005，再放 IntegratedBootR2 的 010，核 90/90 封件、87 项净差和完整 53 树，实放、实退原 `.diff`。退聚合回 005，换正式 IntegratedManagementR2 的 010；封单 `0307ae83c54c0773d9dd4b1f50dcf75b9b8d2d05a0ed4cc29d19de258fe0d291`（102/102），核 108 项净差及完整 59 树。

从 `a9771402d68c3ec3cb10eff3c4c5ef7cb35186a4` 依次实放以下原件：

| 组合输入 | SHA-256 | 本次实得后像 |
|---|---|---|
| 60 `MultiContextsR2/MultiContextsR2.patch` | `34283b746851646e5520429abe736bdf44e138e9c5bcb3fd4afe29a160681bee` | `75c8845e0ae4dcc963eacdb610c8bc52055d9c20` |
| 61 `ParseFileNameR2/ParseFileName.patch` | `7eff980f93229b1f8ee2254876f6db4dc1a93dbb70854618cd37ba011ca6ddbf` | `fad230d327a00e18b0c78ecfe4652a33e1ff5fa3` |

两件分别有 `DiskLifecycle.c`、`fltmgr.spec` 的原 `index` 行来自不同前像；取实放树，不借用各自收据树。本件五线的完整 `git diff --binary --full-index` 均与原件逐字节一致，`diff --check` 通过。候选在私有索引及实文件各执行 `git apply --whitespace=error-all` 正检、正放、逆检、逆放，逐步 `write-tree` 核树及字节；四条组合逐层退回 59。以下每组只描述**本件**，层号随省略项顺延。

```text
主线：59 → 60 → 61 后接本件（第 62 层）
before_tree   fad230d327a00e18b0c78ecfe4652a33e1ff5fa3
after_tree    c8fbd31ad7776ee0fa9f929087249a5f2fee7fe8
patch_sha256  5ebe250b5f44c8d0ce5d44e33a6256b963c006837db458873cbffb3ba2267524
inverse_tree  fad230d327a00e18b0c78ecfe4652a33e1ff5fa3

省 60，仅接 ParseFileName（本件第 61 层）
before_tree   92e587b638c1c7ebdac2159270e6e80acc569130
after_tree    741819c626bab71b65a20a3a424da3c7df449c5c
patch_sha256  5ebe250b5f44c8d0ce5d44e33a6256b963c006837db458873cbffb3ba2267524
inverse_tree  92e587b638c1c7ebdac2159270e6e80acc569130

省 61，仅接 MultiContextsR2（本件第 61 层）
before_tree   75c8845e0ae4dcc963eacdb610c8bc52055d9c20
after_tree    a9c890f4abf52be139d267e214de340ec851d0a1
patch_sha256  5ebe250b5f44c8d0ce5d44e33a6256b963c006837db458873cbffb3ba2267524
inverse_tree  75c8845e0ae4dcc963eacdb610c8bc52055d9c20

两项均省（本件第 60 层）
before_tree   a9771402d68c3ec3cb10eff3c4c5ef7cb35186a4
after_tree    2fd2cf676231ea1888bd9fd890f41b35421228c1
patch_sha256  5ebe250b5f44c8d0ce5d44e33a6256b963c006837db458873cbffb3ba2267524
inverse_tree  a9771402d68c3ec3cb10eff3c4c5ef7cb35186a4

原交付对照：直接接在 53 后
before_tree   d0722da4d6a00851faff516a13f4b61ca2654031
after_tree    9073483ddd0077b5e5971c47dfaa512eb01664c7
patch_sha256  5ebe250b5f44c8d0ce5d44e33a6256b963c006837db458873cbffb3ba2267524
inverse_tree  d0722da4d6a00851faff516a13f4b61ca2654031
```

## 字段、调用与释放

`install.c`（100644，+41/−1）`6305e1cf65659f524ebf477a0c1f611258c3873a` → `01f9235ebb82f4b5c4de3bb9976ba90c27334f22`。下文用后像行号。`parser.c` 固定为 `85764a3dccca78ad609573717fe36942492a4fcf`。

- 原 `SetupGetLineTextW` 将多字段拼为逗号单串，仅保证一个结束符。新 `GetServiceDependencies:1773–1809` 查同名首行，按命中 `CurrentInf` 从 **字段 1** 取值（0 是键）。`parser.c:1600–1632,1701–1757,1789–1807,2092–2135`：忽略键大小写，能查追加 INF；`SetupGetMultiSzFieldW` 空缓冲查询成功，单位 WCHAR，逐字段替换字符串，遇首个展开后空字段终止，另计末 NUL。引号内逗号和 `+` 组名保留，不把展开出的逗号再拆开。
- `FltMgr` → `FltMgr\0\0`（14 → 16 B）；`"FltMgr","OtherSvc"` → `FltMgr\0OtherSvc\0\0`（34 B）；`One,,Three` → `One\0\0`。`Dependencies=`、`=""` 或首字段空只报 1，分配 2 个 WCHAR，填充仍传 1，再补 `buffer[1]=0`。空表非 NULL；缺键则成功返回 NULL、零分配。`advapi32/service/scm.c:507–518,847–858` 的两个 W 长度循环按项走到空串：NULL 计 0 B，空表本地 4 B 但计 **2 B**。只核参数，不推断实际清除、分组或持久化结果。
- **缺节须分层看。** pin 的 `SetupFindFirstLineW` 对缺节、空节和缺键均可报 `ERROR_LINE_NOT_FOUND`，直接调 helper 均可成功给 NULL。正常 `InstallOneService:1882–1907` 先查 `ServiceType/StartType/ErrorControl/ServiceBinary`；指向不存在的服务安装节在此已走 `ERROR_BAD_SERVICE_INSTALLSECT`，到不了 helper。上层 `.Services` 本身缺失或无行，`:2249–2253` 改报 `ERROR_SECTION_NOT_FOUND`，`InstallHinfSection:1533–1541`、`devinst.c:5885–5900` 容忍；有行无 `AddService` 则循环为空。缺 `AddService` 第三字段也先于 helper 退出。
- `:2255–2276` 合并行标志（去掉 ASSOCSERVICE）与调用标志。新建直接传读值；更新仅 `SPSVCINST_NOCLOBBER_DEPENDENCIES`（0x80）且旧指针非 NULL 时改传 NULL，含旧指针指空串。不会因该位跳过读取。`:1922` 起与前像逐字节相同，未改别的选择条件。
- 仅查找阶段容忍 `ERROR_LINE_NOT_FOUND`。查询失败、计数 0 或大于 `MAXDWORD/sizeof(WCHAR)`、分配失败、填充失败均返回 FALSE。填充失败先存错、释放、还错，输出仍为 NULL；成功才转交。`misc.c:128–151` 同一进程堆。`:1919–1920` 失败时 `ret=FALSE`，已开管理器句柄，尚未开目标或创建、更新；`:2129–2149` 关闭句柄并清理各项，依赖块只释放一次。
- **残余边界：** 外层 `:2274–2299` 原有 `goto done` 会绕过 `ServiceName/ServiceSection` 的两次释放，新读错出口也会走它；整条清理链未保存首错。认可依赖块的所有权及失败返回，不承诺外层失败零泄漏、最终错误码、整批回滚或超出 pin 字段/展开上限的输入。

## 默认安装兼容性与独立证据

独立 MSVC 19.44.35230 x86、x64 小探针，先核导入仅 CRT。取 pin `parse_buffer`、W 查找/字段函数、原读法、实放 helper、必填检查、更新选择表达式和长度循环；内存 UTF-16，固定 0409，堆、错误槽、故障由夹具提供，不解析真实 DIRID。每架构 **40/40**：逐项吻合封件 17 输入及 8 故障的输出和十项记录；另 15 项含缺节分层、完整节缺键、追加 INF、语言覆盖、展开为空、重复键、组名和非 BMP。两架构连同下列语料的独审输出完全相同（8,662 B，SHA-256 `f19255398e29aead3126b6028f36db0edc60c883d7c7e59a9ba54b2eece88cb7`）。完整 TU 双架构编译只核交件 `report.json` 记录；本次独立执行限上述片段。

1. 扫 pin 124 份 `.inf`，另查 `.inx`、`.inf.tpl` 各一；主线相对 pin 未改这些文件。把有有效 `AddService=` 行的 51 份 `.inf` 与 `syssetup.inf` 及其设备清单取并集，**58 份**按原文喂同源解析器。共 111 行，11 行空服务名且无字段 3；其余 100 次引用均有目标节，97 次缺键，3 次同指唯一有键的节。按引用计数，未模拟逐机选型、整段循环或安装成功。独立检查四个必填项有 99 次满足；例外 `storahci.inf` 的数值定义在 `[Strings.0c04]`，其 CMake:11 的 `add_driver_inf` 已注释。
2. `syssetup/install.c:425–458,1086–1124,1679–1688` → `syssetup.inf:5–33` 列 25 份设备 INF，先装类，再按设备选择。类路径 `setupapi/devclass.c:804–844` 尝试可选 `ClassInstall32*.Services`，上述 25 份均无此节。其设备服务行共 53，8 行省第三字段，45 次具名引用必填检查通过，依赖均为 NULL。例 `display.inf:48–49` 首行是占位，不把后行计作实际执行。
3. 默认 `MS_TCPIP` 经 `syssetup/netinstall.c:77–97,478–501` → `media/inf/nettcpip.inf:237–295`，Tcpip、DHCP、Dnscache 三项原读值均 NULL，新读均成功、NULL、零分配。`btrfs.inf:31–32,58–59` 的 `DefaultInstall.Services` 和设备安装亦缺键。唯一显式键 `modules/rosapps/drivers/green/green.inf:43` 从 `blue,serial\0` 改为 `blue\0serial\0\0`；`ENABLE_ROSAPPS` 默认 OFF，green 的 CMake 也未投放该 INF。固定 S 的 OEM 展示替换规则不新增依赖指令。默认路径未见本改动引入的 INF 不兼容。

## 产物与许可

`dll/win32/CMakeLists.txt:194`、`setupapi/CMakeLists.txt:13–49` 将 `install.c` 和 `parser.c` 编入全系统 Unicode **setupapi.dll**；内部静态函数，不增导出，A/W 服务安装入口汇入 ExW，不受 Native 开关限制。`FOR all`、无 `NO_CAB`；按 `sdk/cmake/CMakeMacros.cmake:105–106,290–329,395–409`，BootCD 应进对应架构 `reactos.cab`，目录 2 即 `%SystemRoot%\System32`。这是源码归属，未作介质回读。

建议 `credit`：`SetupDependenciesR2 / ReactOS setupapi install.c, Copyright 2002 Alexandre Julliard for CodeWeavers, 2005–2006 Hervé Poussineau; LGPL-2.1-or-later (ReactOS COPYING.LIB), original notices retained`。文件头原样保留；不可套用集成工具的 MIT 或将该文件统标为 GPL。pin `COPYING.LIB` SHA-256 `42a43212349af1e133ee4d6c5324f474e79f4214d1a382135a5d78b90c8e88ea`。固定 S `Build/OEM/media.py:24–28`、`verify.py:87–90` 有 `/licenses/COPYING.LIB` 投放和等值检查。**发行边界**：本差分没有在修改文件中标明修改者及修改日期，OEM 展示变更表不能代替。依 `COPYING.LIB` §2(b)、§4，对外分发前应另以受审增量补足显著的修改及日期声明，并提供完整对应源码；不在本件或前像上补写后沿用本签。
