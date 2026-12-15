# 第 70 层独立合流审查 · FltGetVolumeGuidName @179

**通过。** `VolumeGuidParityR3.patch` 原件可接正式第 69 层。限 NT 5.2 SP1 开发源码、调用者持有效引用的已发布既有本地 FastFAT 磁盘卷，且 MountMgr 有合格在线 NT 链接。要求 PASSIVE_LEVEL、特殊 APC 可用、无顶层 IRP；禁止在挂载前后回调或 `InstanceSetup` 中调用。Native 默认 OFF。

## 完整树与归属

固定 Kundows `bcfeceb2b8d2def8737bce9ffb3c7e93756b2589` 的 gitlink 为 ReactOS `4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6`。`IntegratedToolingR3` 清单 127/127，前 18 项逐件与固定对象、逐树与记录相符；接 010 到 `2dc71eea5ce7003e6d80b32ddb0c19d6555733bc`。按序核 SHA-256 并实放 `DeleteContextJoinR3`、`FltmcUnicodeR2`、`FltmcResultJoinR3`、`Context203R3`，66–68 树均吻合。本件清单 6/6，宿主依赖 `VolumeGuidR2` 7/7。

```text
69 前像 = 逆放   01e721a14af16d212411770b39219900934e618f
70 正放 = 再放   a625574ba4f6af25b437f12b0eedde3b9d7286fa
补丁 SHA-256    cb63ee0454e804c2c6db41b1711d6b3aed268cd6923abf89551f32ef0ceb1e35
清单 SHA-256    cec810c7a5146312bd74a2010d2c9c61b26227255a18c4faaa06f7406684bc55
```

私有完整索引与 Windows 投影逐次 `apply --index --whitespace=error-all --check` 后实放并 `write-tree`。重生 full-index diff 逐字节相同（4,753 B，5 块，+44/−26）。仅 `drivers/filters/fltmgr/VolumeName.c`，blob `cc8eb19943dcf53bbd9a9150f97c2693501b2874` → `e899a77d54260c7d6faba519bb58a877ef22f314`，后像 LF SHA-256 `14c754323f77db0fbae91964f9dfeef0179d0bb22f6cfd66e86bdfb4fde2912d`。归属 Kundows contributors，2026；沿用文件头 GPL（ReactOS COPYING）。

原六字段的 `59a71b9d6a798b66eee70f5b3d718251257613ce` 是直接第 66 层 `7d86d0b036730200c1471aea13d73f094cd9f913` 的独放树。实算两路文件前后像相同；独放树再接 67–69，完整树恰为上述第 70 层。

## 实编与宿主复核

MSVC 19.52.37029，WS03 SP1，i386 / AMD64 × Native OFF / ON，69、70 的完整 `VolumeName.c` 均实编通过。包含跟踪确认使用第 69 层 `fltmgrint.h`（blob `fdf08704938294eb697327697b7d44b2cbc9b692`）。项目与 WDK 头、导入库及实单元符号一致：`_FltGetVolumeGuidName@12` / `FltGetVolumeGuidName`；项目导出号 179 唯一，各配置前后导入集相同。项目头第二参仍标 `_Out_`，较 WDK 与实现的 `_Inout_opt_` 窄，ABI 相同。

取正式树 GUID 段、MountMgr 填表、RTL 解析及卷检查源码，模拟设备、完成、等待与锁。每架构 OFF / ON：前像 51 / 53、后像 124 / 126 例全过，输出与封件逐行相符。另每配置遍历两种名长 × 有无第三参 × 全部 65,536 种容量，共 262,144 次；再测挂起扩容及状态变化 132 / 156 例，全过。

| 已取名并通过复核，L 不含 NUL | 宿主结果 |
|---|---|
| 无尾 `\` / 单尾 `\` | 保留首个合格链接原拼写，L = 96 / 98 B；双尾、计入 NUL、坏十六进制均拒绝。 |
| 第二参空且提供第三参、Buffer 空或容量 < L | `STATUS_BUFFER_TOO_SMALL`，有第三参写 L；已有的 Length、Buffer、MaximumLength 和缓冲字节均保留。 |
| 容量为 L、L+1、L+2 或更大 | 成功，Length = L；余量 0 / 1 B 不补零，余字节不动；≥2 B 仅在偏移 L 补一个零 WCHAR。 |

空卷或两输出均空报 `STATUS_INVALID_PARAMETER`。取名或复核失败时，可用的 Length 和所需值均清零，缓冲字节不动；下层同报 `STATUS_BUFFER_TOO_SMALL` 也走此分支。

查询前校验发布对象与当前 VPB；查询成功、归还控制文件引用后再核，探长亦然。等待中同名替换、归还文件引用时撤列均报 `STATUS_FLT_VOLUME_NOT_FOUND`；VPB 失配或二次借用被拒报 `STATUS_FLT_DELETING_OBJECT`，ON 另核 owner 与关闭状态。复核前未写出名称或长度；逐笔核对借还对象，含替代卷，等待时无临时卷借用或卷锁，退出无遗留文件引用、池或锁。

**有意差异。** 已核 `WindowsStatusR3` 两份静态记录的 SHA-256。`VolumeGuid.md`（fltMgr.sys 10.0.26100.9974）支持两种长度和短缓冲保留；`CopyUnicode.md`（ntoskrnl.exe PE 10.0.26100.10248）补证余量规则。项目按 WDK 10.0.19041.0 `fltKernel.h:4331–4339` 的 `_Out_opt_` 输出合同，**成功也向非空 `BufferSizeNeeded` 写实际 L**；该版 Windows 成功不写第三参。不能据此判为同版同义。离线结果不证明实际卷枚举、具体尾型或内核并发行为。
