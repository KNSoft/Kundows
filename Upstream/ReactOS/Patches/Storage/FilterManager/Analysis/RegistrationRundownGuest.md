# 最终普通十一层：AMD64 差分客体验收

**通过。** 在封存 RC2-FIRST 安装的独立差分副本上，普通十一层的 AMD64 配套件完成了注册、按精确高度枚举、停止、同名重载，以及一次可选卸载拒绝后再允许的串行回归。ReactOS 源树为 `af7d4fd32740b4451e1072e5d5495f729dea74e8`，与[封版默认配置](OrdinaryEleven.md)相同。这次从已安装系统启动；[普通 OEM 空盘首次安装](OrdinaryOemGuest.md)以另一张介质和实装组件单独通过。

## 配套身份

ReactOS pin `4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6`。原 FIRST 安装器 SHA-256 为 `47e19c5f4dba960a78b8ef16dc6df4b25669fb8bf097bac2bb5fbd8239e3bc71`；此次差分部署包 SHA-256 为 `96c1123b8ed367d416f886e7ab742877fab50d7f60939e459b5a659fc87c2b84`。单 vCPU，使用 RC2 AMD64 `ENABLE_ROSTESTS=OFF` 配套件，保留 FIRST HAL。下表与[八件身份清单](../Tests/RegistrationIrql/Guest/EXPECT.TXT)在冷置、客体在线和关机后只读回收三个时点一致。

| 系统文件（相对于 System32） | 实装文件 SHA-256 |
|---|---|
| `ntoskrnl.exe`（实际是 MP 输出 `ntkrnlmp.exe`） | `672a7af527639946c7de5cc6adc6da3e70e26e19458e7ce3914f42dd9a481504` |
| `services.exe` | `82e684f51057cb0801189ec760488e186fac96987d93ee966c8b8074a6feb3b2` |
| `drivers\fltmgr.sys` | `3e6b2f28ff0463f26d280987a40ab666effdf1240ea632fe6f4ca490184f19c9` |
| `fltlib.dll` | `b604a6f7c6c7cde13859bc1ad730fcd9c5f698cd90563ef6592bba66bf33d5d4` |
| `fltmc.exe` | `983164fbe98cdeaec1fe9f9b226b510abab4092c2242ff16e8aabf91cefa0896` |
| `drivers\RegPassive.sys` | `804098fbce830898233609fc5f8f5345ee2b8acec6bdc63809211c4b09022b49` |
| `drivers\RegApc.sys` | `b3d13c5093ae59f0bc40b9de5f40e67c0f4db6e8dbba284c04be8dbaece9a665` |
| `hal.dll` | `c9364d0a9defcefa9406da697cf21ef642b0e649b91fb01a85a16ac913cb3745` |

在线模块表另证 MP/HAL、FltMgr 及两只 mini 的加载身份；按映射路径及 PE stamp/size/checksum 核过 SCM、系统 FltLib 和执行的 FltMC。表中 SHA 是**文件字节**，不是重定位后的内存哈希。

## 两种证据来源

1. **包内 `RegPassive`、`RegApc`。** 原 `SETUP`、`RUN`、`RELOAD` 三段退出码 `0/0/0`。旧式 `Instances\Selected` 与现代 `Parameters\Instances\Selected` 均按实际配置读取。公开 Aggregate Basic 依次为：空 → `RegPassive` → **`RegApc 0123456.8120`、`RegPassive 0123456.8110`** → 仅 `RegPassive` → 空。顺序按返回行核对，前后零都保留，各行实例数、frame 均为 0。先停 APC 再停 PASSIVE，SCM 均为 `STOPPED`。重载段在同一引导保留同一服务、键和 SYS：`RegPassive` 运行时按名查询成功、关闭句柄；停后新查询得到 `801F0013`、无有效句柄；同名再启后同高度可查，再停后再次缺席。
2. **独立 `QaRundP`、`QaRundA`。** 同一引导、同一套系统件，以匹配的 import lib 编译的 QA mini 在自身 `DriverEntry` 中对公开 `FltRegisterFilter` 前后取样。PASSIVE 为 **0/0**，APC 为 **1/1**，两者均从 0 入场、最后恢复 0；注册、精确高度查询和 start 均成功。停止回调实测在 IRQL 0，mandatory flags=1，注销返回；此后按名缺席。数值来自这些 mini 的独立记录，**没有包内 mini 的逐行串口记录**。

**可选拒绝与允许。** 在同次 `QaRundP` 加载上，系统 FltMC 首次显示 `0x801F0010`；flags=0、回调返回 `0xC01C0010`、未注销，SCM 仍 `RUNNING`，原高度可查。仅改该 mini 的许可值，再次可选卸载，flags=0、注销返回，SCM 为 `STOPPED`、新枚举为空。两次 CLI 进程均退出 0；允许段 SCM 的 `WIN32_EXIT_CODE` 字段为 31。先前直接调用未启用加载权限，`80070522`、未入拒绝回调（该段退出 48）；不把它计作 veto。匹配的 FltMC 回归段退出 0。

[客体复跑与离线核验](../Tests/RegistrationIrql/Guest/README.md)。本结果只涵盖普通串行路径，不把无行、`STOPPED`、模块不在清单等观测互换为“最后一条引用已释放”的证明；未在客体注入并发或测内核调度时限。
