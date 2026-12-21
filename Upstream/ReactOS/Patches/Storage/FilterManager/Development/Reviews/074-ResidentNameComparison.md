# 第 074 层独立静审：筛选器与实例名称比较

- `ResidentNameComparison.patch` SHA-256：`bf78a2a78adc082f86a24938518a698ec599dceb7a18a269d71e770d5c5e8213`
- 073 前树：`d7edad5bf2ca3978d95028102574256fc1ea5306`
- 074 后树：`1ded5d67ebde3f4add4d6be4155d0849d8d15a55`

**通过，准接 073，限 NT 5.2 SP1 开发源码。** 四件共 11 块，前后像、块间原文与对象 ID 逐一吻合。按固定索引及各层记录在内存复算两树，逆推恢复前树。

按本树 WDK 声明，两个按名查询允许 APC_LEVEL，`RtlUpcaseUnicodeChar` 限 PASSIVE_LEVEL。假设内核在驱动启动前已初始化 NLS，且大写映射此后稳定。启动时遍历全部 65536 个 WCHAR，先建表再启配置线程，最后开放注册。失败时按已完成步骤停线程、释放表和资源。INIT 声明与定义一致，索引和比较代码常驻；随树 `l_intl.nls` 需 11 个非分页块，含索引净计 x86/x64 为 6.5/7.5 KiB。

原锁内按长度逐码元比较，保留内嵌零与可选空指针语义；导出和字段布局不变。两查询拒绝奇数字节长度、超容量或有容量无缓冲。共享校验对正常聚合行无影响；072 的异常服务名使高度留空。常驻范围不含所有名称缓冲。未编译或动态验收，不推断 Windows 内部算法。

Kundows contributors 于 2026-12-21 修改。`Query.c`、`DiskLifecycle.c` 保留 MIT 声明；ReactOS `Filter.c`（Ged Murphy）、`fltmgrint.h` 沿用 GPL（见 COPYING）。
