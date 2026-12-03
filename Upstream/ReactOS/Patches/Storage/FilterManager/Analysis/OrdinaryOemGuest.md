# Kundows 0.1.0：普通十一层 x64 Debug OEM 空盘验收

**通过。** 从空盘安装至默认 `C:\Kundows`，系统盘首次桌面的 FltMgr 为 `Type=2 / Start=3 / STOPPED`。随后在同一安装上显式启动 FltMgr，公开查询和枚举验证了 `RegPassive` 的精确高度及停止后的缺席；系统 DLL 的两个 DOS 盘名查询均成功。原 QA 包装退出 **21**，判定依据见下。

## 介质和首次启动

`Configure.cmd x64 Debug` → `Build.cmd x64 Debug -OEM=Kundows` → `MakeISO.cmd x64 Debug`。卷标 `KUNDOWS`，ISO SHA-256 **`2732440e4c95d1185f7e35bf4586974558f276a37345a5d821ebdb245f3155fd`**，根 `version.json` 为 Kundows `0.1.0` / ReactOS `0.4.17-dev`。候选构建清单 SHA-256 `a9b10a4b4b43673ea034ee840d79d145695a5e5b5c1d13a158a7eb754162e1ac`，介质对应的 Kundows 源码树 `2c83e6a45a839d4c104d64f1e660a3ee70230d8b`。固定 pin `4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6` 上应用普通 Series 后，ReactOS 功能树为 `af7d4fd32740b4451e1072e5d5495f729dea74e8`；OEM 构建另生成产品头。

Gen 1 BIOS、1 vCPU、1 GiB；唯一的 4 GiB 盘为独立 RAW 盘，无分区或父盘。第一次菜单超时选中 Live，重启后复查仍为空盘。实际从 **Kundows Setup (Text Mode)** 创建 MBR/FAT32 分区，保留默认安装目录；文本安装结束重启时弹出 ISO。从硬盘完成图形安装并进入首次桌面，`SystemSetupInProgress=0`，Setup 日志记录 `Installing Kundows done`。

首次桌面先运行 `sc qc FltMgr`、`sc query FltMgr` 和文件检查，三项均返回 0。服务为文件系统驱动、需求启动，组 `FSFilter Infrastructure`，`ImagePath=system32\drivers\fltmgr.sys`，`STATE=1 STOPPED`（`WIN32_EXIT_CODE=1077`，`SERVICE_EXIT_CODE=0`）。这时尚未挂 QA 介质或启动管理器。关机后只读核对当前 `SYSTEM` ControlSet 及五个生产文件，安装判定器退出 **0**。

| 首次安装文件（相对 System32） | 对应构建／介质成员 | 实装 SHA-256 |
|---|---|---|
| `ntoskrnl.exe` | `ntkrnlmp.exe`（MP） | `abb826b0fdd12366e8b7f8f722eaafbcb3e93bcde1b5bc9e3b600a2708fd1012` |
| `services.exe` | `services.exe` | `c9ef5b591f6c1e5afe8e87b21fd9c5cb8b3c92c78fbdda5375e7656096dcb51a` |
| `drivers\fltmgr.sys` | `fltmgr.sys` | `350df2967713744dae1461dcb212b9ca44a4b7f4d32e7b425b755fc54dc6b9f7` |
| `fltlib.dll` | `fltlib.dll` | `c10f9e21801bea6b4335e393d48496e853f440e0beb12bddc3cd6a9eef185fbb` |
| `fltmc.exe` | `fltmc.exe` | `80d083f9680c184f73070f42af644c0cad8443aa2e5b1b29ad289a611e1bcb3a` |
| `hal.dll`（另核，不计入上述五件） | `halmp.dll` | `524b691ad5be4270b13829b650b307a1a9d14a978dc898650150af6dde83ba15` |

## 首检后的公开工作负载

在同一系统盘再次启动后才提供只含 QA 工具和 mini 的数据介质。开始时模块表没有 FltMgr，SCM 仍报 `STOPPED`。显式 `sc start FltMgr` 返回 0，随后为 `RUNNING`，模块表可见系统目录的 FltMgr，公开枚举为空。

- 普通 PASSIVE mini 使用该 OEM 构建的 import lib，仅产品守卫选择 `Kundows`。启动 `RegPassive` 后，系统 FltLib 的 `FilterCreate / FilterGetInformation / FilterClose` 成功；按名与 Aggregate Basic 枚举各返回 **`RegPassive / 0123456.8110 / 0 instances / frame 0`**。系统 `fltmc.exe filters` 也列出该行，退出 0。SCM 和系统 FltLib 的映射路径及 PE 头与实装文件吻合。
- `FilterGetDosName` 的两个输入 `C:\` 与经 `QueryDosDevice` 解析的 `\Device\HarddiskVolume1` 分别返回 `S_OK`、`C:`。
- `sc stop RegPassive` 返回 0，SCM 复查为 `STOPPED`，模块表不再有该 mini。新 `FilterCreate` 返回 `801F0013`、无有效句柄；`FilterFindFirst` 返回 `80070103`、无行。系统 CLI 输出 `0x80070103`、没有该行，CLI 进程退出 0。另行删除服务成功，查询返回 `1060`；FltMgr 仍为 `RUNNING`。关机后六个文件与首次读回逐字节相同。

**为什么产品通过而包装退出 21：** 停止后的负向 `find` 没有匹配，输出只有文件标题，但实际 `ERRORLEVEL=0`。`SMOKE.CMD` 因而提前退出 21，没到删除分支；原结果未覆盖或改记为 0。缺席由新按名查询、空枚举、CLI 原文和 SCM 状态独立确认，清理由单独的删除结果确认。

[编译探针、分步复跑与只读复核](../Tests/RegistrationIrql/Oem/README.md)。本次覆盖这张 x64 Debug BIOS 镜像的空盘安装与上述串行路径。APC 注册、同名重载和可选卸载的证据见另一套件的 [AMD64 差分客体验收](RegistrationRundownGuest.md)。
