# InstanceFirstOrderR4 独审签 · 2026-12-15

> **专题可移植审签文本副本**：仅对历史链接作格式整理。下文引自原审签，未重新审签或复测。
> - 原审签 `InstanceFirstOrderR4.md` SHA-256：`424485e336c0d1f194c1eb9842414c25e06f714aa20cbd9bcaef9eeab287ed35`
> - 原 `layer.json` SHA-256：`0bca10907fc57424a99f70073f09c67408ade9e3c87c7985195f741c10277fbf`

**通过，可作为 IntegratedNativeR4 第 70 层的独立源码后继封件。** 签署范围：WS03 SP1、R3 实例 First、类 0–2、稳定有效输入和独立输出。只在下列前树应用一次；旧 `InstanceFirstR4` 未签、未叠加。

```text
before_tree / inverse  a625574ba4f6af25b437f12b0eedde3b9d7286fa
after_tree / reapply   b30d9452e2138b9a96b350a232edeb61a5f83258
patch SHA-256          648b7b301fa58985edd671d5f6b191a145f487b03ece168caba2527669a2a10f
layer-fields SHA-256   ce0aa22ce92aceb2a43f1e0f75316ceb848e65afe4fb0f0d03a7824c79a2d6ae
```

正式包 137/137、候选 4/4、私有输入 122/122 核同。自 pin `4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6`，原入口和独立重放均通过。原始 70+1 与 Series 18+010+1 正逆正，独核完整索引 214/61 个状态，共用 21 状态相同；前后各 29,566 项，Windows 投影各 127 文件，逆回 pin 原字节。010 与候选 full-index 重生一致，`diff --check` 通过。仅 `dll/win32/fltlib/management.c` 的 `FilterpInstanceFindFirst`（+21/−2），保留 MIT 署名。

## 双架构首轮实证

MSVC 19.52.37029，Hostx64 → x86 后 x64 串行。前后完整 `management.c` × Native OFF/ON × 两架构 `/c /X` **8/8 退 0、零诊断**。每件实核 79 个头和包含顺序；COFF `014C/8664`，两族 First/Next/Close 在 x86 为 `@24/@20/@4`、x64 无装饰。未链接或运行产品。

每侧回核 31 段产品源码、3 段宿主夹具，`transport.h` 末尾的库包含按原入口延后；两侧模型仅 `library.inc` 不同。原夹具、独立 controls 分编，8/8 编链成功。每架构运行前核 COFF 未决符号、局部替身与 PE：仅导入 KERNEL32，静态 CRT 带入的文件 API 非模型设备调用，Nt/Zw、事件、句柄与传输均在进程内。

| 实测（x86 / x64） | 前像 | 后像 |
|---|---|---|
| 原 `fixture.c` | 九项 `00000000`，仅 `:204 !mismatches` 退 1/1 | 九项 `DEADBEEF`，零差、退 0/0 |
| 同码 `801F000B`：筛选器绑定 / 首行取引用 | `00000000 / 00000000`，退 0/0 | `13579BDF / 00000000`，退 0/0 |
| 错判路径为本地拒绝 / 错判路径优先于未就绪 | 分别在 `:83 / :81` 退 1/1 | 同前 |

原夹具首差为 `:133` 的 Full、255 码元、`801F0013`。四次均 **40 尝试、34 打开、34 关闭、31 CREATE**。路径仍先开固定设备、建事件、发 CREATE，注册就绪检查先于名称检查；保留 `80070002/80070005/80070006`（事件桩）及 `801F0007` 的先发错误。负控各自命中预定断言，无重试。

## 契约与差异

- 筛选器名 1–255 个 UTF-16 码元、无 `\`：打开或绑定失败不读写外长。`Transferred` 仅取址，开失败未赋值亦不读取。CREATE 只传 `12+2n` 字节，缓冲输入无回拷；失败后只查栈上已复制的 `Bind.Name[0..n)`，遇 `\` 仅清长度，不改错误。卷仍清零。
- 绑定后才取行。空表 `80070103/0`；短读 `8007007A/需量`、无部分写。First 失败交 −1，已开临时柄自关；短 Next 不推进，STOP 后调用者关原柄。旧 `RowsUser.inc:130–133` 查无前计数已为零，不能区分未写和写零。
- 据 Windows 静态对照（`DeliveryIntakeR4` 的 `Windows70NamesFirst.tsv` 第 16 行，整表 SHA-256 `3a85f93cc53a06c0c54807ab65ff235c189529e245679310a8fb1b3d2d205667`），合规名查无与空表符合样本。正常管理器下，空名、含 `\` 名项目仍 `80070057/0`，Windows 查无为 `801F0013/未写`；256 项目本地 `80070057/0`，Windows 在绑定时同码未写。卷解析阶段仍不同，项目未发布卷 `801F0014/0`；R0 直接枚举未命中仍清零，Windows 可保留。故障注入仅证模型，不作系统实测。

首轮收据（`InstanceFirstOrderRunR4` 的 `receipt.json`）SHA-256 `a845e0590497c684aef9f57d4cc5c230fce0f7250899835df4b560c8ba7f6103`。
