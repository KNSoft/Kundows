# 普通开发线：源码、边界与维护

当前目标和指纹见[上级 README](../README.md)，50 层后的原件及独审见[逐层索引](ReviewIndex.md)。唯一构建顺序是 [Series.tsv](../../../Series.tsv)；`Layers` 下的 `.diff` 供开发、逐层重建和归属核查，不能再加入清单。工具 [IntegrateFilterManager.py](../../../../../../Build/IntegrateFilterManager.py) 仅要求 Windows、Python 3.9+、Git for Windows、固定 Kundows 与 ReactOS 的本地对象，无归档、宿主夹具或其它输出目录依赖。

## 首次接收

接收需 Git for Windows 2.42.0+。`inspect` 使用 `git cat-file -Z`，以 NUL 分隔输入和输出。

把新包 `Overlay` 的全部内容按原路径逐字节覆盖到干净、已初始化 pin 的独立 S 根（示例为包的同级目录 `../FreshS`，路径不含空格）。任一步失败即停：

1. 在新包根执行 `python -B Overlay/Build/IntegrateFilterManager.py --repo ../FreshS inspect pin`。
2. 在接收根执行 `Build\ReactOSSeries.cmd List amd64`，再连续执行两次 `Build\ReactOSSeries.cmd Apply amd64`。Win32 对应 `i386`。
3. 回到新包根执行 `python -B Overlay/Build/IntegrateFilterManager.py --repo ../FreshS inspect target`。

通过后按[专题页](../README.md#build-and-check)构建。`Build\ReactOS.cmd` 已随包交付，无需再打补丁；`Configure.cmd` 会重入 Apply。`inspect` 只读检查两侧 HEAD、索引、覆盖文件、工作区差异集合与投影字节。`report.json` 的 `target_git_files` 为 Git blob，`projection` 为 Windows 检出字节，两种散列不可混用。

## R2 已审输入（1–50）

| 原层 | 内容及界限 |
|---|---|
| 1–18 | 原 S 默认项至 005，补丁在 [Patches](../../../) 原路径。切点 `337c3ec5e0cd84ebd1a6f1e437c6ecb4ba5aebed`。 |
| 19–28 | S 普通 010 起的十项，含注册/退役、卸载、公开查询、FltLib。 |
| 29–41 | 已合流的 FastFAT 卷、实例、管理及上下文。 |
| 42–46 | CREATE owner、退役修正、两次合流和有限对象查询，至 `f4a350a3e26298b81293f44d215fdc93d774fde6`。 |
| [47](Layers/047-NativePublicOperationStatus.diff) | `84c2033c…`：`FltGetIrpName @144`，没有 `@145`。 |
| [48](Layers/048-NativeUnsupportedContract.diff) | `a30133fb…`：三处名称请求清空输出并返回 `STATUS_NOT_IMPLEMENTED`，未提供名称生产。 |
| [49](Layers/049-NativeReadSetOwner.diff) | `4358dfb1…`：两份 ReadSetCompletion 叶源码，按原收据还原统一差分；与 50 一并由 Handoff Review 覆盖。 |
| [50](Layers/050-NativeReadSetHandoff.diff) | `8c5c08c1e12cab51caa953e15b1619ee853507f5`：限定同步 READ / Basic、EOF SET 的无订阅交接。 |

截至 50，`FLTMGR_NATIVE_FAT_VOLUME` 默认 **OFF**。活动表仍前置拒绝，交接没有接入客户 pre/post。这里的证据只覆盖开发源码重放，不含产品编链、介质、内核运行、最终候选或 G0 签收。

[layers.json](layers.json) 按序绑定原位置、SHA-256、精确前后树、输入封签及独审散列。原位置是归属标识，不是运行依赖。1–28 取 S 的 blob；19–28 另以 `Layers/序号-原名.diff` 展开，29 起按 `file` 读取。49 中 `leaf_payloads` 给出原始 `.c/.h` 指纹。完整原差分保留各作者、适用许可和已被后层替换的通知。沿用 [ReactOS COPYING](licenses/ReactOS-COPYING) 和 [Kundows contributors MIT](licenses/Kundows-MIT.txt)，不统一改许可。045 的状态及同步完成逻辑改编自 Ged Murphy 原文件及 Copyright 2023 Ratin Gao 未合入的 [ReactOS PR #5100](https://github.com/reactos/reactos/pull/5100)（`a585448721ff23f3c92060b15d821b5483c5c402`），GPL-2.0-or-later。

## 复核与更新（从合并覆盖包的 Kundows 根执行）

```powershell
python -B Build/IntegrateFilterManager.py verify
python -B Build/IntegrateFilterManager.py pack ../R2-copy
python -B Build/IntegrateFilterManager.py pack ../R-next ../approved/layer.json
```

`pack` 目的目录必须不存在；无增量时重建同一包，有增量时可按序再给多个文件。工具可直接从另一份 `Overlay/Build` 运行；在动作前传 `--repo` 指定本地对象源、`--scratch` 指定已存在的临时父目录（默认 `%LOCALAPPDATA%\Temp\opencode`）。原件和已交包只读。新包内的 `Overlay` 即下次输入。

每层一个来自明确独审结论的 UTF-8 JSON，补丁与复核文字放该 JSON 旁，文件名限简单英文名。字段仅 `origin`、`before_tree`、`after_tree`、`sha256`、`review`、`review_sha256`、`credit`、`scope`，实例见 [layers.json](layers.json) 第 51 层的这八项。前像取当前包的 `target_tree`，全长散列用小写。复核原文须明确写出完整 `after_tree` 和补丁 `sha256`。

工具核对声明与原件，不替代人工独审。每次从精确 pin 按原序正逆核树，在 005 切点重新生成完整索引差分，重算目标及文档；再以两份新投影跑 S 的正式 loader 并逆回 pin。只接收连续、可逆、适合小投影的补丁。新树只投到另一份干净 S + pin；已有后像只供同版重入。loader 非事务，失败即停，丢弃该投影。
