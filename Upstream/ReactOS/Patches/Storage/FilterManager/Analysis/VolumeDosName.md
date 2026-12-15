# 100：FltLib 从卷名取得 DOS 名

> 下文“本分支”及短序列实测专指 `50a98576`。本次合流采用 050 的纯上下文修订；未改变 100 或历史客体记录。

[100-FltLibVolumeDosName.patch](../Development/Layers/028-100-FltLibVolumeDosName.diff) 实现既有的 R3 入口 [`FilterGetDosName`][ddi]。它从调用者给出的卷名查挂载路径，不推算盘号，也不打开 FltMgr。改动限于 `dll/win32/fltlib/`：从 `stubs.c` 删除原来的 `E_NOTIMPL`，在 `volume.c` 实现函数，并将该文件加入 `CMakeLists.txt`。DLL 导出表及内核均未改变。

## 名称与缓冲区契约

1. 先用带尾 `\` 的输入调用 [`GetVolumeNameForVolumeMountPointW`][guid] 取卷 GUID。若失败，在原输入前加 `\\?\GLOBALROOT` 后重试，使 NT 设备名也能解析。第二次的 `ERROR_NOT_A_REPARSE_POINT`、`ERROR_INVALID_FUNCTION` 转为 `ERROR_INVALID_NAME`；其他错误保留其 Win32 含义。
2. 用 GUID 调 [`GetVolumePathNamesForVolumeNameW`][paths]。从返回的 `MULTI_SZ` 取**第一条**挂载路径，去一个尾 `\`。有卷但没有挂载路径时，结果是成功的空字符串。如果提供者返回 `ERROR_MORE_DATA`，则传播 `0x800700EA`，不发布部分列表。这两步分别复用 ReactOS pin 已有的[挂载点解析][ros-guid]和[卷路径查询][ros-paths]。
3. 输出容量以 **WCHAR** 计，必须容得下终止 NUL。因此 `C:` 需要 3 个 WCHAR，空串需要 1 个。调用者容量不足返回 `0x8007007A`（`ERROR_INSUFFICIENT_BUFFER`），在写入前结束。有卷无路径、不存在的卷、缓冲区太短是三种不同结果。

## Windows 宿主与源码夹具

Windows 11 x64 build `26300.9974` 的原生 `fltLib.dll`（SHA-256 `c66bf3450aae154d5602e92c95fe49d81f3848c9113db607ff2abcaaa4b3bb24`）在 RVA `2A3B`、`2ABD` 两次取 GUID，`2B24` 取路径列表；WOW64 文件（`f52cd7a4a483e7f5260b62217460a0625686ab7f0f362a204dd39fab4f0649b9`）对应的调用在 `2692`、`270A`、`2762`。这是 DLL 的静态行为对照。以下返回值来自执行公开入口：

| 环境 | 观测 |
|---|---|
| Windows，原生 x64 / WOW64 | 每种 ABI 都用同一个探针分进程加载系统 DLL 和 RC2+100 应用目录 DLL，各 **17/17**。从实际系统盘、GUID 和 NT 设备名取得 `C:`；容量 0/1/2 均报短且不写，3 恰好成功。还实测了一个已知但没有挂载路径的卷：容量 1 写 NUL，0 报短。 |
| [源码夹具](../Tests/VolumeDosName/Fixture.c)，x64 / x86 | 每种 ABI **10/10**。编译实际 `volume.c`，只替换取 GUID 和取路径列表的两个提供者。验证仅目录挂载（含非 ASCII 字符）、多路径首项、部分列表和错误传播。仅目录挂载属于夹具覆盖，未在宿主或客体挂载新卷。 |
| 已安装的 ReactOS amd64 差分客体 | 系统 DLL 的 15 个调用都是 `E_NOTIMPL`，RC2+100 应用目录 DLL **15/15** 通过。[客体记录](VolumeDosNameGuest.md)给出提供者身份、短缓冲哨兵和全量差分。没有 i386 客体成绩。 |

## 专题登记与 RC2 构建顺序

本分支登记的 100 原件 SHA-256 为 `792301f78b2ac4f4e86c17d782c4f311cbb7c5baff0bde48903c81ff24419d11`。在 ReactOS pin `4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6` 上，专题短序列为 `005 → 045 → 090-DefaultPortSecurity → 090-PublicPushLocks → 100`。按默认 amd64 清单实跑 `List → Apply → Apply`，第二次 Apply 不再改动文件；加入 100 前后的源树分别为 `d290392735050bd3e2ba62f29d4267be8a598cc1` 和 `d21cf37e6165c0784cac03203053106ebc03bb85`。从后一棵树实编的 x64 DLL 与 Windows 系统 DLL 各通过 17/17，源码夹具通过 10/10。[复跑步骤](../Tests/VolumeDosName/README.md)

**与 RC2 集成时先 050，后 100。** 封版 050 的 CMake 补丁以 `stubs.c` 紧接 `.def` 为上下文；100 正好在两者之间插入 `volume.c`。这也使原件 050 在叠好 100 后无法按该上下文反向识别。完整组合须按序从干净源重放，校准上下文后另验第二次 Apply。历史客体候选使用的是封版 RC2 源树 `937d0e601c4136e61f02ea190272c0abb267e538` 加 100，得到 `01cc02e75740d4e260bad7f0d79994937aebd32a`；其全量计数不适用于专题短序列。

[ddi]: https://learn.microsoft.com/en-us/windows/win32/api/fltuser/nf-fltuser-filtergetdosname
[guid]: https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-getvolumenameforvolumemountpointw
[paths]: https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-getvolumepathnamesforvolumenamew
[ros-guid]: https://github.com/reactos/reactos/blob/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6/dll/win32/kernel32/client/file/mntpoint.c
[ros-paths]: https://github.com/reactos/reactos/blob/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6/dll/win32/kernel32/client/file/volume.c
