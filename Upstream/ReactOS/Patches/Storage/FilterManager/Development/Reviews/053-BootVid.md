# BootVidDibRows — 普通启动显示独立源码验收

**通过，准入原补丁。** 正式单线承接已审 SET 快照，第 53 层只修复 BOOTVID 在绘制未压缩 4 bpp DIB 时的取行方向和行地址计算。普通 OEM 图、RLE4、顶向下 DIB、裸缓冲及调色板路径的离线对照通过。此结论不推定旧机停点或实机启动结果。

```text
before_tree: 7e913e39148f279172baf72d8e95a0278f211c4f
after_tree: d0722da4d6a00851faff516a13f4b61ca2654031
patch_sha256: 96c558490e57ec10b02d49ba9529973473983e7d10e10ce84a283db393867ca4
```

## 两个前像的独立叠放

固定 Kundows `bcfeceb2b8d2def8737bce9ffb3c7e93756b2589`、ReactOS `4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6`。核 [51 层包](../IntegratedAbiR2/SHA256SUMS) 全件，私有完整索引从 pin 重放原 S 前 18 项至 `337c3ec5e0cd84ebd1a6f1e437c6ecb4ba5aebed`，加 51 层包的 010 聚合得到 A。B 为 A 加[已审快照](SetSnapshot.md)（`e4d9f265cf1f8bf44a4b590b718ad685e43b90fd2e0cca2d8bac65f789f05c70`）。

| 起点 | before_tree | 加 [BootVidDibRows.patch](../PlainBootSourceR2/BootVidDibRows.patch) 的 after_tree | 逆回 / 再放 |
|---|---|---|---|
| A，单独对照 | `c8df66c1038a7585efa2f3fd1037edf01e40dc99` | `f0c34279df9c4519f3b4b0b2400feaf43464e6e9` | 精确 A / `f0c34279…` |
| B，正式接入 | `7e913e39148f279172baf72d8e95a0278f211c4f` | `d0722da4d6a00851faff516a13f4b61ca2654031` | 精确 B / `d0722da4…` |

两处均用上述同一 `patch_sha256`。对快照与显示补丁每步 `git apply --cached --whitespace=error-all --check` 后实放，逆向另加 `--reverse`；每步核 `write-tree`。从 `d0722da4…` 单独逆快照回 `f0c34279…`，再正放回 `d0722da4…`；按正式次序逆显示、逆快照回 B、A。两处快照差分与快照原件逐字节相同。

两处显示差分仅 `drivers/base/bootvid/common.c`，100644，+10/−18，`git diff --check` 通过。Git blob `eff7be123dea1f5b03d515f0ec98f326b0f58f92` → `32a237a6b9bc30ccb3855934b806f1169c744dc2`，后像 LF 文件 SHA-256 `484218c584b5f9614add9c311fbfce2c55bc8825e4849f235cc3f6489c2d450c`。两处 `git diff --binary --full-index` 同为 `31c44f9a378a6c8c8072f391e23c798ae480febf8cf3ddadcbc7d3a5da71e42c`；去其 `index` 行与原件从 `diff --git` 起完全相同。保留原件说明头，不改锚点。原文件 GPL-2.0-or-later 及 Gregor Schneider、Rafal Harabien、Stanislav Motylkov 署名原字节保留。

## 功能与边界

- `common.c:42–105,347–373`：沿用 DWORD 行对齐和像素基址。私有 `BitBlt` 新增方向参数；对 `y = Y - Top`，正高度取 `H - 1 - y`，负高度取 `y`，以 `(SIZE_T)Row * Stride` 定位。旧代码把负 LONG 行距传给 ULONG 参数，在 AMD64 上不能得到所需的逐行回退。190×224 的 4 bpp 图每行 95 B 加 1 B 填充，显示行 0、1、223 的偏移分别为 21408、21312、0。原高半字节优先及逐行复位不变。顶向下用局部高度，原先会翻写负高度的副作用已去掉，同一 DIB 重画仍正确。
- `common.c:108–303,316,321–360`：`RleBitBlt` 函数体、RLE 分派与调色板调用原字节相同。两个公开入口及 `bootvid.spec` 不动。`VidBufferToScreenBlt` 固定 `FALSE`，按调用者原行距自顶向下；0 尺寸淡入请求仍只更新调色板。共享图形代码同时用于 VGA `bootvid` 和线性 `lfbbvid`，不按品牌或菜单硬编码。
- 固定 S `Build/OEM/assets.py:29`、`stage.py:127–158` 仍用 `OEM/Kundows/Assets/boot.bmp`（SHA-256 `06206b0f9d58db725c679808e89062116b2f9b75215776c9975f0f2474f7c59d`）替换 `ntoskrnl/inbv/resources/logo.bmp`。原 `boot/` 树、`base/setup/lib/bootsup.c`、`ntoskrnl/ex/init.c`、`ntoskrnl/inbv/` 在上述四树一致。普通 `/FASTDETECT` 保留，未添加 `/SOS`；Debug 默认项及 `/SOS` 页眉页脚选择不动。`DisplayBootBitmap(SosEnabled)` 的普通标志、原调色板暂黑与后续淡入调用顺序未变。

## MSVC x86 / x64 独立桌面对照

MSVC 19.52.37029、SDK 10.0.28000.0，`/TC /std:c11 /W3 /WX /Od /RTC1 /MT /DDBG=1`。前后完整 `common.c` 分别编为桌面对象，原 `precomp.h`、公开 `bootvid.h` 和 `display.h`；提供 NT 类型与内存像素、填充、调色板边界，未替换解码器。COFF 机器号和 x86 `_VidBitBlt@12` / `_VidBufferToScreenBlt@24`、x64 无修饰名称均吻合。按位置比较每一像素、调色板和调用后源字节。

| 每架构输入 | 结果 |
|---|---|
| 原 12 张 RLE4：barserver、barwksta、copyright、fserver、fwksta、hibernate、hserver、hwksta、line、logo、progress、shutdown | 前后均与独立 Python RLE4 解码一致，实际执行原解码和填充路径。 |
| 裸缓冲（宽×高 / 行距）：22×9 / 24、7×3 / 5、638×6 / 640 | 前后均与按行解包一致，覆盖动画行距及奇宽。 |
| 修订后 OEM 原色表和暂黑色表，位置 (225,94) | 两种各 42,560/42,560 索引匹配独立去填充反行结果。 |
| 修订后 9 像素宽，带填充，正负 4 行及正负 1 行，各重画两次；另测只更新调色板 | 8 次绘制及调色板请求全部符合预期；源头和像素字节不变。 |

用固定 `bootanim.rc` 的 `IDB_LOGO_DEFAULT` 单条声明及原资源 ID 实编，21,608 B DIB 与 S BMP 去掉 14 B 文件头逐字节一致，SHA-256 `e742d32e6ad85a8faff4ae3b328b19051642ceac5c644d8520c69ba1965bc6ac`；OEM 显示顺序索引 `0e122bdc7ff73b152e97f9d768e7ab8a04acf8f22f9c0f774dff111b4c23e713`。两架构结果相同：前像 15 个兼容对照 137,836 B，SHA-256 `745fff659906b28eb9844d0b7fac855a243897c96153219a694e06a020797303`；后像共 26 次、223,136 B，SHA-256 `3f3015bd1c63d41152df0e25825df2e6aa3270e11dd9671823dc07924913e11a`。

## 后续整机输入

`Build/IntegrateFilterManager.py` 接收原补丁和此复核，按最后一层目标重算 010 的 full-index 差分。按快照、显示顺序一次 `pack`，仍是 18 + 1，不增列单独的 BOOTVID 清单行。`OemBuildR2/Build.py:143–248` 取该清单、**聚合**散列及完整目标树；保护的根 `boot` 不匹配 `drivers/base/bootvid/common.c`。已在两树独立核切点至目标的保护路径、顶层 CMake 与 FLTMGR 选项。`setup_identity:360–370` 对实际导入的 `bootvid.dll` 仍要求同次 Debug 输出与两处介质文件相同，且 MP 导入能绑定。未调用占槽入口或放宽检查。待新整机实际构建、介质验证和普通项及默认项启动回归。
