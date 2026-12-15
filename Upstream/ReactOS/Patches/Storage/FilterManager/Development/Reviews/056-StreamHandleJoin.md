# StreamHandleJoinR2 独立验收

**通过。** 两条候选线各自的前像获准后，均可直接采用同一份 `StreamHandleJoinR2.patch`。限 Native ON、正常已打开的 FastFAT 文件对象（FO）、同卷已发布实例及被动 2.00 单一定长 stream-handle context。**ON 必须同树同开关配套内核、导入库、私有头和 FltMgr。**

## 三组实放与逆回

交付清单 10/10 相符。从 pin 按已审层表恢复至第 53 层。在私有索引中对三个起点分别用 `git apply --cached --whitespace=error-all` 检查、实放、`-R` 实退、再放及再退，逐次 `write-tree`。两次逆回均得所列 `inverse_tree`；`diff --check` 通过，七路径、模式、前后 blob 一致，完整差分逐字节等于原件（25,937 字节，6 改 1 新，+496/−20）。

```text
53 tree       d0722da4d6a00851faff516a13f4b61ca2654031
095 Ex SHA256 d9f2351e446c789ea3286061f923391f1ae1fbf334b3f40bf6ec77b10efacef7
Fltmc SHA256  a72009106961d9804ff1516d0f8b70838184702eafe4934a73df4f2c53933b79

原交付：52（StatusAbi + SetSnapshot）
before_tree   7e913e39148f279172baf72d8e95a0278f211c4f
after_tree    baf0857d2e0556aaa08c09d113713ef937960521
inverse_tree  7e913e39148f279172baf72d8e95a0278f211c4f
patch_sha256  a3873006c435c2cd8312cf260e2936248bb29144815a11ed8c5a9276acfeff3b

① 53 + ExLocksR2
before_tree   1c27a88c0d045d1420ed53bf8f0d4c659c425444
after_tree    f9323342c773eb2cf69475c78e003f0f1885f1df
inverse_tree  1c27a88c0d045d1420ed53bf8f0d4c659c425444
patch_sha256  a3873006c435c2cd8312cf260e2936248bb29144815a11ed8c5a9276acfeff3b

② 53 + FltmcCommandsR2 + ExLocksR2
before_tree   bfb830cd44c40d380b8852b1dc3d1896efd529a4
after_tree    db2aefe7632da808f5769a2ef20f1bfaa24ea4ba
inverse_tree  bfb830cd44c40d380b8852b1dc3d1896efd529a4
patch_sha256  a3873006c435c2cd8312cf260e2936248bb29144815a11ed8c5a9276acfeff3b
```

## 共享锚点与退订

- **字节正交。** 对照已审 StreamHandleR2，五文件差分完全相同；按锚点撤去另两文件的编辑，分别精确还原各自前像。首段仅因 Git 缩进启发式改配同文 `#endif`，关闭后全部 516 条增删行逐文件相同。反向从原 handle 后像看，SET 四文件 342 条增删行相同，StatusAbi 两文件差分原样保留。
- **注册。** `DiskLifecycle.c:87–105` 保留 `SetOperation` 专门早返，仅普通被动分支（NULL 或仅 END）扩至 handle。`Filter.c:97–127,297–312` 仍在分配、配置、接管卸载和发布前拒绝活动表。`fltmgrint.h:115–120,168–171,183–186,395–399` 保留操作表和双 rundown；仅 Native 增实例链和两声明。链在 stream 链之后、`INSFL_INITING` 之前初始化，不依赖 `SetOperation`，销毁时断言为空。
- **退订。** 先置 draining 并撤成员，释放生命周期锁后按 stream、handle 顺序退链。FO 最终删除先摘则工作项唯一归还，退订只撤枚举；退订先摘则锁外自行归还。逐实例等 Base、`CreateCalls` 及适用的 `SetCalls` 后调用 Start，返回才置 `CreateStartDone`。整批 Start 后才等各实例的 `CreateOwners` 及适用的 `SetOwners` 并调用 Complete；卷退订在两阶段之间先等 `DiskCreateOwners`。

## ABI 与回归可移植性

`spec2def --ms --version=0x600` 实测 i386/AMD64、dbg/retail 一致：原交付及第 53 层 FltMgr 为 **76 项**；两候选线加 095 后均为 **79 项**，本层前后 DEF 逐字节相同。去掉 PushLockEx `@69–71` 即还原 76 项。七个 context DDI 保持 `@96–98、@162–165`，`@145 FltRequestOperationStatusCallback` 保留并返回 `STATUS_NOT_IMPLEMENTED`，`@167` 空。内核只尾加 `FsRtlRosGetFatHandleList`（i386 `@1597`、AMD64 `@1521`）；默认 OFF 时内核桩返回 `STATUS_NOT_SUPPORTED`，FltMgr 不引用。

两候选后像的 283 个投影文件及另取的宿主源码逐字节相同。相对原投影仅 `fltmgr.spec`、`fltkernel.h` 有差异。移植验证时须绑定实际树号，先核 79 项，再去掉 `@69–71` 复用原 76 项断言。在共同投影复跑 MSVC 双架构 OFF/ON 小闭包：WDK 与同树七项按名链接通过，context 映射和输出相符，被动登记、CREATE 退订及 SET 快照日志与原收据逐字节相同。桌面协作回归不覆盖真实内核调度或驱动运行。
