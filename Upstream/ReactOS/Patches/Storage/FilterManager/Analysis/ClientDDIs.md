# 090：默认端口安全描述符与五个基线锁入口

> 下文的专题短序列、树及 23 → 28 个导出专指 `294b3788`；合流配置见[专题索引](../README-S.md)。

两份 090 改的是三个 FltMgr 源文件，不改内核。默认安全描述符原本是两个有名无实的出口；旧式 push lock 则是部分函数已有实现、客户端却无法按名链接。两份补丁可以独立应用。此分支在 005、045 后按下表顺序登记：

| 补丁 | SHA-256 | 作用 |
|---|---|---|
| [090-DefaultPortSecurity.patch](../Development/Layers/026-090-DefaultPortSecurity.diff) | `ba3d3f97a5b6a86e2accadedf7e4a739eb0e3dfee111822fe8164f5db6f275d4` | `Misc.c`：实现既有的 `FltBuildDefaultSecurityDescriptor` 和 `FltFreeSecurityDescriptor`。 |
| [090-PublicPushLocks.patch](../Development/Layers/027-090-PublicPushLocks.diff) | `eba0473134e766208cb00e24f97dabcb87b83116ff95bafaeb4af21419570662` | `Object.c`：补初始化、删除；`fltmgr.spec`：导出五个基线名字。 |

在 [ReactOS pin `4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6`][pin] 上叠加本分支默认 amd64 清单，源树为 `d290392735050bd3e2ba62f29d4267be8a598cc1`。`Misc.c`、`Object.c` 的原 GPL 许可和 Ged Murphy 署名保留。测试目录中的 MIT 许可只适用于原创夹具。

## 两项改动如何使用

* **端口描述符。** [Build][sd] 成功时交付绝对安全描述符和显式非 NULL 的 DACL；LocalSystem、BUILTIN\Administrators 各有一条允许 ACE，掩码就是调用者的 `DesiredAccess`。`FLT_PORT_CONNECT` 不会扩大成 `FLT_PORT_ALL_ACCESS`。描述符与 ACL 位于一次分页池分配中，成功后用配对的 [Free][free] 释放；构造失败不发布半成品。两个入口均要求 IRQL ≤ APC_LEVEL。该结果不验证真实端口连接、收发或断开。
* **旧式锁。** [初始化][init]在发布前清零调用者提供的、按指针宽度对齐的锁字。共享和排他取得沿用 pin 的快慢路径；取得线程先进入普通临界区，之后由同一线程配对释放、离开临界区。已有外层临界区时，只退回进入前的嵌套深度。[删除][delete]要求调用者已阻止新使用者并排空持有者、等待者；它不释放调用者的存储。五个入口均可在 ≤ APC_LEVEL 使用。
* **导出身份。** 对本分支前缀，实际 x86/amd64 PE 对照为 **23 → 28** 个具名导出，原有名字和序号不变（建/释描述符仍为 4、5）。新增 64–68 依次是 `FltInitializePushLock`、`FltAcquirePushLockExclusive`、`FltAcquirePushLockShared`、`FltReleasePushLock`、`FltDeletePushLock`。这些是 ReactOS 编号，客户端按名链接。见[实际编译、IAT 及宿主契约测试](../Tests/ClientDDIs/README.md)。

## 原版客户端仍缺什么

[自有 ClawSandbox 样品](ClawSandbox.md)固定为 `17a64e8cadac2ca925a1a1305977de0a69b218db`。其 AMD64 SYS 硬导入 19 个 FltMgr 名字和 20 个内核名字。**实装 RC1** 的 FltMgr 匹配 12/19；在同一安装的独立副本只替换为 **RC1 + 两份 090** 的 FltMgr 后匹配 **14/19**。改善的只有 Initialize 和 Delete；原 SYS 导入的是 **Ex** 取得/释放，而非本次导出的三个单参数例程。

| 提供方 | 仍缺的名字 | 契约边界 |
|---|---|---|
| FltMgr | `FltAcquirePushLockExclusiveEx`、`FltAcquirePushLockSharedEx`、`FltReleasePushLockEx` | WinBlue 的双参数锁，包括默认 AutoBoost；不能用旧锁别名代替。[WDK、Windows 与 pin 对照](ExtendedDDIs.md) |
| FltMgr | `FltGetRequestorProcessId` | 需要真实操作的请求者上下文；常量零或当前工作线程的 PID 都不能代替。 |
| FltMgr | `FltGetVolumeFromFileObject` | 需要从真实文件对象找到相应 frame 的活动卷，并交付可释放的卷引用。本分支不提供该卷层。 |
| `ntoskrnl` | `PsSetCreateProcessNotifyRoutineEx`、`SeLocateProcessImageName`、`ZwGetNextProcess`、`ExAllocatePool2` | 分别涉及扩展进程通知、映像名称、进程句柄迭代和带标志的池分配。pin 有部分相关内部实现，不等于已导出客户端所需 ABI；090 未改变这四项。 |

[来宾原始首错对照](ClawSandboxGuest.md)确认 `FltInitializePushLock` 已不再阻断绑定，新首报为 **`fltmgr.sys!FltAcquirePushLockExclusiveEx`**。另外的缺项来自静态导入/导出比对，不能推定其报错顺序。客户端未进入 `DriverEntry`，本次没有注册、卷实例或文件 I/O 的通过结论。

[pin]: https://github.com/reactos/reactos/tree/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6
[sd]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltbuilddefaultsecuritydescriptor
[free]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltfreesecuritydescriptor
[init]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltinitializepushlock
[delete]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltdeletepushlock
