# 普通十一层：源码、实编和客体身份

以 pin `4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6` 的 **17 个封版 All 前序**为基底。已独审关闭 [010/020 的普通退役所有权](Lifecycle.md)与 [012 的注册配置读取](RegistrationIrql.md)已知阻断。[AMD64 差分客体](RegistrationRundownGuest.md)与 [x64 Debug OEM 空盘首装](OrdinaryOemGuest.md)分别通过；两者的组件哈希和工作负载各见其报告。

登记顺序是 `005 → 010 → 012 → 020 → 030 → 045 → 050 → 060 → 090-DefaultPortSecurity → 090-PublicPushLocks → 100`。010 和 012 必须按组取用；012 包含二者在 `Filter.c` 的净接线。封版与作者原件的最终源树逐字节相等，不能仅靠补丁文件同名鉴别。

| 槽 | 独立审阅／组合实编原件 SHA-256 | 封版文档 SHA-256 |
|---|---|---|
| 010 | `7d17ec505f88949faf48cb2d7b21a04bc8f4e495a3eb7531a8598d9a4198ff88` | `a115975839d7452604484886a84d1cc68864b3c0db572feecf89fb88b9b6b3a1` |
| 012 | `8b112c0437916dfec808396dac302ed429de386bcdf58adbddd87824e5274d0f` | `2b2575a10e0991ed086f8a83be098f57baeced95a2ca5c4216d9bde928c9d470` |
| 020 | `d9a69795494b1c528ef61a5a956f535d235e2d106c9f701636ef269292fe4d50` | 原样 |

封版 `seal.json` SHA-256 `700bcc03ddb4e271246ec10105d8ab493eaab43324c17d0e6b2ed9b0ac63d36c`；`Series.tsv` 为 `8af9b7db98a1902aace0ca4e31c630c37ab029e3856b21ee28b8498d49f89f96`。050 仅裁未改动的 CMake 尾部上下文；100 原件不变。[关键源码的 SHA 与 Git blob](../Tests/RegistrationIrql/BoundSources.tsv)。`62227799` 的独立 MIT Dispatcher 保留其原文件和许可，未接入内核。

| 源码基底 | ReactOS 整树 | 可以引用的证据 |
|---|---|---|
| 默认 amd64 / i386 的 28 个 All | `af7d4fd32740b4451e1072e5d5495f729dea74e8` | 两种选择器正向、二次 Apply 及逆放成功。amd64 另有实际 `ENABLE_ROSTESTS=OFF` 客体配套及 `ON` 附加构建。只有 **OFF 的匹配 MP/SCM/FltMgr 等配套**用于此次差分客体。默认 i386 内核尝试在 `ntoskrnl/cc/view.c:375` 的 `/WX C4293` 停止，未交付 i386 部署内核。 |
| 冻结 work x86 / amd64 | `f6a022653f00d0c2bc417fcfe0a062d1ed23f3ff` | 普通十一层，两架构均实链 FltMgr/import lib、FltLib、FltMC、SCM、UP/MP 内核和注册测试驱动；两只普通 WDK mini 均编链。宿主成绩见下。**work PE 不能代替默认 AMD64 部署件**。 |
| ARM64 / ARM64 + ImageFixes | `d378661f1a821c5ceb442406bf85186e4d99f5f1` / `804f3fd67d089ba62ed0db5b9055667fd78305c6` | 30 / 31 个选择项的 loader 源码重放，不是编译或客体成绩。 |

两个 x86/amd64 基底的 FltMgr 子树同为 `c36fc24bb4ab2f2d066bf3a604e30efa4a599412`，**整树仍差 17 个路径**。[逐路径的 mode、blob 与原始字节 SHA-256](BuildSourceDifferences.tsv)显示 work 前序的 `IoSyncStatus`、`CcBcbOwnership`、`WhereScoped` 字节不同，且多一项 sparse-range 工作；这些工作字节不在默认清单。每个 work 架构从其中 8 个路径实际编译（UP/MP 共 16 条差异记录）。默认 AMD64 的 OFF/ON 编译输入各核对 326/621 条，使用相同整体源码也不能替代对配置、文件与实装身份的检查。

| 从实际组合源码编译并运行的宿主夹具 | work x86 | work amd64 | 默认 AMD64 部署配置 |
|---|---:|---:|---:|
| Lifecycle Host / Final / Ownership Audit | 55/55 · 47/47 · 11/11 | 55/55 · 47/47 · 11/11 | 55/55 · 47/47 · 11/11 |
| 精确配置、注册入口/出口的模型 IRQL | 0/0，1/1 | 0/0，1/1 | 0/0，1/1 |
| 有限慢读取，原调用者持有模型 loader 资源 | 10516 ms | 10515 ms | 10500 ms |
| 请求入队/等回；线程创建/join/关句柄 | 7/7；2/2/2 | 7/7；2/2/2 | 7/7；2/2/2 |

以上为组合实编工单的正常用例，并非对 guest 注入并发。独立 012 专项的较早双架构运行（6/6）与此处增加两只 FIRST mini 配置的 7/7 不是同一套计数。35 个 FltMgr 具名导出、28 个 FltLib 具名导出均保持；kmtest 只编链。[从可提交源码复跑](../Tests/RegistrationIrql/README.md)。

## 运行证据按字节归属

- [RC2 空盘](RC2Guest.md)：`937d0e601c4136e61f02ea190272c0abb267e538`，七层、旧 010/020，无 012。FIRST/PAIR/LENGTH/AGG/UNLOAD 五项通过，全量 `10 failures / 3 incomplete`；不移记到十一层。
- [早期 012 差分预验](RegistrationIrqlGuest.md)：`1d05d1e564769d089c83c238f4022c9ff307d77d`，不同 010/012/020 与 PE。
- [最终普通十一层差分](RegistrationRundownGuest.md)：`af7d4fd3…`，普通 AMD64 RC2-FIRST 已安装检查点的衍生盘，PASS。包内正常顺序与独立 mini 的 IRQL 见证分别记录。
- [普通 OEM 空盘首次安装](OrdinaryOemGuest.md)：**通过。** BIOS 系统盘首次启动到 `C:\Kundows`，FltMgr 为 `2/3/STOPPED`。显式启动后正常查询、停止后缺席及 DOS 盘名由公开探针、系统 CLI、SCM 交叉确认。QA 包装的原始退出码为 21。
