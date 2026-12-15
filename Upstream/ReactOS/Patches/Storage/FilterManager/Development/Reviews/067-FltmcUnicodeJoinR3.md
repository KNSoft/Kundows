# FltmcUnicodeR2 — 正式第 67 层合流独审

**限开发源码通过。** 正式 66 可直接接 `FltmcUnicodeR2.patch` 原字节。前审的目标编链与输出测试证据可复用；**仅写控制台仍可能乱码并返回成功**。

```text
before_tree   7d86d0b036730200c1471aea13d73f094cd9f913
after_tree    1a3276d2805d7e495bf7fbd17b7acac8945aa91d
inverse_tree  7d86d0b036730200c1471aea13d73f094cd9f913
repeat_tree   1a3276d2805d7e495bf7fbd17b7acac8945aa91d
patch_sha256  d6c1319843763f671f87ced8ae90d5248718206279a35013ee5c9897cbb88862
```

## 独立实放

核 Kundows `bcfeceb2b8d2def8737bce9ffb3c7e93756b2589` 固定的 ReactOS `4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6`。私有索引保留全部 29,542 项，按对象号取所需 blob，`write-tree --missing-ok` 核回 `4235676edbfe14f665fbb72c5ad712d55e123d9f`。按封包 Series 前 18 项逐树实放，再放 010 聚合及两件前缀：

| 层 | 输入及 SHA-256 | 放后完整树 |
|---|---|---|
| 64 | IntegratedSupportR3 SHA256SUMS（112/112）`a7b57340f648a5ea4fbe5c4435ae4cc69edcfc4a98743c1a56b83acc83ce779a` | `81f87b5e2f77311fc599fa256f5b906974e15604` |
| 65 | SetupNoticeR3.patch `62d55e9943f334d4950d8832969fcdfab07a761eb1e020c6b493cf130d61a182` | `2dc71eea5ce7003e6d80b32ddb0c19d6555733bc` |
| 66 | DeleteContextJoinR3.patch `47be986deea7b40a371703389e315a347ebbe77e44b9634b03b1ca31f1081ead` | `7d86d0b036730200c1471aea13d73f094cd9f913` |

核同 `DeleteContextJoinR3.md` SHA-256 `33326dc410fff7368bd1c3ef69b1908a0118caa1d95a3661dbeac039dc314d3a`，该包清单 12/12。`FltmcUnicodeR2` SHA256SUMS `383d5f89dae067b4eb6bc066d56d383e0b7bbcbd4d0c6e92c60d8575b515bcd6`，13/13。

第 67 层用 Git 2.50.1.windows.1 `apply --index --whitespace=error-all`，正放、`-R` 实退、再放均先 `--check`，逐次核实文件与树。两次正放 `diff-tree -r --check` 均通过，`--binary --full-index --no-renames -p` 重生差分均与原件 12,853 字节完全相同。仅 `base/applications/fltmc/fltmc.cpp`，100644，17 块零偏移，+174/−33；blob `90e3ad5258fb983132bb4036bd8bbb9ff7927d18` → `3676382f8396e2af873113a1d84a5ceb8bca5a98`。参数分派、管理前置及 18 处 FltLib 调用表达式未变。

## 前审证据为何适用

核同原审 `FltmcUnicode.md` SHA-256 `fbeadd7f8cc216d30cfb7c74b67e6d2ae018d3420629ecf4bb9925d3b63f8252`。其“第 65 层”是 **64 直接接本件**。本次复现该试后像 `320bfc12b0781294206196ac321facb134390a7e`，再实放正式 65、66 亦得正式 67。64→66 与试后像→67 的完整差分逐字节相同，仅 SetupAPI 的 `install.c` 和驱动 `fltmgr` 的五个文件；分别重生两层也各等于原件。

两线 `fltmc` 目录均为 `284570135fe62406448e6b55de2fc831fb62d6d5` → `e68d1923cb06db251a778e525ee430983f969914`。逐侧比对根构建规则、MSVC 工具链配置、CLI 工程与资源、SDK（含 ATL、运行库及生成工具）、FltLib、MSVCRT、Kernel32、Advapi32、Ntdll、cmd 和 ConSrv 等 7,251 项，路径、模式、对象号一致。CLI 导入库取自 `fltlib.spec`，与驱动的 `fltmgr.spec` 无关。

另从 64 逐层退至 52，仅加 054、059，再接本件，复现原交件独立线 `35221711fa65541ee82b93901ae383fada67513a` → `b510419fd4d920f9ecf9a2bcac3ba2b8be33a1d8`。核同两代前包清单 17/17、13/13，复原 Win32/x64 的 441/407 项源码清单及前后摘要，合计核验 445 个路径、447 个 blob。独立线与正式线在清单内仅 `sdk/include/ddk/fltkernel.h` 不同，原审记录的 112 个 CLI 实际包含头中无此项；**原审组合线与正式线对应清单零差异**。

## 验收限度

- 复用原审试后像 MSVC 19.52.37029 Debug 原目标双架构编译、RC、链接及内存出口验证。本次无新增编译输入，未重编或重跑替身。原工程控制台子系统 Win32 5.01、x64 5.02，VS 仅 en-US；交件小闭包均 5.02，17 语种来自另编的合并资源。
- 本次静态复核交件 PE 和收据。两架构后像均导入 FltLib 18、MSVCRT 21、Kernel32 33、Advapi32 3，18 项均匹配同架构 DLL 的 28 项具名导出。原审桌面替身每架构 143/143 组、426 次（管道 142、文件 142、模拟宽控制台 141、只读文件 1）；两架构 `fixture` 收据相同，中文消息、挂接后断管及短写的捕获字节与摘要相符。
- 可查模式的输出控制台走 `WriteConsoleW`，同步文件和字节管道写无 BOM 的 UTF-8。首写失败不分派；短写等输出错误退出 1，可能已写前缀。挂接返回 `S_OK` 后显示失败不重发，退出 1 不代表变更未发生。
- **仅写控制台例外为静态判定。** `cmd` 的 `>CON` 可传仅写句柄；查模式需读权（`consrv/console.c:1667–1671`）。查询失败后 `fltmc.cpp:48,78–89` 将 UTF-8 交给 `WriteFile`，控制台转 `WriteConsoleA` 并按输出代码页解释，可能报告全写（`kernel32/client/file/rw.c:38–47`、`consrv/condrv/text.c:785–823`）。替身未覆盖此情形。结论不及整机构建、客体显示、真实权限或管理操作结果。
