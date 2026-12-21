# 第 096 层独立静审：请求者进程、会话与位数

**通过，准接 095-ParseEmpty。** 2026-12-22，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `Requestor.patch` SHA-256：`c9567ca4aa975d3ec347817401fcb41ebbfb22625f89de906d04f37bab4f4567`
- 095 前树：`63ead0921ad0ea3aad0938f859819904896b7c6e`
- 096 后树：`73b78575bfbde63a2fc2c5025f3d4bc768230992`

**本次静核。** 树号据主核；历史 095 Ex 推锁已列第 055 层。与 `fm89-request-8e6a` 原片逐字节一致（四文件六块，5,536 字节，+81/−5）。四路径不依赖 091–095 增量。核 `fm90-rlout-66cf` 清单、双架构源码及 090 报告，内存正套零偏移，前后 blob 吻合，逆向逐字节复原。

1. **接口。** 对照 WDK 22621/26100 及主核 Windows IDA：`FltGetRequestorProcessIdEx`、`FltGetRequestorSessionId`、`FltIs32bitProcess` 的 RVA 依次为 `0x10650`、`0x62540`、`0x13630`。前两项分别从 Vista、Win7 声明，项目 `@195/196` 均限 `0x600+`，取址模板补隐藏声明；`@197` 无版本门。静算 `0x502` 93→94 项，`0x600` 101→104 项。会话最高 `APC_LEVEL`，其余查询最高 `DISPATCH_LEVEL`。
2. **来源。** 仅认有效回调数据。CREATE 的 IRP 路径借用所有者已引用的进程，清退副本共用，后回调结束后归还；非 IRP 的 `@168` 查调用时当前附着进程。取消独立 PID 快照，Ex 从该进程取完整 HANDLE，无进程返回 NULL；`@169` 取低 32 位。会话按 `Data->Thread` 的所属进程查，缺线程报 `STATUS_UNSUCCESSFUL` 且不写输出；本树无会话可成功返回 `0xFFFFFFFF`。内核已导出 `PsGetProcessSessionIdEx`，本件局部补声明。
3. **位数。** i386 恒真；AMD64 非 IRP 或空参调用 `IoIs32bitProcess(NULL)`，IRP 则读原请求的捕获值。本树 `IopParseDevice` 用内核 IOSB，故该 CREATE 即使来自 WOW64 也判假。活动操作表仍拒绝，未新增非 IRP 生产路径。

**既有宿主。** 复核 `fm90-rqrun-bc48` 清单、`commands.json` 和 `Cases.c`。083 的 `CreateOwner.c/.h` 加本片所得摘体与两份 `Body.inl` 逐字节相符。两架构各 12 例、2 次捕获、40 次直接查询，退出码均为零。位数由桩提供，无真实 WOW64 或内核回调实测；本层产品未编译、链接或客测。

`CreateOwner.c/.h`、`RoutineAddress.c.in` 保留 © 2026 Kundows contributors，MIT；ReactOS `fltmgr.spec` 沿用 GPL，见 COPYING。Kundows contributors 于 2026-12-22 修改请求者查询、取址声明和导出。
