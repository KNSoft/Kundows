# 第 110 层独立静审：fltmc 控制台识别与 OEM 重定向

**通过，准接 109-InstanceSources。** 2026-12-28，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `PrintMsg.patch` SHA-256：`d25ccbd979b1826bff53b727ddd57dfdecdf4e4c0dcf9e289bfddd1652306f8b`
- 109 前树：`ff529e730cd93d27ae5b4d77e7c870ffb73af4d0`
- 110 后树：`d08c197e730b7e456231ec455858f7302258d21b`

**静核。** 完整树号据主核。与 `fm110-print-5ae1` 原片逐字节一致（4,184 字节，仅 `base/applications/fltmc/fltmc.cpp`，7 块，+21/−11）。核 `fm102-rlout-b6a9` 双架构源码，104 缺的 16 份语言资源取自 `fm73-msg-54ad`。按新 108 `fm108-fsd3-59c8` 在内存顺套 103–110 共 146 块，零偏移，前后 blob 均符，逆套逐字节复原。与旧 108 `fm108-fsd2-12e4` 路径相比，所核 39 个文件在 108、109、110 各层均仅差 `InstanceContext.c:1223` 的 `List = NULL`。此文件不在 110 补丁或 CLI 宿主输入中。

**Windows 对照。** 据 2026-12-27 原审，IDA 12619 只读核对 AMD64 `fltMC.exe`（PE 固定版 `10.0.26100.9549`）的 `PrintMsg`（RVA `0x3D08`）。两者均清除 `FILE_TYPE_REMOTE` 位，仅字符设备且 `GetConsoleMode` 成功时用 `WriteConsoleW`；其余用 `WideCharToMultiByte(CP_OEMCP, 0, …)` 默认映射后 `WriteFile`。只写控制台探测失败时，OEM 与控制台输出码页不同可致乱码。

1. **缓冲与换行。** Windows 按整串 UTF-16 码元数的两倍分配转换字节，原样传递换行。本片沿用每块 512 个码元、三倍字节缓冲（1,536 字节），兼顾 UTF-8 OEM；单独 LF 补成 CRLF，已有 CRLF 和代理对不拆块。
2. **错误处理。** Windows 分配或转换失败即跳过写入，不核写入结果和长度。本片拒绝无效句柄、孤立代理项及越界转换长度；转换、写入失败或短写返回 HRESULT。保留首个输出错误，尽力写 stderr，退出 1；挂接已成功时提示勿重试。

**既有 CLI 宿主实录。** 原录从 102 的 CLI 源码依次套 `DisplayError.patch`、`PrintMsg.patch`。核对 `fm110-run-03c6` 清单 23 项和 `fm110-log-03c6/host` 外录。两份 `Cases.cpp` 与 `fm110-cases-bf20` 原件一致；从新 110 的 `fltmc.cpp` 重取第 35–190 行，与两份实际编译输入 `PrintMsg.inc` 逐字节一致（156 行，4,758 字节）。单体每架构 100 例通过，覆盖 936、437、65001；控制台写、文件写、转换桩各调用 24、79、83 次。

整 CLI 原录入口 `fm110-cmdhost-82fd/Host.py`，`fm110-cmdlog-82fd/host` 外录退出零。核 `fm110-cmdrun-82fd/run` 清单 2,162 项及 268 份回执；`Rows.cpp` 与 `fm110-oemrows-cb4b` 原件一致。双架构 `run/PrintMsg/{x86,x64}` 留存的 `fltmc.cpp`（32,167 字节）、`resource.h`、`lang/en-US.rc` 均与新 110 对应源码逐字节一致。双架构共 260/260 例通过；每架构专项 66、回归 64，81 例退出 0、49 例退出 1，stdout 27,636 字节、stderr 12 例共 512 字节，逐例双流和退出码一致。

**CP936 证据。** `plan.json` 记录 `oemcp=936`。双架构 `stdout.bin` 中，037/171 的「界」为 `BD E7`，105/239 的「甲」「乙」为 `BC D7`、`D2 D2`，040/174 的 U+1F310 替换为 `3F 3F`。CLI 用宿主 Windows API 转码，输出句柄及写入由桩模拟，资源、系统消息及过滤器管理器回复由桩提供。

**证据边界。** 仅复用相同 CLI 源码的单体及整 CLI 宿主结果，不覆盖驱动或 108 初始化。未编跑新整树，无产品编链或客测结论。

- `fm110-run-03c6/SHA256SUMS`：`141949765f1ee60fe31981354bd8300ea93f6d0f92748e71209a25fc610946c2`
- `run/summary.json`：`ef94b35a44e63d98c9c1fe1d7b80d308cfacd9ccd3788262b4dd4b75ce136388`
- `run/inventory.json`：`2dc181a1c28c4af7e4f475c63d48d546c9d13e56e449450b5d654b3c5ea273b2`

ReactOS `fltmc.cpp` 保留 © 2016 Ged Murphy（gedmurphy@gmail.com）、GPL（见顶层 COPYING）及历次修改通知。本片含 Kundows 2026-12-22 控制台识别与 OEM 重定向修改通知。
