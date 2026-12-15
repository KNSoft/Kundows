# FltmcResultJoinR3 — 第 68 层独审

**限开发源码通过。** 已审第 67 层后可直接接入 `FltmcResultJoinR3.patch` 原件。装卸及两种挂接按 HRESULT 符号判错，分离仍仅零成功。

```text
before_tree   1a3276d2805d7e495bf7fbd17b7acac8945aa91d
after_tree    874e481fb2de8b34fcc01915b8a539803fbc37ee
inverse_tree  1a3276d2805d7e495bf7fbd17b7acac8945aa91d
repeat_tree   874e481fb2de8b34fcc01915b8a539803fbc37ee
patch_sha256  8658e84ea59a7280e08834b16f4a9a6a76039fa4ab9f5f2889d8f8c1ab7e1a4a
before_blob   3676382f8396e2af873113a1d84a5ceb8bca5a98
after_blob    ec46304960093d64c1f9cff4ea83c6c321cb069d
```

**实放。** 核同 IntegratedToolingR3 清单 127/127、本件 2/2。从固定 ReactOS 对象按 Series 前 18 项及 010 聚合恢复 65，接 DeleteContextJoinR3、FltmcUnicodeR2 至上述 67。私有完整索引及 LF 小投影对 68 用 `git apply --index --whitespace=error-all`，正放、`-R`、再放均先 `--check`；零偏移，实文件与树一致，`diff-tree --check` 通过，full-index 重生与原件 1,308 字节完全相同。

**归属与重锚。** 仅 `base/applications/fltmc/fltmc.cpp`（100644，+3/−3），保留 ReactOS GPL 声明及 Copyright 2016 Ged Murphy。正文来自 `FltmcResultR3.patch`（SHA-256 `122a8d01c956bfa8517b3b6322b3945dbcee1052d051971e94966d9c99c2cab9`）。旧件直贴 67 首差在挂接块 `:572`；新件仅重锚索引、块起行及挂接尾部上下文。旧 `123/139/575` 与新 `245/261/699` 均将 `hr != S_OK` 换为 `FAILED(hr)`，六条带符号增删行含 LF 逐字节相同。

**Windows 对照。** 据 WindowsStatusR3 的 `Commands.md`，`fltMC.exe` 10.0.26100.9549 在 API 已调用、返回名及输出正常时，按 HRESULT **零／正／负** 排列，装卸和两种挂接退出 **0/0/1**，分离 **0/1/1**；本层一致（分离见 `:856`）。四命令语法错 Windows 退 1，消息选择值 2 不是退出码；本树仍退 2、零变更调用。挂接另收位置式实例名，开关整串忽略大小写，校验高度和名称。样本不查空串及显示结果，本树更严格。

**组合实测。** MSVC 19.52.37029 从 68 后像编入桌面替身，预检仅导入 Kernel32。Win32、x64 各 **143 + 44 = 187/187 组，534 次**（管道 180、文件 174、模拟宽控制台 179、只读文件 1）。原 143 组收据与 Unicode 封件一致；独立 CliCasesR3 核双流、退出和调用脚本，先前 22 个红例全部转绿，两架构收据相同。`1`、`0x7FFFFFFF` 均被分离拒绝，`0x80000000` 五路径均失败。

**颖异点：生效早于显示。** 两种挂接均只发一次、给足 512 字节。非负即在 `:701` 标记成功，随后才验名；未写、空串或满 256 WCHAR 未终止均明确提示挂接已成功、返回名无效，报 `0x8007000D` 退 1。正值配有效名或未写名，第 2 写模拟断管或宽控制台失败的 8 组均只留下开头 CRLF，stderr 报 `Attachment succeeded, but output failed. Do not retry.` 及 `0x8007006D`，退 1；负值对照 4 组无成功误报。

**支持边界。** 正值和故障为注入；仅证 CLI 判定与可查模式的模拟控制台、同步文件及字节管道输出。仅写控制台仍可能乱码而返回成功。未验证真实权限、系统管理操作或客体显示。
