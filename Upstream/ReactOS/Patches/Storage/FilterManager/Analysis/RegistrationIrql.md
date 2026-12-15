# 012：在调用者的合法 IRQL 注册，由专用 PASSIVE reader 准备配置

[`FltRegisterFilter`](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltregisterfilter) 是同步的公开 DDI，调用上限 APC_LEVEL。服务键的打开、查询及关闭须在 PASSIVE；不能为了读取配置而降低调用者 IRQL。[012](../Development/Layers/020-012-RegistrationIrql.diff) 与 [010](../Development/Layers/019-010-FilterLifetime.diff) 在 `PrepareRegistration(Filter)` 处衔接，**读取与发布分属不同阶段**。

| 阶段 | 责任与失败边界 |
|---|---|
| 管理器初始化 | 开放注册以前，在 nonpaged 内存建立私有 KQUEUE、预留 stop 项并创建一个 system thread。启动失败按已取得的资源回滚。已创线程而后续初始化失败时，送 stop、等线程对象真正退出、关句柄，再释放 reader。正常停止 mini 不销毁常驻 reader。 |
| 准备配置 | 普通 PASSIVE 且未禁特殊 APC 时原地读，不分配请求、不入队、不等待额外线程。APC 或 guarded PASSIVE 用独立 nonpaged 请求及事件交给专用 reader，等待该次真实完成。读取自己的 `Parameters\Instances`，仅在键或路径缺失时回退到 `Instances`，再按 `DefaultInstance` 读取相对子键的 `Altitude`。原始高度拼写保留；名字折叠、数值高度准备在 PASSIVE 进行。没有共享 work item、旧版 10 秒截止或 32 项硬配额。 |
| 交回、发布 | 读取者不持 loader/list 资源，不写 hook 或发布行。它完成键操作、写结果、发事件，之后不再访问该请求或候选。原注册线程始终持有未发布对象，成功才在名单锁下查重并安装卸载策略、交 handle、插表；失败保持空输出，只释放未发布资源，不调用公开 unregister 作回滚。 |

这使已在 `DriverEntry`、持有 loader 资源的注册不再依赖另一个共享工作线程。队列一个消费者是本地设计，不保证 CM、外部依赖或调度在某时限内完成，也不是 manager 可热卸载的合同。

**正常 reader 验证。** [夹具](../Tests/RegistrationIrql/README.md)把实际 `Filter.c`、`RegistrationConfig.inc`、相关注册/卸载源编入用户进程；用真实宿主线程和受控注册表、IRQL、FIFO、锁、事件及池。检查 PASSIVE 零入队、APC 和 guarded PASSIVE、两个键布局、Unicode/数值冲突、先 signal 后立即注销、信封/创建失败和缺值回滚。`RegPassive` 精确高度 `0123456.8110`、`RegApc` 为 `0123456.8120`，注册前后分别 0/0、1/1。持 loader 锁的有限慢读取超过旧 10 秒后成功；另一加载者在原调用返回后继续。组合的 x86、amd64 宿主均 7 投递/7 会合，2 创建/2 join/2 close，无遗留分配。[配置、实编视图和耗时](OrdinaryEleven.md)。

独审已关闭普通路径已知 reader 进度阻断。宿主同步替身没有证明真实内核调度时限；最终机器上的 IRQL 读数来自[同套组件的独立 QA mini](RegistrationRundownGuest.md)。[早期 012 客体](RegistrationIrqlGuest.md)使用的是已被替换的共享工作项实现。
