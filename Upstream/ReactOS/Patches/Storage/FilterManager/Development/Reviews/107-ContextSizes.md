# 第 107 层独立静审：被动上下文多尺寸注册与分配

**通过，准接 106-FileOpen。** 2026-12-22，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `ContextSizes.patch` SHA-256：`077727ef80622ba47dd6fc18ec4604ce2e67dcb948cb86c17938afe4e167fcd7`
- 106 前树：`90808e81b5f474d49756ee4ac91c3f9730744880`
- 107 后树：`00b66f7e048c7081654ec3286255651cb766be87`

**静核。** 完整树号据主核。与 `fm107-sizectx2-e2c1` 原片逐字节一致（22,840 字节，五文件 21 块，+210/−124）。核 `fm102-rlout-b6a9` 双架构源文件清单及 103–106 封片、树链。五文件中仅 103 改过 `InstanceContext.c`、`fltmgrint.h`。内存正套零偏移，前后 blob 全符，逆套逐字节复原。

**Windows 对照。** WDK 26100 `fltKernel.h:1559–1560` 明示尺寸零有效、空标签按类型补。核本机 IDA 12616 与磁盘 AMD64 `fltMgr.sys` 同哈希，PE 固定版 `10.0.26100.9974`。私有 `FltpProcessContextRegistration`（RVA `483E0`）每型至多三档固定尺寸；无分配回调时零标签与本片一样报 `STATUS_FLT_INVALID_CONTEXT_REGISTRATION`，与头注不同。`RegInfoCompare`（`6CD20`）按无符号尺寸升序、变量最后；`InsertContextEntry`（`49CB8`）固定档按尺寸加 96 初始化两池缓存。`FltAllocateContext`（`A0A0`，样本 @12、项目 @96）尺寸只查上限 `0xFFFF`，请求加 96 后匹配，零可命中。项目沿用处理及清理（`FltpCleanupContextRegistration`，`485E0`）私名。

1. **注册。** `FLTMGR_NATIVE_FAT_VOLUME=ON` 被动 2.00/2.02/2.03（操作 NULL 或仅 END，无名称回调，扩展尾回调为空）支持卷、实例、流、流句柄。每型至多三档不同定长（0 和 65535 都占档）加一档 `(SIZE_T)-1` 变量，最多 16 行再读 END 类型。非法槽、`Reserved1` 非空、同型同尺寸重复或超档报注册无效；文件、事务、自定义分配或释放、未知标志、超界定长、`' GIB'` 或 `PROTECTED_POOL` 标签报 `STATUS_NOT_SUPPORTED`。先验表计数，再复核 END 和非分页自有副本，整表通过才发布。`Next` 保留原序，`NextBySize` 按型排序。
2. **选择与清理。** 取过滤器引用后按升序选首个等长或本行允许 `NO_EXACT_SIZE_MATCH` 的较大档，否则用变量行按请求清零。超 65535 报 `STATUS_INVALID_BUFFER_SIZE`，缺槽或失配报 `STATUS_FLT_CONTEXT_ALLOCATION_NOT_FOUND`。沿用选中行的标签和清理回调，分配失败回收、不改选。非分页内联，分页载荷另配，卷只用非分页。有效尺寸零只垫一字节，返回独立对齐地址。末次引用锁内摘链，锁外回调、释放载荷和常驻块、归还过滤器引用；注册回滚或注销排空后统一清槽释放表。
3. **状态差异。** OFF 和 ON 非被动分配仍限单一正定长。零请求报 `STATUS_INVALID_PARAMETER`，OFF 在入口判断，ON 非被动在池、类型和过滤器取引成功后判断。因此 ON 非被动分页卷且请求零时，池检查先报 `STATUS_NOT_SUPPORTED`（106 为 `STATUS_INVALID_PARAMETER`），未取引用。此组合仅静核，宿主分别测了被动分页卷和模拟非被动流。

**既有 Host 实录。** 核 `fm107-srun-54a7` 清单 17 项及 `fm107-slog-90ca/run` 外录。宿主从 096 仅套 097、098、103、107；双架构 `Body.inl` 均与补后源码十段拼接一致（30,014 字节）。构建、运行共四令均退出零。按 `Cases.c:1064–1098` 断言，**每架构三版合计**分配调用 52,632（零请求 5,613），非分页/分页成功 28,938/22,236，其中有效尺寸零 738/591；过滤器引用取还各 52,467、拒绝 147；上下文额外加引 150、释放 51,324、清理回调 51,174；清槽 903、释放注册行存储块 894。仅桌面串行摘体，未测真实并发、排队或挂接，无产品编链或客测结论。

- `commands.json`：`89567ba3011c937171d8df3469ea8aec3cc1ebf41112722a8149fcc791aa2a21`
- `SHA256SUMS`：`a14551702751dac3785b6db97e10c017752b3a549272a7b13826ecb911a3c9d6`

`InstanceContext.c` 保留 © 2026 Kundows contributors 及 MIT 许可全文。ReactOS `Context.c`、`Filter.c`（Ged Murphy）、`fltmgr.h`、`fltmgrint.h` 沿用 GPL，见 COPYING。五文件均有 Kundows contributors 于 2026-12-22 添加的修改通知。
