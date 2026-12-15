# FltmcCommandsR2 — ReactOS R3 第 54 层用户态 CLI 独审

**限开发源码准入。** `FltmcCommandsR2.patch` 原件可直接接在第 53 层打包，以下 `after_tree` 可独立取作后缀前像。**首版不通过独立成品验收**：系统 CRT 会静默截断 Unicode 输出；默认管理员另起进程执行 `attach/detach`，预期缺少已启用的调用特权。

```text
before_tree: d0722da4d6a00851faff516a13f4b61ca2654031
after_tree: 8207d76d925648172a2386c87d06d19eb8ee81cc
patch_sha256: a72009106961d9804ff1516d0f8b70838184702eafe4934a73df4f2c53933b79
inverse: d0722da4d6a00851faff516a13f4b61ca2654031
repeat: 8207d76d925648172a2386c87d06d19eb8ee81cc
```

## 完整树与原件

核 `IntegratedBootR2` 清单 90/90、`FltmcCommandsR2` 17/17。私有完整索引从 ReactOS `4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6` 重放 Kundows `bcfeceb2b8d2def8737bce9ffb3c7e93756b2589` 前 18 项及已封 010 聚合，得到上述前像。逆 053 得交件原基线 `7e913e39148f279172baf72d8e95a0278f211c4f`，实放同一补丁得到原后像 `f6261d09cecff9feb1f1a6cbd8ad782dc1ed56a3`；两后像仅差 `drivers/base/bootvid/common.c`。

两处均以 `git apply --cached --whitespace=error-all` 逐步先检查再实放、逆回、再放、再逆回，`write-tree` 精确复现各自前后树；差分检查通过，`--binary --full-index --no-renames` 均逐字节等于原补丁。仅 `base/applications/fltmc/` 下 `fltmc.cpp`、`resource.h`、17 份 `lang/*.rc`（100644，+717/−220）；19/19 路径、模式、前后 blob 及实文件正逆字节相符。沿用 ReactOS fltmc 的 GPL、Ged Murphy 及译者署名。

## 产品阻断与实际权限

- **输出。** 同树 `dll/win32/msvcrt` 默认 `C` locale、文本 stdout 为 ANSI。`wprintf/vwprintf` 逐码元进 `wctomb`，遇 `>0xFF` 即 `EILSEQ → WEOF → -1`，在控制台最终写出之前就失败，重定向同样受影响（`locale.c:1542–1551,2151–2167`，`file.c:584,772–789,4225–4234,5241–5261`，`wcs.c:2104–2110,2161–2174`）。`fltmc.cpp:27–37,329–332,558–571` 忽略返回值：英文版也可只印出 `Attached instance: ` 就退出 0；中文资源可在操作名和错误码之前中断。须补齐控制台与重定向的 Unicode 输出及失败报告，区分“已挂接、显示失败”，不能据此重挂。
- **装卸。** FltMgr 须已运行（`hivesys.inf:2481–2485` 按需启动）。枚举需管理器读访问，变更需写访问；默认设备 ACL 给管理员完全访问，Everyone 的执行权不含数据读写（`ntoskrnl/io/iomgr/device.c:881–890`，`ntoskrnl/se/acl.c:90–103`）。`load/unload <服务名>` 沿用 `FilterLoad/FilterUnload`，仅尝试启用**本进程已有**的 `SeLoadDriverPrivilege`，查值失败现已关闭令牌。旧逻辑仍漏判 `TRUE + ERROR_NOT_ALL_ASSIGNED`；管理器仍复查，卸载还受服务和回调限制（`fltmc.cpp:57–136`，`advapi32/wine/security.c:389–404`，`Dispatch.c:591–615`）。
- **挂脱。** 管理员获授该权，默认登录时未启用。同一命令窗启动的下一进程从父进程复制令牌，**不继承前一次 `fltmc load` 子进程的调整**（`defltwk.inf:78`，`lsasrv/authpackage.c:1375–1385`，`ntoskrnl/ps/security.c:81–89`）。首版 `attach/detach` 和 FltLib 均不调权。管理器要求原调用者直接同步请求、有效令牌已启用该权；到此缺权为 `STATUS_PRIVILEGE_NOT_HELD → 0x80070522`、退出 1，也可能更早被拒（`management.c:315–326`，`Dispatch.c:413–422`，`ntoskrnl/se/priv.c:141`）。这是静态推断。默认桌面还须在每次调用中正确处理已有授权及未获授错误，保留全部系统检查，在客体验证默认登录、授权成功和缺权拒绝。

## 命令与同树行为

只读对照 Windows `fltMC.exe` 10.0.26100.9549 的 en-US 帮助资源（10.0.26100.1）及[公开用法](https://learn.microsoft.com/en-us/windows-hardware/drivers/ifs/development-and-testing-tools)。

- **入口。** 无参仍列 `filters`，保留 `volumes`、装卸及 `help [命令]`，支持 `/?`、`-?`，命令和开关忽略大小写。拒绝空值、`-` 或 `/` 起首的操作数、重复或多余参数。原恒返 0 改为成功、帮助、明确空表 0；操作、数据、枚举关闭失败 1（已有部分输出也算）；语法错 2。错误经 stdout 给操作和十六进制 HRESULT；`FormatMessageW` 忽略插入，Win32 拆低位、FLT 保留全码，系统文字仅尽力提供。
- **枚举。** `instances [-f Filter | -v Volume]` 二选一，省略则逐卷列实例。仅 Standard 的 First 遇 `E_INVALIDARG/E_NOTIMPL/0x80070032` 回退；此树实际为过滤器 Full、卷 Basic（仅 NT 名）、实例 Full（帧 `-`），无新版功能位或卷状态。仅 `ERROR_NO_MORE_ITEMS`（`0x80070103`）表示空或结束；父过滤器、卷不存在分别为 `0x801F0013`、`0x801F0014`，拒绝、父消失或 Next 失败均报错。按索引枚举，不保证并发快照。
- **游标与 UTF-16。** First 成功才交付句柄，失败由 DLL 关闭；管理器仅成功推进。短缓冲 `0x8007007A` 按所需字节或倍增扩容（1 KiB 至 128 KiB），First 重开、Next 原句柄重试。父子缓冲和句柄独立，核字段偶数偏移与长度、头界、跨度、链偏移及内嵌 NUL，`%.*ls` 有界；卷名临时补 NUL 后还原。逐层同族关闭、释放扩容块，主错优先（`fltmc.cpp:138–155,335–507`，`fltlib/management.c:96–172,417–496`，`Dispatch.c:185–197,266–289`）。
- **挂接。** `attach Filter Volume [-i Instance] [-a Altitude]` 两开关可换序；单独位置名为扩展。本树 [FilterAttach](https://learn.microsoft.com/en-us/windows/win32/api/fltuser/nf-fltuser-filterattach) 限唯一有效配置，显名须匹配。`-a` 原样传十进制串（至少一位 ASCII 数字、至多一个小数点），按有效数值比较；省名仍取配置默认名，显名可覆盖。须已启动且允许手动挂接，同卷名称或高度冲突均拒，覆盖名还跨卷查重。一次给足 512 字节，核非空、NUL 终止的实际返回名；成功但名无效报错，不重试。Windows 帮助列 `-a`；[FilterAttachAtAltitude](https://learn.microsoft.com/en-us/windows/win32/api/fltuser/nf-fltuser-filterattachataltitude) 文档仅建议调试使用。
- **分离与卷。** `detach Filter Volume [Instance]` 宜明写返回名。帮助称省名移除默认实例，但 [FilterDetach](https://learn.microsoft.com/en-us/windows/win32/api/fltuser/nf-fltuser-filterdetach) 与本树传 NULL 时选最高已发布匹配；无 QueryTeardown 或回调拒绝均可失败（`DiskLifecycle.c:358–428,658–717,800–809`）。限已发布卷，如 `\Device\HarddiskVolume27` 或单跳盘符 `T:`，可带尾反斜杠，不含目录、GUID 或任意文件系统。Native FAT 源码默认 OFF，普通树未设 `DiscoverDisk`；OEM ON 也要实际发布既有 FastFAT 卷（`DiskSource.c:42–67`，`VolumeName.c:91–136`）。

## 二进制与夹具证据

- 独立静态解析 i386 / amd64 实件。原后像收据的 441 / 407 项源码清单按正式树 blob 重算相符；产品 `/X` 同树 SDK/ATL，CLI `_WIN32_WINNT=0x601`，FltLib `NTDDI_WS03SP1`。两架构 CLI 的 IAT 均为 FltLib 18、MSVCRT 30、Kernel32 30、Advapi32 3；18 项均命中同架构 DLL 的 28 项 EAT，序号、导入库修饰与 `fltuser.h`、`fltlib.spec` 相符，无序号或延迟导入。子系统 5.02；须配固定 S 的 `0x600` 导出，`__CxxFrameHandler3` 不在两架构默认 `0x502` 规格内。17 语种各 27 个 ID 和格式参数齐，两份 `fltmc.exe` 仅 en-US。
- 两架构收据是**同一套 107 组**：各 226 步，退出 0/1/2 各 38/34/35 组。逐例名称、步数、退出码与脚本相符，两侧输出摘要一致。夹具以 WDK/ATL、`/MT` 另编同一源码，用管理与令牌替身、普通文件游标，强制 `_O_U16TEXT`（`Fixture.cpp:182–207`）。可证参数、重试、清理、坏记录及英中格式等脚本行为，不能代证系统 CRT、真实权限或管理器运行。本审仅重放源码、静态核件，未运行产品或夹具，未调权或登录客体。
