# 第 106 层独立静审：打开现存文件

**通过，准接 105-CallbackData。** 2026-12-22，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `FileOpen.patch` SHA-256：`bac1b61b5e2e085129e45fbab8f70aa8bbc865ea07bc946238a4fb503a1484d3`
- 105 前树：`ec50ccd1778ea376edd1173a9a99f319b392e526`
- 106 后树：`90808e81b5f474d49756ee4ac91c3f9730744880`

**静核。** 树号据主核。与 `fm90-fileopen-7b51` 原片逐字节一致（8,417 字节，三块，+176/−2）。095-ParseEmpty、096-Requestor 及 097–105 均未改 `Object.c`。核 `fm96-rlout-197d` 清单，双架构内存正套零偏移，blob `af5e32b8b8a5` → `3d7b67ee95f1`，逆套逐字节复原。

**Windows 对照。** 本机 IDA 12616 与磁盘 AMD64 `fltMgr.sys` 哈希一致，PE 固定版 `10.0.26100.9974`（显示串末段 9949）。`FltCreateFile`、`FltCreateFileEx`（@52/53，RVA 55E80/56430）均调用私有函数 `FltpCreateFile`（564E0，非导出），经定向 ECP 调 `IoCreateFileEx`。本片同名静态函数走普通栈，无实例定向或回调实现。

**边界。** 仅可信内核在 PASSIVE_LEVEL 以稳定、无重解析路径打开本地普通现存文件，`Instance=NULL`、`Flags=0`、内核句柄。允许申请写权，非只读。强制 `OBJ_FORCE_ACCESS_CHECK`，`IoCreateFile` 传 `0x201` 检参并强制访问检查，原样传共享位，由文件系统正常查共享。同步须在泛型映射前显式含 `SYNCHRONIZE`。

同筛选器同线程防重入，锁不跨 I/O。两入口均按文件类型取引用，后检拒绝则解引用并关闭句柄，IOSB 只由下层写。Ex 返回的独立引用须另行释放，`FltClose` 只调 `ZwClose`。路径语法及 VPB/FO 检查不证明 NativeFat 真实发布。

**早期桌面桩。** `fm90-forun-37d6` 清单 17 项吻合。083 加原片的摘体与本层补后 307–548 行逐字节一致；每架构 3×32＝96 例，退出零。非 105 集成，无产品编链或客测结论。

- `SHA256SUMS`：`303268d42fda1d574916071131f8061618bb95668fb34a00af058213fc8fc6fb`
- `commands.json`：`9ea4f3c2425e5b8fac7085fa7ccca51c0414d7000a1e29b75dbb150b6706a7bc`

ReactOS `Object.c` 保留 Ged Murphy 署名及 GPL（COPYING）。Kundows contributors 于 2026-12-22 修改。
