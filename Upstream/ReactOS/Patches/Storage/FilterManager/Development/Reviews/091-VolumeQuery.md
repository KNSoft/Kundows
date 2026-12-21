# 第 091 层独立静审：卷枚举 Type 4 与重复 First

**通过，准接 090。** 2026-12-22，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `VolumeQuery.patch` SHA-256：`378397e898d338452cd236a415bf3dc651333a957a9a2b5938bba16b6124ec4d`
- 090 前树：`8aaffd2e1c5f2ea9f8fc7e0500839eea5f642f40`
- 091 后树：`14cc69b471d113a7356519e68919b3022ec0d42c`

**本次静核。** 与 `fm90-wire2-85cd` 原片逐字节一致（七文件 24 块，16,593 字节，+88/−52）。核 `fm90-rlout-66cf` 清单及双架构前像，内存正套零偏移，前后 blob 吻合，逆向逐字节复原。以 070 全树原录和 090 `target_git_files` 重算 090→091→090，29,568 项树号均符。

1. **协议。** 对照 WDK 22621/26100，`FilterVolumeFindFirst/Next` 原型不变。新 DLL 用 8 字节 `{4,0}` 绑定，FIND 恰传一个 ULONG，逐次选 Basic(0)/Standard(1)。新内核仍接旧 DLL 的 `0x1000` 和 `0x1001/0x1002`，两套选择码不可混用。Type 4 上 GET_INFO 报 `STATUS_INVALID_PARAMETER`；若误用 `FilterFindNext` 传 0/1，仍按该柄读卷并推进。
2. **游标。** 据主核 Windows IDA（RVA `0x5142F/0x51449`），同一文件对象上合法的 Type 4 First 在锁内先清索引再查；重复 First 短缓冲或遇 EOF，随后 Next 从 0 查。旧制 First 失败保留原位。两制均仅成功推进，短 Next 可换类重试；公开 First 失败关柄。管理 EOF 计数为零，`@136` 保留原值。内部枚举和 DLL 辅助函数改名，退役判定抽成函数，仍无分离快照。

**既有宿主。** 复核 `fm83-vprun-a65e/run` 清单、回执和输出。083/083t4 内核与 DLL 交叉，双架构 × Native OFF/ON 共 16 格符合预期。旧内核配新 DLL 的四格均在 CREATE 失败（`0x80070032`），未发 FIND。ON 反序表重复 First 给 65 需 66，随后 Basic Next 新制取首行 50 字节，旧制取次行 48 字节。083t4 的卷查询、分派摘体及 `management.c`、共享头与本件后像相符；`fltlib.c/.h` 少本次修改通知，内部头还缺 085 掩码。仅为前版进程内模型，本层产品未编译、链接或客测。

ReactOS `fltlib.c` 保留 Ged Murphy、Copyright 2023 Ratin Gao 及 PR #5100（`a585448721ff23f3c92060b15d821b5483c5c402`），GPL-2.0-or-later。`fltlib.h`、`Dispatch.c` 和 `Volume.c`（两者 Ged Murphy）、`fltmgrint.h`、`fltmgr_shared.h` 沿用 GPL，见 COPYING。`management.c` © 2026 Kundows contributors，MIT。Kundows contributors 的内核改名通知为 2026-12-21，FltLib 辅助函数改名通知为 2026-12-22。
