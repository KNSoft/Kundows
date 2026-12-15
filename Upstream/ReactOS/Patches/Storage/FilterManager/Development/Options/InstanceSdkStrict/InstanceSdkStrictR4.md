# InstanceSdkStrictR4 · 独立 70 → 71

**SDK 头选件，F2 编译范围内独审通过。主线及 ISO 均未纳入。** `layer.json`、`InstanceSdkStrictR4.patch` 和本文须同目录。只在下列第 70 层前树上单独应用一次；与 `InstanceSdkR4`、`RegistrationSdkR4`、`HeaderR4`、`HeaderStrictR4` 及其他第 70 层选件互斥。

```text
ReactOS pin  4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6
70 前树      a625574ba4f6af25b437f12b0eedde3b9d7286fa
71 后树      8a9e990677bbb751aba7103cf1694208aca11cf4
补丁 SHA-256 38074c2d43c3fc3500f883cb693ba2e550acd1d9ae6eaeb56768e12169c74cbe
```

补丁 5,396 字节，五头 +40/−3。树号据原包 `static.json` 两种正逆正记录；本审用实编源在内存逆核五头差分及前后 blob。`fltkernel.h`、`fltuser.h`、`fltuserstructures.h`、`iotypes.h` 沿用 `InstanceSdkR4` 四个后像。两入口定义 `FLT_MGR_WIN8`，内核头补齐 `PKTRANSACTION` 声明；Win8 起启用 `FLT_REGISTRATION` 0203、回调类型及尾字段，实例两臂各增 `ULONG SupportedFeatures`。

## 两次早停与本次复验

- `InstanceSdkR4` 第 12 格（i386、WS03 SP1、R3、C++）在生成的 `winnt.h:8790` 报 C2220/C4200。相较旧件只在 `winnt_old.h` 加九行，MSVC C++ 的 push、禁用 4200、pop 仅围住 `ACTIVATION_CONTEXT_COMPATIBILITY_INFORMATION`，保留 `Elements[]`、版本门和布局。两架构实生 `winnt.h` 与预测逐字节一致，原成员移至 8796 行。第 12 格现无诊断、有对象。`iotypes.h` 对存储响应结构也仅作局部控制。两架构 × 两入口 × 五目标的 20 个项目负控均在调用者 `C4200.cpp:7` 的 `Tail[0]` 报 C2220/C4200。
- 前次严格版用旧 `Instance.c` 对空指针成员表达式直接取对齐，i386 Vista R0 第 15 格 C 报 C2059，第 20 格 C++ 报 C1001 并异常退出。F2 **只改私有探针**：第 61–62 行换成 61–70 行，用 `extern R4Info R4ArmSource` 的不求值成员表达式经 `__typeof__` / `decltype` 取型，仍分别断言对齐 4。两格现均退 0、无诊断、向量相同。该分支共 98 格（C 48、C++ 50），178 个布局对象均无该名符号或重定位引用。此改动不在补丁中，也不表示编译器缺陷已修复。

## MSVC 实证

2026-12-15 UTC，MSVC 19.52.37029，`/TC`、`/TP`，`/X /W3 /WX /showIncludes`。目标为 WS03 SP1、Vista、7、8、Blue；19041 仅测 WS03 SP1。外层 Job 记录入口及 684 次直接调用（12 HPP、478 `/c`、178 `Coff.py`、16 `/EP`），685 对进退齐全，入口退 0，排空后仅余观察者。另按架构复制 `bugcodes.h`。i386、amd64 各 239 格（R0 145、R3 94）。

| 头来源 | 布局通过 | 写入通过 | 有效负控 | 头内失败 |
|---|---:|---:|---:|---:|
| 项目 | 62 | 32 | 72 | 0 |
| WDK 26100 | 52 | 32 | 44 | 16 |
| WDK 28000 | 52 | 32 | 44 | 16 |
| WDK 19041 | 12 | 0 | 12 | 0 |
| 合计 | 178 | 96 | 172 | 32 |

**274 格退 0 有对象，204 格退 2 无对象。** 逐格核原始双流、命令、退码与产物。R0 290 格完整匹配 64 条参照序列。R3 188 格（项目 68、套件 120）从原流复原 19,520 个包含事件及直接父号。项目经 `windef → minwindef → 生成 winnt → sdkddkver`，套件经 `Windows.h → windef → minwindef → winnt`；均核 `Client.h → fltuser → fltuserstructures`。含两格按项目 CLI 定义推导 Win7 的 C++ 探针。

- **布局与写入**：122 份实例、56 份登记的 COFF 向量与项目基准一致。Vista/7 实例总长 36、两臂 28/16；8/Blue 为 40、32/20。96 个独立写入对象在 +36/+24 各见 48 次四字节写零。登记版本 0200/0202/0203 对应 10/12/13 个指针，大小为 `8 + 指针数 × 指针宽度`。72 个对象共 120 个地址槽：实例两臂各 48，登记 `SectionNotificationCallback` +56/+104 各 12；i386 DIR32、amd64 ADDR64 各 60。
- **有效负控**：`OldInstance.c:5` 早期类型 C2065 ×24；Vista/7 的 `:13`、`:11` 两臂各 C2039 ×48；`OldTail.c:7` 旧登记尾 C2039 ×32；另有上述调用者告警 20 格。
- **另列 32 格**：26100/28000 的 WS03 SP1 R0 在 `ntifs.h:27873/28204` 调用未声明的 `CcSetFileSizesEx`，C 报 C2220/C4013，C++ 报 C3861。16 个控制格虽另报调用者错误，均不计有效负控；16 个布局格以相同头链 `/EP` 仅见旧声明（登记止于 `NormalizeContextCleanupCallback`，无标准聚合实例类型），没有编译或 ABI 通过结论。

本审限封存的头文件客户编译和对象证据。未链接、运行客户或验证系统行为；不涵盖其他工具链、目标版本、完整产品构建或运行时实现。

## 署名与材料

Kundows contributors，2026-12-15，MIT 仅适用于独立新增内容。保留 ReactOS DDK（Amine Khaldi）及 XDK 模板（Amine Khaldi、Timo Kreuzer）的公有领域与免责通知。`winnt_old.h` 原声明由 Mark Jansen 随 ReactOS `ee7f479c57623dffcf92507380a16d7b0a51dbb5` 同步 Wine actctx `3.2-37c98396` 引入；不据模板另定其许可。

独审：GPT-6.3 Astra（OpenCode），2026-12-15 UTC。离线交叉核对 `commands.jsonl`、`expectations.jsonl`、`events.jsonl`、`results.jsonl` 及原始文件，未重跑。以下 SHA-256 标识另存的核验材料。

```text
原包 SHA256SUMS       c1b3774946e2947074506f71b6eed1c5eae4aa48e4358f9e3b3c003ea92a6385
静审 SHA256SUMS       c30be34ad2b471d218eb57dd5553a7c4ba12f0d2811ad3e8a52c52093397530a
F2 SHA256SUMS         a2f41446a239b18c6a84db81937dddf9df8bb8d169f9d241254293aa2158b0d2
观察 SHA256SUMS       c3041b67b0e5589ceaffb807970715ec00b863410cd26b3ca735e1b69c4d9746
coff-run.SHA256SUMS   89ec6b4045ea7f9d698be5c7215bd3f1b7c1d7a6929a2fd66277e872d328ac5e
旧 Instance.c          bcad564f6926c2148846f14fa752dca4396ae8437fb4e7a07db257b17d980f5c
F2 Instance.c          26b770f0015ce37c876f314a7abb76fdb9f8e0120ed94030fa22df74c1e2cf19
实生 winnt.h           dccebe8f956994d8c452996eb341413e2cdf358b7f635c81399b81fe62d30658
独审 Audit.SHA256SUMS  0e6f1b4621f9cca7b6bb3d5031d201d153db2faa4428e523ccdf90fc0ce17893
```
