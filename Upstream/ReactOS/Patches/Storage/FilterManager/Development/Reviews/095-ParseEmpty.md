# 第 095 层独立静审：FltParseFileName 零长名

**通过，准接 094。** 2026-12-22，GPT-6.3 Astra（OpenCode）。限 NT 5.2 SP1 开发源码，MSVC i386/AMD64。

- `ParseEmpty.patch` SHA-256：`2ceac55aa663f11e9545ac9cd2206a20ca8924e50159a03aaab7511bb22c5481`
- 094 前树：`89511ba6e127bd7751668b78213d9729c31a09ed`
- 095 后树：`63ead0921ad0ea3aad0938f859819904896b7c6e`

**证据。** 原件 1,114 字节，仅 `drivers/filters/fltmgr/Lib.c` 两块，+4/−0。依主核说明，091–094 未改此文件。按 `fm90-rlout-66cf` 双架构源码及清单，在内存中核对上下文、正向前后 blob 和逆向逐字节还原，均吻合。树号由主核提供，未重算整树。

1. **零长名。** 据主核提供的 Windows `fltMgr.sys` x64 IDA 路径 `52FEB→5302E→53041→53096`，合法零长名保留原缓冲区。校验后 `Count == 0`，不读取字符；若请求末分量，`FinalComponent.Buffer` 取输入指针（可为 `NULL`），两长度均为 0。扩展名和流仍为空且指针为 `NULL`。非法输入在写输出前返回 `STATUS_INVALID_PARAMETER`。
2. **区别。** 非空名以反斜杠结尾（`53082–53089`）时，末分量指针为 `NULL`；尾点（`53139–53146`）则保留零长扩展名指针，指向冒号或计数末端。两者均不触发本层分支。
3. **宿主记录。** `fm90-emptyrun-4acd/SHA256SUMS` 的 SHA-256 为 `5d6f055a5ea8862dae5053a80a25c55fae70599048b7939acced0b8d3a13bb22`。33 项逐一核符，前后函数体及用例与原件一致。`fm90-emptylog-a419/run` 退出 0；i386、AMD64 依次构建并运行前后版，8 令实退与预期同为 `0/8/0/0/0/8/0/0`。每架构每版（10 合法＋4 非法）× 8 种输出组合＝112 次。旧版两种带缓冲区的零长输入各有 4 种请求末分量的组合失败，新版全过。仅据既有宿主函数测试，不涵盖驱动或内核运行；本次未编译、链接或执行。

ReactOS `Lib.c`（Ged Murphy，gedmurphy@reactos.org）沿用 GPL，见 ReactOS COPYING。保留 Kundows contributors 的 2026-12-21 尾点修正及 2026-12-22 名称信息解析通知，同日新增零长名末分量指针修正通知。
