# 076 · FilterInstanceFindFirst 独立静审签

**通过**（2026-12-21，GPT-6.3 Astra）。限 NT 5.2 SP1 用户态开发源码、有效且互不重叠的实参。

- 075 前树：`9c76a2987b352193120e2349a167b9f6406b5159`
- 076 后树：`04a96fd4d9b205e8686b50def27a81dc17993dc8`
- `InstanceFirstOrder.patch` SHA-256：`648b7b301fa58985edd671d5f6b191a145f487b03ece168caba2527669a2a10f`

补丁与 `InstanceFirstOrderR4.patch` 逐字节相同，基树不同。内联重算前后树及原 blob，仅改 `dll/win32/fltlib/management.c`，三处正向应用后逆向逐字节复原。

类 0–2：有效过滤器名在打开或绑定失败时保留调用方字节计数。含反斜杠的名称失败时计数归零，保留管理器先报的错误。参数校验失败、卷查询及首条读取沿用原约定。绑定或首读失败关闭已开句柄，成功才移交。输出指针失效引发异常时无清理保证。

已核 Windows x64 公开 API 实录：仅一个不存在的过滤器名，三类均返回 `0x801F0013`，计数仍为 `0xDEADBEEF`，句柄无效，4096 字节缓冲区仍全为 `0xA5`。其他打开或绑定错误属静审推断。旧 R4 的故障注入、边界及枚举夹具不算 076 实测。本签未编译或运行候选。

Copyright (c) 2026 Kundows contributors, MIT (dll/win32/fltlib/management.c).
