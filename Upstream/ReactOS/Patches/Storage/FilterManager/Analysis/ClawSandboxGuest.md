# ClawSandbox：ReactOS RC1 的首次加载错误

**原版 CLI 安装服务成功；驱动启动失败。** RC1 内核实际报告不能从 `fltmgr.sys` 绑定 `FltInitializePushLock`。GUI 另有独立的用户态加载错误：`USER32.dll!GetDpiForWindow`。这两个错误来自不同的映像和加载器。

## 哪个系统、哪个样品

测试在同一历史 RC1 安装的两个独立 amd64/FAT32 副本上进行：一个正常启动，另一个用安装自带的调试启动项记录首次加载。上游 ReactOS pin 为 `4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6`，RC1 应用其补丁后的树为 `d44f4b2a0835c6e2780d74cd4a35510228bc4d0d`，[安装盘](Installation.md) SHA-256 为 `49b2525686c27a0b9ce21132a88097daae2423ff6dc23f021dcd6fe0d7e67b1f`。这是该历史映像的结果，不是本提交构建的映像。

两个系统盘读回的 `fltmgr.sys` SHA-256 均为 `a9874b3a7ab5ec1f7668002f44a14827c6bdb16c68397df5f0ff778cc6aa6bb0`，`user32.dll` 均为 `a74562ebe6809606ae66071a4340027591980001f0eff463ae17b32416a4863e`。客户端的 SYS、DLL、CLI、GUI 均与[外部样品清单](ClawSandbox.md)一致。

| 阶段 | 来宾实测 |
|---|---|
| 初态 | SCM 没有 `ClawSandbox` 服务；原版 CLI 的 `status` 输出 `not installed`，退出 `0`。按需启动的 `FltMgr` 从 `STOPPED` 变为 `RUNNING`。 |
| 原版 CLI 安装 | `ClawSandbox.exe install` 退出 `0`。`sc qc` 与注册表确认类型/启动/错误控制为 `2/3/1`，依赖 `FltMgr`，`ImagePath` 指向本次 SYS；`Parameters\Instances` 的默认项为 `ClawSandbox Instance`，altitude 为 `370131`，flags 为 `0`。此时创建的是服务配置。 |
| 原版 CLI 启动 | `ClawSandbox.exe start` 打印 `The operating system cannot run %1.`，进程退出 `182`。随后服务仍为 `STOPPED`，SCM 的 `WIN32_EXIT_CODE=1077` 是状态查询字段，不是该 CLI 的退出码。 |
| 独立副本的首次加载 | 重新安装同一样品，以 `fltmc load ClawSandbox` 发出第一次加载请求。它打印 HRESULT `0x800700B6`，进程却退出 `0`。同次内核日志报告 `MiResolveImageReferences` 返回 `0xC0000262`，点名 `fltmgr.sys!FltInitializePushLock`。管理器正在运行，缺的是导出，不是驱动文件。 |
| 原版 GUI | `Launcher.exe status` 创建了子进程，子进程退出 `128`。诊断副本的 NTDLL 点名 `USER32.dll!GetDpiForWindow`，进程初始化状态为 `0xC0000139`。这项用户态依赖没有阻止 CLI 安装。 |
| 清理 | 两个副本均在确认服务停止后执行原版 `uninstall`，退出 `0`；随后 SCM 查不到服务，CLI 再次输出 `not installed`。 |

对同批 PE 的**静态对照**还显示：SYS 向 FltMgr 导入的 19 个名字中缺 7 个，向 MP 内核导入的 20 个名字中缺 4 个；GUI 还导入了 RC1 USER32 没有的 `AdjustWindowRectExForDpi`。这些是导入/导出集合差异；只有表中两个首错有对应的来宾加载器记录。

驱动在进入 `DriverEntry` 前已失败，未达 `FltRegisterFilter`，**没有产生该产品的卷实例，未验收受过滤 I/O**。默认实例键、停止服务的清理成功、旧 CLI 的空白实例列表，都不能替代注册、附加或卸载回调证据。
