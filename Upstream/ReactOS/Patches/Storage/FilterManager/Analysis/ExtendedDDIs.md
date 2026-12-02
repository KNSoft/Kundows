# 旧式 Flt 锁与 WinBlue Ex 锁不是同一个契约

[090](ClientDDIs.md) 提供的是单参数锁。[原版客户端](ClawSandbox.md)虽然在源码中使用单参数写法，但其 WDK `10.0.26100.0`、`NTDDI_VERSION=0x0A000010` 的构建把调用重定向到三个双参数 Ex 入口。对固定样品 AMD64 SYS 的静态检查中，20 处调用传的第二参数均为 `0`；这不是运行轨迹。

| 客户端目标或参数 | 能确认的含义 |
|---|---|
| WS03 SP1 / Win8 | 对同一公开头文件的旧式调用，IAT 是单参数共享、排他及释放。 |
| WinBlue（NT 6.3）及以上 | WDK 默认把这些调用重定向为 Ex，传入 `Flags`。`FLT_SKIP_PUSH_LOCK_REDIRECTION` 取消重定向；`FLT_MGR_LEGACY_PUSH_LOCKS` 还会隐藏 Ex 声明。x86 的旧符号为 `@4`，Ex 为 `@8`。 |
| `Flags=0` | 允许当前持有参与默认 [AutoBoost][boost]。不意味着每次必然升优先级，也不意味着可忽略调度行为。 |
| `FLT_PUSH_LOCK_ENABLE_AUTO_BOOST` / `FLT_PUSH_LOCK_DISABLE_AUTO_BOOST` | 前者已弃用；后者选择禁用跟踪。取得和释放必须使用配对模式；共享/排他协调和正常 APC 配对仍须成立。 |

**Windows 静态证据。** [已识别的 `fltMgr.sys`](KernelReference.md)（AMD64，固定 PE `10.0.26100.9974`）：Ex 排他/共享取得（RVA `135E0`/`12D70`）先进入临界区，再按 DISABLE 位把模式传给内核；释放（`12BF0`）也选择相应模式，再离开临界区。同一映像的三个真实旧出口固定走禁用模式。这个样本解释了 ABI 差别，不是对所有版本或实时调度的测量。

**ReactOS 边界。** [pin 的 push lock][lock] 维护锁字、共享计数及等待者；[唤醒等待者的 gate][gate] 不等于在等待期间给现有持有者维持优先级下限。pin 的 5.2 路径没有对应的调度器持有关系和释放撤销机制。三个 Ex 接口返回 `VOID`；仅实现互斥、忽略 `Flags` 或提高导出版本，均不能实现公开契约。这里没有新增 Ex 导出。[只读 WDK 链接矩阵](../Tests/ExtendedDDIs/README.md)可验证名字及调用规约，不测 AutoBoost。

**请求者 PID 是另一个缺项。** [`FltGetRequestorProcessId`][pid] 返回与该次 I/O 关联的请求线程所附着进程的 32 位 PID，无关联线程才返回 0。Windows 样本的 IRP 路径取原请求再查询进程，非 IRP 路径依赖投递时的上下文。pin 的 [`IoGetRequestorProcess`][irp] 接受有效 IRP，不接受 `FLT_CALLBACK_DATA`；`Thread->Cid` 或执行回调的当前工作线程也不能普遍代表请求者。本分支没有提供或验证真实 I/O 回调投递，也不导出 PID 的替代实现。

[boost]: https://learn.microsoft.com/en-us/windows/win32/procthread/priority-inversion
[lock]: https://github.com/reactos/reactos/blob/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6/ntoskrnl/ex/pushlock.c
[gate]: https://github.com/reactos/reactos/blob/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6/ntoskrnl/ke/gate.c
[pid]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltgetrequestorprocessid
[irp]: https://github.com/reactos/reactos/blob/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6/ntoskrnl/io/iomgr/irp.c
