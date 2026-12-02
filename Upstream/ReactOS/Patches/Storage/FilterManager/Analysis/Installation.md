# Filter Manager：普通安装的复制路径与服务配置

ReactOS [`4fbbefd6`](https://github.com/reactos/reactos/tree/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6) 的 BootCD 有 `fltmgr.sys`，但文本模式 Setup 没有把它列入硬盘安装队列。修前，从空盘装到首次桌面可以查到 `fltmgr` 服务，却在它的 `ImagePath` 找不到文件。[005 补丁](../005-InstallFltMgrDriver.patch)只补这一条复制记录；既不预加载驱动，也不改变它按需启动的配置。

## 为什么光盘上有，安装后却没有

* **驱动是散件。** `drivers/filters/fltmgr/CMakeLists.txt` 用 `add_cd_file(... DESTINATION reactos/system32/drivers NO_CAB FOR all)` 将文件列入介质。amd64 BootCD 中可见 `amd64\system32\drivers\fltmgr.sys` 和 Live 树的 `reactos\system32\drivers\fltmgr.sys`。生成这些文件的 CMake 宏不生成普通安装的 SIF 复制行。
* **Setup 按清单复制。** `base/setup/lib/install.c` 中，`PrepareFileCopy` / `PrepareCopyInfFile` 枚举 `[SourceDisksFiles]` 等节；它们不递归复制光盘的驱动目录。补丁在 `boot/bootdata/txtsetup.sif` 的公共节加入 `fltmgr.sys   = 1,,,,,,,4,,,,1,4`，原文件名不变。源盘号 `1` 经架构节解析为 `\amd64`（x86 为 `\i386`），目录号 `4` 为 `system32\drivers`。字段 7 留空；只有 `x` 才会让 `SetupLdrScanBootDrivers` 把它纳入安装器预加载表。
* **DLL 走另一条路径。** `fltlib.dll` 在 `reactos.cab` 中，旁置的 `reactos.inf` 已有 `fltlib.dll=2`，即 CAB 的 `system32`。散件 SIF 的目录编号和 CAB 的编号是不同的表；不能靠修改 DLL 的 CAB 条目修复 SYS 的安装。
* **服务键与文件复制独立。** `boot/bootdata/hivesys.inf` 建立 `HKLM\SYSTEM\CurrentControlSet\Services\fltmgr`：`Type=2`、`Start=3`、`ErrorControl=3`、`Group=FSFilter Infrastructure`、`ImagePath=system32\drivers\fltmgr.sys`。所以文件即便缺失，SCM 仍能报告一个未启动的服务。组名不代表自动加载，`ErrorControl` 也不是启动请求。

## amd64 首装证据

两次均为独立空盘、普通文本模式 Setup 并从安装后的 FAT32 系统盘启动。在首次桌面、手工复制或启动驱动之前采集服务配置与状态，再从关机后的系统卷只读核对文件。

| 安装介质 | `%SystemRoot%\system32\drivers\fltmgr.sys` | `%SystemRoot%\system32\fltlib.dll` | 首次服务状态 |
|---|---|---|---|
| 修前诊断盘 | 缺失 | 已安装，SHA-256 `f9c927200641423d47ce975db55350ac7ef7854f0b5e94de7efa73cfdbe170c7` | `DEMAND_START`，`STOPPED` |
| RC1 完整 BootCD | 已安装，54,272 字节，SHA-256 `a9874b3a7ab5ec1f7668002f44a14827c6bdb16c68397df5f0ff778cc6aa6bb0` | 已安装，17,408 字节，SHA-256 `88e9918ce06a7941a6aa57a3f3cd2edca6176b1c775515fc6afab24eafc5946c` | `DEMAND_START`，`STOPPED` |

修前诊断盘 SHA-256：`a858fc879f169cd03d6afea604592255c45b04cf63ac4d0e57164803e98fa5b5`。RC1 安装盘 SHA-256：`49b2525686c27a0b9ce21132a88097daae2423ff6dc23f021dcd6fe0d7e67b1f`；该盘的 SYS 散件及 CAB 内 DLL 与首次安装后系统卷中的文件逐字节匹配。RC1 还含其他代码改动，并非 005 单独构建的介质。这里验收的是**普通安装的复制落点和首次服务状态**，不以这些二进制哈希作其他构建的固定期望，也不据此判定驱动启动或过滤功能。

## 如何复核

1. 在干净的独立 checkout 中按[构建说明](../../../../../../Docs/Building.md)生成 amd64 Debug BootCD。检查光盘本身的 `amd64\txtsetup.sif`：公共 `[SourceDisksFiles]` 下只有一条 `fltmgr.sys`，无预加载标志。记录安装 ISO、架构目录 SYS 散件、CAB 内 DLL 的哈希。
2. 从该盘向空磁盘执行普通 Setup，移除光盘，从系统盘启动。在手工拷贝文件、`sc start` 或安装客户驱动之前执行 `sc.exe qc fltmgr` 和 `sc.exe query fltmgr`，保存 `BINARY_PATH_NAME`、`START_TYPE` 和 `STATE`；无客户的新装预期为 `3 DEMAND_START` 和 `1 STOPPED`。
3. 在系统卷上核实 `%SystemRoot%\system32\drivers\fltmgr.sys` 及 `%SystemRoot%\system32\fltlib.dll`，与**本次安装介质**的相应成员比对。换安装根时使用实际的 `%SystemRoot%`。光盘有文件、Live 环境能找到服务或事后手工复制，均不能替代首次安装的观测。其他架构需另行做来宾安装验证。
