# 用自有 ClawSandbox 样品复核安装与首次加载

> **2026-12-31 更新：** 原版 ClawSandbox 已[退出本次验收](../../Analysis/ImplementationStrategy.md#验收可以复用到什么程度)，专项工作已停止。以下步骤仅供历史复核。

本工单对应[Windows 样品与签名记录](../../Analysis/ClawSandbox.md)和[RC1 客体首错](../../Analysis/ClawSandboxGuest.md)。需要使用者自己的外部源码及可丢弃的已安装 x64 测试客体。历史 RC1 的结果只与文中标识的系统和客户端字节对应；使用其他映像时单独记录结果。

1. **从干净的外部检出构建。** 在安装了 C++ 工具和 WDK 的 VS 开发命令提示符中，以新建的外部工作副本根目录为当前目录，使用指定提交的原方案：

   ```bat
   git checkout --detach 17a64e8cadac2ca925a1a1305977de0a69b218db
   msbuild Source\ClawSandbox.sln /t:Build /m:1 /p:Configuration=Release /p:Platform=x64 /p:SignMode=Off
   ```

   `SignMode=Off` 用于复现未签名样品。记录 `Source\OutDir\x64\Release` 中 CLI、GUI、DLL、SYS 及 `Driver` 子目录中配套 INF、CAT 的 SHA-256。将这六个文件一起复制到自己客体硬盘的新目录。不要用旧构建目录或发布包里的 SYS 替换。

2. **Windows 对照止于签名核验。** 在该目录运行 `ClawSandbox.exe status`、`sc.exe query ClawSandbox`。使用 SDK 的 `signtool verify /kp ClawSandbox.sys`，再用 `signtool verify /kp /c ClawSandbox.cat ClawSandbox.sys` 指定同包 CAT。验证未签名时保留工具输出和退出码，不进行安装或加载。

3. **ReactOS 仅操作自己的测试副本。** 先记录系统版本、已安装的 `fltmgr.sys` 和 `user32.dll` 哈希；确认原 CLI 报 `not installed` 且 SCM 没有同名服务。若按需配置的 `FltMgr` 已安装但停止，执行 `sc.exe start FltMgr` 并确认 `RUNNING`。在样品目录用原版 CLI 分阶段复核：

   ```bat
   ClawSandbox.exe install > install.txt 2>&1
   echo %errorlevel% > install.rc
   sc.exe qc ClawSandbox
   reg query HKLM\SYSTEM\CurrentControlSet\Services\ClawSandbox\Parameters\Instances /s
   ```

   确认安装成功、服务路径指向本次 SYS 后，再执行：

   ```bat
   ClawSandbox.exe start > start.txt 2>&1
   echo %errorlevel% > start.rc
   sc.exe query ClawSandbox
   ClawSandbox.exe status
   ```

4. **区分三种错误来源。** CLI 退出码、`fltmc` 打印的 HRESULT 和加载器 NTSTATUS 分开记录。要复核缺失导出，在独立的同配置调试副本上做相同安装，改用 `fltmc load ClawSandbox` 作首次加载，保存同次来宾调试输出。GUI 单独运行 `Launcher.exe status` 并等待进程退出，核对它自己的用户态加载器记录。只做静态检查时，可用 `dumpbin /imports` 查看客户端 PE、用 `/exports` 查看取自该客体的提供方 PE；静态列表不能确定运行时的首错顺序。

5. **按实际到达的阶段判定。** 映像绑定失败时，注册、卷实例及受过滤文件 I/O 均记为「未到达」。复现上述停止状态后，用 `ClawSandbox.exe uninstall` 清理本次服务，再以 `sc.exe query ClawSandbox` 和 CLI `status` 核实。服务删除成功不代表驱动的卸载回调执行过。
