# Filter Manager 操作调度核心（协议 v1）

独立静态 C 库，由一个[核心翻译单元](src/dispatcher.c)和一份[接口头](include/kfd/dispatcher.h)组成。使用方链接 CMake 目标 `kfd_dispatcher` 并 `#include "kfd/dispatcher.h"`，两端使用同一份头、目标 ABI 和编译约定。`kfd_*` 是 provider 与核心之间的源接口，不是公开的 WDK 二进制接口。核心无堆分配、全局可变状态、OS 头、线程、锁或等待；本模块不包含内核适配器，也未接入系统默认构建。

## 一笔请求如何走完

1. **注册前**：provider 解码并检查完整注册表（含版本、终止项、重复 major、保留域），对每项调用 `kfd_negotiate(profile, registration)`。逐项成功后才能原子发布整张表。结果是 `kfd_rc`，不是 I/O 状态。
2. **准入时**：provider 选择一个已发布的卷/帧代及真实下邻，取得该操作的**完整**快照，按 altitude 从高到低给出 `kfd_binding[]`。核心按数组顺序消费，不排序、不解析名字。`binding` 包含当前实例的对象与 native 回调绑定。`request` 指向稳定的请求信封：真实 CBD/IOPB、原请求者来源、参数/缓冲区、完成和下传所需状态。thunk 负责把允许的参数修改送到下一个回调/下层，并同步 IoStatus；不得用当前 worker 的身份替换请求来源。
3. **转移所有权**：零初始化 `kfd_operation`，提供独占 `kfd_frame[]` 工作区。`kfd_admit` 在调用任何 hook 之前验证整个 packet。只有 `KFD_OK` 才转移一个已取得的 aggregate lease，此时是 `KFD_READY`。失败时不调用 `finish` 或 `put`，调用者原样回滚其全部引用、处理入站 I/O；绝不能误解成无过滤器并透传。每笔最多 `KFD_MAX_LAYERS`（64）层，每个有 post 的层预留一帧；无 post 可以 `NULL, 0`。容量不足整笔拒绝，不截断快照。准入实例之前也须预算最坏深度。
4. **运行**：离开准入锁，用独占的请求执行权调用 `kfd_start`。`KFD_RUNNING` 是调用栈内的瞬态。成功返回后检查 `op.phase`：可能已交付，也可能是在等一个具体持有者。`KFD_OK` 不代表下层成功。

| 决策 / 等待点 | 谁接手，下一步是什么 |
|---|---|
| `KFD_PRE_SKIP` / `KFD_PRE_POST` | 前者不订阅；后者保存本层和可空 context，继续向下。仅注册 post 的层隐式订阅，context 为 NULL。 |
| `KFD_PRE_COMPLETE` | 用 pre 的最终 `status` / `information` 完结；跳过本层 post、所有更低层和下传，只展开上方已订阅的 post。 |
| `KFD_WAIT_PRE` | pre 持有者用该次 ticket 调 `kfd_resume_pre`：SKIP、POST（可带 context）或 COMPLETE（必须有最终 IOSB）。不能再次 PEND。 |
| `KFD_WAIT_LOWER` | 只下传一次。同步 `KFD_LOWER_DONE` 必须提供**实际完成**的 IOSB；`KFD_LOWER_PEND` 留给持有者以 `kfd_complete_lower` 交回实际结果。下传函数的返回状态本身不是 IOSB。 |
| `KFD_WAIT_POST` | post 由低到高，每帧在调用前弹出。允许的 `KFD_POST_PEND` 把这一层的处理权留给其 worker；`kfd_resume_post` 带回工作 IOSB，接着展开上方，不重调本层。 |
| `KFD_DELIVERED` → `KFD_RETIRED` | 最后调用 `finish(request, outcome)` 一次，再调用 `put(lease)` 一次。两者均已返回才是 DELIVERED；执行者重新取得 gate 锁，调用 `kfd_retire` 一次，才减去活动名额。 |

`outcome.lower` / `has_lower` 单独保存真实下层的 32 位状态位型和指针宽 `information`。post 看到并可修改的是工作值 `final`，上层拿到下层 post 修改后的值；没有 post 修改就逐位保留。pre 提前完结时没有 lower。不能用 `STATUS_PENDING` 作为一次完成的最终状态。

## 能力和违约

`kfd_profile` 是**适配者**能保证的版本、路径、major 和延后能力；`pre_results` / `post_results` 是该注册可能产生的全部结果（含 resumed pre）。建议在注册时保存已协商的不可变描述符，准入只引用它。v1 接受普通非分页文件 IRP 的 CREATE、READ、WRITE、SET_INFORMATION 调度，操作注册 flags 为零；可分别协商 `KFD_DEFER_PRE`、`KFD_DEFER_LOWER`、`KFD_DEFER_POST`。这些 tag **不等于** WDK 数值，不能 cast。实际下邻可能 pending 时必须能够接收其完成事件，即使所有 mini 都只做同步决定。

原生 WDK 操作表没有“可能返回的所有状态”字段。不得从服务名、曾经一次同步返回或函数指针非空推断这个掩码。对不具备完整契约的原生客户，适配者须能保证它的所有合法行为；否则在注册/绑定前拒绝。比如可能请求 `FLT_PREOP_SYNCHRONIZE` 而适配层无法保证线程/IRQL，就在协商时报告 `KFD_PRE_OTHER`。Fast I/O、FSFilter、分页、强制 detach 的 draining post、副本 CBD、尚不能正确捕获的参数/来源或所需原生模式也不能标作已支持的普通路径。`KFD_OTHER_PATH`、未知能力位、未知 major、非零操作 flags 或未知结果位均被拒绝。路径/调度/卷准入条件不满足时不发布该能力，不能只处理一部分安全相关操作。

意外值不转换成 SKIP。已启动的回调违约会得到 `KFD_E_PROTOCOL` / `KFD_FAULTED`：停止前进，不猜是否还有 worker/下层持有请求，不代其完成或放引用。`fault_site`、`layer`（仅 pre/post）、`ticket` 可用于定位。异常 pre 给出的 `unclaimed_context` 未转给 post，仍须由提供它的所有者收回。**只有适配者证实该次所有者已交回、不再访问请求且已处置这类 context**，才可 `kfd_recover_fault`：下传过的 lower fault 必须给真实最终 IOSB；没送出才传 NULL。其它 fault 传 NULL。此后只展开尚欠的上层 post，最终固定 `KFD_STATUS_PROTOCOL_ERROR / 0`。无法证明交回时保持隔离且 gate 不能排空；超时不是证明。这是异常处理，不是让不受支持的注册先通过的后备模式。

## 引用、并发和停止：provider 必须履行的条件

| 资源 | 持有和释放 |
|---|---|
| packet lease | provider 先取得这一代下邻、快照中的每个实例、操作 rundown（包括实际可调用的代码）、及请求所需的引用。单独延寿实例存储不够。packet、数组、描述符和 hook 在 `put` 以前保持不可变、可用；通过 `request` 所指的 CBD 可变。`put` 只放还已经取得的引用，不同步等待自身所在的 rundown。 |
| 请求及执行记录 | 从准入到返回 `finish` 前保持原请求有效；`finish` 是唯一向原生完成机制交回最终结果的入口。`put` 的 cookie 不得依赖已经完成的原生 IRP 仍可解引用。**执行记录 / gate / provider 本身的执行引用独立于 packet lease**，即使 `put` 释放 packet，它们也至少活到 retire 返回。hook 参数中的临时 IOSB、ticket 指针或 context 输出槽均不可留存。 |
| 正常 completion context | 只有成功的 POST 订阅才转移给对应 post；core 原样带回一次，不复制对象、不代 free。post 接手清理；若 post 延后，其持有者必须在交回前完成清理。provider 的引用保持代码可运行。 |
| ticket / 异步事件 | 映射到 **gate 代地址 + 单调请求号 + 本次回调轮次**。复制值；过期/重复/错误 phase 返回 `KFD_E_TICKET` 或 `KFD_E_STATE`，没有副作用。票据不是内存引用、身份认证或锁。入队前独立引用执行记录/目标，来源只能是确实拥有本轮的 native 完成路径；迟到事件舍弃后也要放该事件自己的引用。 |

**后续层出错不撤销已转移的 context。** 例如 `kfd_resume_pre(..., KFD_PRE_POST, ctx, ...)` 可先完成订阅，随后在同一次调用的下传阶段返回 `KFD_E_PROTOCOL`。此时 `fault_site == KFD_SITE_LOWER`，该层仍欠一次 post；调用者不能按最外层错误码取回或释放 `ctx`。

* **准入锁**：同一把短锁串行化同代的 `kfd_admit`、`kfd_stop`、`kfd_drained`、`kfd_retire`。`admit` 不进入任何 hook。先在 membership/发布锁保护下安全取得/保住代和快照，协调 stop 与从可发现集合摘除。尚在构造或正回滚的临时快照由 provider 自己的构造 rundown 计数，core 的 `active` 不包含它们。锁内不调用 mini、不送下层、不等事件/排空。
* **每笔请求一个逻辑执行者**：`start/resume/complete/recover` 及任何 `op` 读写（包括 `retire`）不能并发或递归。取得执行权所需的短锁须在调用这些函数前放开；不要在整个调用外面包一个 mutex。不同请求可以同时运行，原生回调可产生其它 I/O。一个可用的适配方式是：发出回调前在 native 映射中发布“本轮 ticket + 受引用的信封”；早到的同线程/跨线程完成只发布一条已复制参数的事件。事件发布与领取执行权必须有 release/acquire 关系。在上个核心调用**整个返回后**，在同一短锁下检查邮箱并交接/释放执行权，防止丢唤醒。下传若内联完成，可由 thunk 独吞该事件并返回 DONE，或返回 PEND 再投递，不能两路都拥有原生完成权。不得阻塞等待仍须本执行者处理的内联事件。
* **执行环境**：能在真实 WDK 情况下调用全部后续 hook，才可领取执行权。provider 保证代码/数据驻留、IRQL、原请求者/线程约束和所需的调度切换；例如 post-create 须在规定的原线程及 PASSIVE_LEVEL，任意 worker 恢复不是这个保证。队列与缓冲区须在交给可能挂起的回调前备妥。`KFD_DEFER_*` 只表明能保存和恢复这个位置，不提供这些原生保证。
* **停止与取消**：`kfd_stop` 单向关闭新准入；已准入的 READY/WAIT 请求仍由原持有者走到交付。stop 不伪造完成，不把正常 post 标作 `FLTFL_POST_OPERATION_DRAINING`。本协议验的是**有序静止**：实例开始实际 detach 或卸载代码前先关闭准入，等已承诺的普通回调全部交回。若原生场景必须在此前发 draining post，则此模式不可选。cancel 通知也不夺权：须在 provider 的可取消队列里先仲裁；pre 持有者可用 COMPLETE 交回实际取消结果，已送下层的要等真正的下层完成，已进入 post 的不能补发第二次 I/O。核心不安装 cancel routine。
* **销毁**：在锁外等待，锁内复查 `closed && active == 0`（`kfd_drained`）。最终 retire 后由 adapter 通知等待者。还须等 provider 自己的临时构造、入队事件、工作线程/回调栈引用静止，才能回收代或复用地址。耗尽请求号或深度超界均报 `KFD_E_LIMIT`，不回卷。重用记录要重新零初始化；有旧持有者时严禁重置 gate。

即使没有持锁，pre/post、`finish`、`put` 及其嵌套调用也不能同步等待包含自身的 gate 排空：`retire` 要等这些调用先返回。它们可以请求 stop，把最终等待交给不在这条依赖链上的执行者，并允许在途请求继续恢复。如果必须先收到原生 teardown 通知才可能交回请求，则不能直接使用 v1 的有序静止约定。

## 运行与证据

从仓库根运行[验证脚本](tests/verify.ps1)；输出默认在 `%TEMP%` 下的新目录，也可用 `-BuildRoot` 指定新的外部构建目录。需要 VS 2022 的 C/CMake 工具及 RosBE（可用 `-RosBE` 指定安装根）：

```powershell
pwsh -NoProfile -File Modules/FilterManager/Dispatcher/tests/verify.ps1
```

只跑本机 C 合约测试，有 CMake 3.20+ 和 C11 编译器即可（`--test-dir` 需要 3.20+）；例如：

```sh
cmake -S Modules/FilterManager/Dispatcher -B build-kfd -DKFD_BUILD_TESTS=ON
cmake --build build-kfd --config Release
ctest --test-dir build-kfd -C Release --output-on-failure
```

| 本轮实测 | 证据边界 |
|---|---|
| VS 2022 / MSVC 19.44.35230，Release，Win32 和 x64，各 **9/9** CTest | 空快照、陌生名多层、skip/post-only/pre-only、成功/缺文件/带 information 的 warning、普通及取消提前完结、延后 pre/lower/post、重复/错代/错轮、容量和坏注册、违规隔离及逐一放引用。Windows **宿主线程**测试强制完成事件早于 send 返回，且最后一次 `put` 尚在执行时无法排空。 |
| RosBE GCC 8.4，Ninja，`KFD_FREESTANDING=ON` / `KFD_BUILD_TESTS=OFF`，两架构 Release | 实际使用 `-ffreestanding -fno-builtin`，编译期要求 `__STDC_HOSTED__ == 0`。`objdump -f` 得 `pe-i386`、`pe-x86-64`，两个核心对象 `nm -u` 均为空。库中不含宿主夹具。 |

`nm -u` 的结论只针对表中的两个 freestanding 核心对象；MSVC 宿主测试程序使用宿主库，不能据此推断将来 SYS 的导入。这里没有客体 `fltmgr.sys`、WDK 客户链接或真实 IRP 执行证据，也不声称与 Windows 的调度语义完全一致。适配后需用外部 mini/普通进程复验已有/缺文件的顺序和状态、真实下层延迟、请求者语义、取消/注销/撤卷竞争；READ/WRITE、改名、首次 I/O 及不同 FSD 也各需自己的客体证据。同一请求只交一个 dispatcher。

## 独立来源与许可

本目录的头、核心、测试和构建入口为 Kundows contributors 根据行为独立编写，按 [MIT](LICENSE) 单独提供。设计输入为本仓 [ADR（尤其数据面准入及公开观测序列）](../../../Upstream/ReactOS/Patches/Storage/FilterManager/Analysis/ImplementationStrategy.md) 与 Microsoft Learn 的 [Filter Manager 概念](https://learn.microsoft.com/en-us/windows-hardware/drivers/ifs/filter-manager-concepts)、[操作注册](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/ns-fltkernel-_flt_operation_registration)、[pre](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nc-fltkernel-pflt_pre_operation_callback)、[post](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nc-fltkernel-pflt_post_operation_callback)、[恢复 pre](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltcompletependedpreoperation) 和 [恢复 post](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltcompletependedpostoperation)。没有引入现有调度实现或反编译表达。本目录的许可不改变未来链接目标中其它组件的许可。
