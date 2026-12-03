# 普通十一层：源码绑定测试

这组测试运行在 Windows 用户进程中。`Lifecycle/Host.c`、`Final.c`、`Audit.c` 绑定实际 FltMgr、内核、SCM 和公开封装函数；本目录的 [Host.c](Host.c) 与 [WinSync.c](WinSync.c) 单独执行真实 `RegistrationConfig.inc`，用宿主线程实现队列与事件边界。[判定与适用源码](../../Analysis/OrdinaryEleven.md)

在**独立干净 checkout** 的根运行，路径不含空格。需要 MSVC x64 Native Tools、Windows SDK/WDK 22621、VS CMake/Ninja、RosBE 及 Python 3。每步须成功，构建目录须是新的：

```bat
set "A=amd64"
set "T=%CD%\Upstream\ReactOS\Patches\Storage\FilterManager\Tests"
set "S=%CD%\Upstream\ReactOS\Source"
set "B=%CD%\OutDir\Registration-%A%"
git submodule update --init -- Upstream/ReactOS/Source
Build\ReactOSSeries.cmd List %A%
Build\ReactOSSeries.cmd Apply %A%
Build\ReactOSSeries.cmd Apply %A%
call "%T%\UserMode\BuildModule.cmd" "%S%" "%B%"
set "PATH=%VSINSTALLDIR%Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%VSINSTALLDIR%Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"
cmake --build "%B%" --target fltmgr libfltmgr
call "%T%\Lifecycle\Run.cmd" --source "%S%"
python -B "%T%\RegistrationIrql\Run.py" "%S%" "%B%"
python -B "%T%\RegistrationIrql\Mini.py" "%S%" "%B%"
```

对 i386，使用 x86 Native Tools，把首行换为 `set "A=i386"`。只需宿主测试时不需要构建整套内核、安装驱动或制作镜像。最后一个命令只将两只 END-only WDK mini 链到该次生成的 FltMgr import lib；二进制身份不能跨配置套用。

- **55/55、47/47、11/11**：第一组覆盖注册、开始、查询与退役；第二组核 SCM 控制、资格与已提交退出策略；第三组核确切事件、掩码、清理和引用所有者。三组的 PASSIVE 注册只需模拟 reader 的创建/回收，不把它们算作 reader 专项。
- **专用 reader**：[Run.py](Run.py) 对 [六个绑定源文件](BoundSources.tsv) 查 SHA，确认 Ninja 目标与生成依赖。逐项断言 PASSIVE 原地读、APC/guarded PASSIVE 的真实会合、原线程发布、冲突与失败回滚；跟随的加载者在有限慢读取后获得 loader 资源。两只测试服务的输入/返回 IRQL 为 `0/0`、`1/1`，精确高度分别 `0123456.8110`、`0123456.8120`；7 次入队/7 次等回，创建、等待线程退出、关闭句柄均为 2。测试的外层进程超时只防宿主挂死。

这些断言不观察客体调度器、真实注册表延迟或镜像最终解除映射。另见[差分客体与独立 IRQL 见证](Guest/README.md)及 [OEM 空盘首装与正常查询](Oem/README.md)。
