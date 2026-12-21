# 第 075 层独立静审：被动筛选器注册

- `PassiveRegistration.patch` SHA-256：`f5bc42427e346d446e0d17dd19ce88cf78d445a75980124a4e639d64527618f7`
- 074 前树：`1ded5d67ebde3f4add4d6be4155d0849d8d15a55`
- 075 后树：`9c76a2987b352193120e2349a167b9f6406b5159`

**通过，准接 074，限 NT 5.2 SP1 开发源码。** 四件 14 块在内存按原行号正放、逆放、再放，前后像及 29,566 项整树吻合。保留 074 常驻名称比较及旧 RegistrationCompatR4 注册逻辑，两份 SDK 后像逐字节相同。仅独立静审，未编译、链接或运行。

对照 WDK 26100、28000 布局记录，项目头按目标选版（i386/AMD64，字节）：WS03 SP1 为 2.00，48/88，止于规范化清理回调；Vista RTM 至 Win7 为 2.02，56/104，追加 `TransactionNotificationCallback` 和 `NormalizeNameComponentExCallback`；Win8 起为 2.03，60/112，再增 `SectionNotificationCallback`。

据 Windows x64 `fltMgr.sys` 10.0.26100.9974 静态记录，版本门检查主版本 2，未见逐版验长；空指针与仅 END 的操作表均无实际操作项。本地精确验长，拒绝 2.01 和活动操作，仅 2.00 可将仅 END 的操作表归空。标志限 0/1，保留卸载及实例生命周期回调。

2.02/2.03 要求操作表指针、三个名称回调及尾槽均空，2.02 仅读两槽。Native FAT 关闭时两版上下文表须空；开启时可按值捕获卷、实例、流、流句柄各至多一项，以 `FLT_CONTEXT_END` 结束，变长载荷分配后清零。

ReactOS `Filter.c`（Ged Murphy）、`fltmgrint.h` 沿用 GPL，后者仅改注释。DDK/XDK 保留 Amine Khaldi、Timo Kreuzer 的公有领域归属。Kundows contributors 于 2026-12-21 整合，保留 2026-12-15 的被动注册署名及 RegistrationSdkR4 的 MIT 许可。
