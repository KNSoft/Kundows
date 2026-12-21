# 第 73 层：fltmc filters 诊断独立静审

- `FltmcFilterErrors.patch` SHA-256：`c271ea7c78b9009c15a86a0a0e70654651595665108e8cad32959ceb3ca7b0c7`
- 前树：`9db3ff9a9d61e1e9bc623805fd5bd31c485d1976`
- 后树：`d7edad5bf2ca3978d95028102574256fc1ea5306`

静审通过，可进入编链验证。从 stage 0 在内存逐层复算，两树吻合；39 个补丁块所得 19 份后像与清单一致。范围仅限 `fltmc.cpp`、`resource.h` 和 17 份语言资源。Kundows contributors 于 2026-12-21 修改，沿用 ReactOS GPL（见 COPYING），保留 Ged Murphy、原译者署名及各文件许可。

对照 Windows 静态观察，最终 First/Next 的 `0x80070002` 仅报 ID 33（`0x40002737`，无参），返回 1。其他失败先报 ID 21（`0xC0002724`，`%X`），再按完整 HRESULT 查系统消息；若失败，立即取 GetLastError，按 HRESULT、查找错误码顺序向 ID 34（`0xC0002725`）传两个 `UINT`（各 `0x%08X`），返回 1。`0x80070103` 均成功，仅最终 First 提示空列表。

17 语新增模板最长 82 个 UTF-16 码元，低于 512。旧 ID 21 在 bg、cs、de、fr、it、sq、sv、uk 仍为英文。观察记录未提供 Windows 消息原文。其他视图沿用原错误处理，未见声明、重载或链接冲突。
