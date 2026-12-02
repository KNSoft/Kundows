# 100：已安装 ReactOS 中的 FltLib 差分

**同一 amd64 客体，旧 DLL 的 15 项都是 `E_NOTIMPL`；应用目录的 RC2+100 DLL 通过 15/15。** 专用探针从 FAT32 系统根 `C:\` 得到 `C:`。双 minifilter 下，全量探针从 **10 failures / 3 incomplete** 变为 **9 / 3**；两次仍退出 `1`。

## 比较的是哪两个 DLL

使用继承 RC2 FIRST 安装的独立子盘；内核和 services 沿用先前的卸载差分版本，在本次两轮之间不变。系统 FltMgr 始终 `RUNNING`；`QAFLTB`、`QAFLTA` 顺序不变，均为 frame 0、零实例。没有用本次的专题短序列重制系统。

| 实测输入 | SHA-256 |
|---|---|
| BASE：安装的 `%SystemRoot%\System32\fltlib.dll`，关机后读回不变 | `9b79aabe9e69526df7a6b53ae1334c12b918411d716c182ccdaa12deeec576f1` |
| NEXT：光盘 `NEXT\FLTLIB.DLL`（[RC2+100 构建树](VolumeDosName.md)） | `3b13e0a51ecbd964af9c39ffbb5afff9de274e5d4cdd42047c96d4f91fc8b9c3` |
| 两边相同的专用 `VDN.EXE` | `4909132f21b0be218a38bedfd14d53975371bc6785ea9481cfdf972cb0b2ca38` |
| 两边相同的全量 `PROBE.EXE` | `a4897483ea1c34df778df655b2f053729bca4b627909e9309be752382c1a85f9` |

差分光盘（非安装盘）SHA-256 为 `5b69aab1ca7b3cdeb11ac738f6787c074630ac83e6b09bb97c9f9fe263227b52`。四个独立进程的 `loaded=` 路径分别确认了系统和应用目录提供者。`RUN.CMD DIFF` 的退出码 `0` 只表示采集结束；下列判定来自回收的 stdout、逐进程退出码及[原判定器](../Tests/VolumeDosName/Judge.py)。

## 15 项实际结果

用系统 API 独立查得根、`\Device\HarddiskVolume1`、同卷 GUID 及首条挂载路径 `C:\`。BASE 每项都返回 `0x80004001`，进程退出 `1`。NEXT 如下，进程退出 `0`：

| 输入（容量单位：WCHAR） | NEXT 返回 |
|---|---|
| `C:\`（260）、`C:`（3）、`C:\` 精确容量（3） | `S_OK`，`C:` 加 NUL，无尾斜杠 |
| `C:\`，容量分别为 2、1、0 | 均为 `0x8007007A`；整个输出数组及前后 `0x5A5A` 哨兵未动 |
| 真实 Win32 GUID、NT GUID、实际 NT 设备名带/不带尾 `\` | 四项均为 `S_OK`，`C:` 加 NUL |
| 经查询确认不存在的 NT GUID / Win32 GUID | 分别为 `0x80070003` / `0x8007007B` |
| 不存在的 NT 设备、根下不存在的目录、空输入字符串 | 分别为 `0x80070003`、`0x80070003`、`0x800700A1`，不写输出 |

另一次只读扫描没有找到已存在但无挂载路径的卷，也没有找到仅目录挂载的卷。这两类没有客体结论；不存在的 GUID 不能替代它们。

全量 `scope=all` 的首处差异是系统根的 `FilterGetDosName` 从失败变为 `hr=00000000 name="C:"`。除提供者路径、这一项及汇总外，其余行相同。下一失败仍是缺名端口返回 `800700FF`，卷和实例枚举的 `First` 仍为 `80004001`。**少一个失败只证明卷名查询生效，不证明卷枚举、实例附加或 I/O 成功。**
