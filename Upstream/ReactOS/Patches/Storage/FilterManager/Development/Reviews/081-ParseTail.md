# 第 081 层独立静审：FltParseFileName

**通过，准接 080。** 2026-12-21，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码。

- `ParseTail.patch` SHA-256：`5539b22fa5402394bad0a03f569dd5b6b24a95864ca01ef4e34f2b48005c2492`
- 080 前树：`30ecd9a5b754c2de17e3b9cc8e45a14f9a2f6d6c`
- 081 后树：`a17dbc7916bd55be8fc77c96ad2a375773cfb9ae`
- 080 `layers.json` SHA-256：`30fa57760b417fd8c4df3524042b1cba75c97b59ed133d07fd385d5245abbbf6`

**本次静核。** 源自 `OutDir/FilterManager-Completion/SourceUpdatesR4/Parse/ParseTailR4.patch`（SHA-256：`ef36ac6e835eefd2eae7065e7b3c22bb0c9e1baa05aa1d0a79466c0caa685bd9`）。原选件针对 070；本件仅接 080。仅 `drivers/filters/fltmgr/Lib.c` 两块（+4/−0），去掉新增的修改署名日期行，后像与 R4 逐字节相同。正向核得 blob `6316c35a41c87dd0c045be597b9e53641c397c81` → `811cde4237780fe60439e787bf41a779b3e50eba`，逆向逐字节复原；080 → 081 → 080 整树重算吻合（29,568 项）。

1. **尾点。** 据 `WindowsStatusR3/Parse.md` 的 Windows x64 `fltMgr.sys` 10.0.26100.9974 静态样本，仅对正常计长 UTF-16 名称作比较。末段首个冒号前（无冒号则到计数末端）的最后一个字符为点，且请求 `Extension` 时，保留点后地址，`Length = MaximumLength = 0`。相对输入缓冲区，`name.txt.` 指向末端 +18 字节，`file.:log.ext` 指向首冒号 +10 字节。
2. **接口与限制。** `@180` 限 `APC_LEVEL` 及以下。流前无点仍为 `NULL/0/0`；流及末段切分不变。指针借用输入，零长时不得据此读取字符。只拆分文本，不查询文件系统。异常描述符的本地检查不作为 Windows 兼容结论。

**回归缺口。** R2 的“零长必为 NULL”断言在尾点且请求扩展时失效。建议 MSVC i386/AMD64、Native FAT OFF/ON 复编完整 `Lib.c`，按 8 种输出掩码核无点、尾点、带流、多冒号及 65,534 字节边界的指针和双长度。本层未编译、链接或运行，R4 结果不计入 081。

ReactOS `Lib.c`（Ged Murphy）沿用 GPL，见 ReactOS COPYING；沿用 ParseFileNameR2。Kundows contributors 于 2026-12-15 编写 ParseTailR4，2026-12-21 接入 080 基线并补修改声明。
