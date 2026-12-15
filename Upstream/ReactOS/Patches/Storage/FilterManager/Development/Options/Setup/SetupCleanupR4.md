# SetupCleanupR4 · 独审

> **专题可移植审签文本副本**：仅对历史链接作格式整理。下文引自原审签，未重新审签或复测。
> - 原审签 `SetupCleanupR4.md` SHA-256：`13579bf801f3f9e4a28099bd9727dee1adbb99146c385a0cfae6f245ebb6e809`
> - 原 `layer.json` SHA-256：`f5b3cde7e708ea6b477fe74a6d0ddc657355568c59b1323afa20624896b85d70`

**通过：** 原补丁 `SetupCleanupR4.patch`（SHA-256 `d2ee2fcab31bbf6b925c6121479079c2b9830be3e1ee5fbe0636bbacba5df784`）直接 IntegratedNativeR4 第 70 层，限源码、完整单元编译及纯内存回归。仅 `dll/win32/setupapi/install.c`（100644，+20/−2）。私有索引取已封 `G:\kwr3` 全部 29,566 项，实放单文件；`git apply --index --whitespace=error-all` 正检、正放、逆检、逆放均为 0。`write-tree --missing-ok` 核树，完整差分与原件、逆回文件与前像逐字节一致。

```text
patch_sha256  d2ee2fcab31bbf6b925c6121479079c2b9830be3e1ee5fbe0636bbacba5df784
before_tree   a625574ba4f6af25b437f12b0eedde3b9d7286fa
after_tree    e4d4f72df9cb344990c57b9cc2b687afe6691d11
inverse_tree  a625574ba4f6af25b437f12b0eedde3b9d7286fa
prepare.py    acc4284ca4c89034d4fd5d1d2b92ff2d0b9ea08cdabc994edb40b102b781e387
fixture.c     5439c383c398e926b743533353c2d18bc5bb8200be728a3cf226316b95dd54f2
probe.c       f444e1d2c0471dae08b2ebba41c845d2c11eabb73386a066290dc3a5ae2e24bd
```

- **所有权与首错。** 前像早退漏掉当行字段，二读失败自释后留悬指针。后像 `GetStringField` 自释后清空并还错，核过全部 13 处调用。名称、节名同进程堆，正常逐行释放清零，`done` 仅收当行余项。依赖填充失败仅自释一次；失败的 `InstallOneService` 与外层 ExW 跨关闭、释放、TRACE 保留进入 `cleanup`/`done` 时的错误。
- **实编。** MSVC 19.44.35230，沿用 SetupDependenciesR2 `/TC /c /X` 和原警告选项。两架构共用已封 `G:\kwr3` AMD64 的 `winnt.h` 和 20 个 WIDL 头，非 R2 分架构生成；每架构前后各 149 头一致。完整 TU 4/4，仅 COFF；i386 `/WX` 0→0，AMD64 C4267 11→11，源行及诊断逐条相同。
- **内存实测。** 原夹具与断言未改，用实放后像、已封解析器及 R2 向量独立重建同字节探针。外部操作全桩，先验导入仅 CRT 再串行运行，i386、AMD64 各 **145/145**，退出 0（模型 `/W3` 警告另计 11、22）。17×7 核多行、依赖字节及更新掩码；8×2 依赖故障均 FALSE、首错吻合，第二行未开目标、不取第三行；另 6 组字段故障及占位、坏标志、缺必填、关联失败均符预期。
- **边界。** 字段 1/3 失败沿用行查找/字段 2 的 `ret`；`display.inf:48` 缺字段 3 仍停在首行并返回 TRUE/87，坏标志再缺字段 3 为 FALSE/87。保错不等于纠正返回值或整批回滚。原版权及 LGPL-2.1-or-later 保留，Kundows contributors 2026-12-15 声明已涵盖本改动；分发仍须依 §4 提供完整对应源码。未运行完整 TU 或真实安装、设备、服务及注册表逻辑；不作最终合流判定。
