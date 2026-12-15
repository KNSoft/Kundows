# ParseFileNameR2 — 独立复核

**通过。** 下列两路可直接采用 `ParseFileName.patch` 原件。第 61 层以 MultiContextsR2 另获准入为前提；本审不授予该前置件准入。

```text
第 61 层（接 MultiContextsR2 候选）
before_tree:  75c8845e0ae4dcc963eacdb610c8bc52055d9c20
after_tree:   fad230d327a00e18b0c78ecfe4652a33e1ff5fa3
patch_sha256: 7eff980f93229b1f8ee2254876f6db4dc1a93dbb70854618cd37ba011ca6ddbf
inverse_tree: 75c8845e0ae4dcc963eacdb610c8bc52055d9c20

第 60 层（略过 MultiContextsR2）
before_tree:  a9771402d68c3ec3cb10eff3c4c5ef7cb35186a4
after_tree:   92e587b638c1c7ebdac2159270e6e80acc569130
patch_sha256: 7eff980f93229b1f8ee2254876f6db4dc1a93dbb70854618cd37ba011ca6ddbf
inverse_tree: a9771402d68c3ec3cb10eff3c4c5ef7cb35186a4
```

**实放。** 交件封签 5/5，原第 53 层单放收据逐字段复现。独立从 pin 经前 18 项和 010 聚合恢复 53，核摘要依序实放 FltmcCommandsR2、ExLocksR2、StreamHandleJoinR2、InstanceOrderR2、RelatedContextsR2、FltmcParityR2 至 59，再分两路。两路均用私有索引及实文件，逐步 `git apply --index --whitespace=error-all --check` 后正放、逆回、再放，树和字节精确复现，错向均拒绝。两路目标文件的前、后 blob 分别相同；`Lib.c` +45 原位，`fltmgr.spec` +1 仅偏移 +4 行及索引变化，正文和上下文全同。

**契约。** [Learn](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltparsefilename)、WDK 10.0.22621.0 `fltKernel.h:2871–2879` 与树头一致：`NTSTATUS FLTAPI`，最高 `APC_LEVEL`，三输出独立可省。按短名示例，`TestRe~1.txt` 仍返回完整末段。`Lib.c:23–66` 只读计数内 UTF-16：最后一个 `\` 后为末段（含流），首个 `:` 起为流，流前最后一点后为扩展。非空结果借用原缓冲区，寿命随输入，双长度均按字节，最大 65,534；空串、尾分隔符无末段，缺项置 `NULL/0/0`。尾点作无扩展，`/` 作普通码元，不解释 DOS 盘符。空输入指针、非零长度缺缓冲区、奇数长度或超容量返 `STATUS_INVALID_PARAMETER` 且不写输出，属本地约定。

**实编与边界。** 两路编译输入核同。MSVC 19.44.35230，x86/AMD64 × Native OFF/ON 完整 `Lib.c` 前后 `/WX` 通过，仅新增 `_FltParseFileName@16` / `FltParseFileName`，外部引用集不变。两架构 DBG/非 DBG `spec2def` 仅加项目序号 @180：`0x600` 86→87，`0x502` 83→84；旧名号及 167、179 空位保留。WDK 客户端对前像库仅缺本名，对后像库和 WDK 库均按名链通。

每架构桌面宿主绑定完整 TU 的 `/O2` 对象，重跑 175,008 次（23 明例、四字符长 0–7 全集、上界、空及错误描述符，遍历 8 种输出组合），另验等长无终止、计数外干扰、Unicode、流及上界末端分隔等 312 次，均通过。仅验纯字符串解析与离线 ABI；未全链驱动、实测内核或认定特殊拼写与特定 Windows 版本逐项一致。
