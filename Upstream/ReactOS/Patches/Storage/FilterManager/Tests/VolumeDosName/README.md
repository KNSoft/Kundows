# 复跑 FilterGetDosName：公开入口、源码夹具与客体差分

[Probe.c](Probe.c) 唯一的 FltLib 导入是 `FilterGetDosName`。它独立查询系统根、NT 设备名和卷 GUID，再核对返回值、UTF-16 终止符以及输出数组的边界；盘符由系统决定。探针退出 `0` 表示所有已运行的项通过，`1` 表示不符，`2` 表示无法确认测试环境或加载了错误的 DLL。

## 在 Windows 构建并比较两个提供者

使用本提交的独立干净 checkout，路径不含空格。在 x64 Native Tools 命令提示符中从仓库根目录开始；需安装 Windows SDK、RosBE、VS 的 CMake/Ninja 和 Python。`B` 选择新目录。以下每一步都应退出 `0`：

```bat
set "A=amd64"
set "M=%CD%\Upstream\ReactOS\Patches\Storage\FilterManager"
set "T=%M%\Tests\VolumeDosName"
set "S=%CD%\Upstream\ReactOS\Source"
set "B=%CD%\OutDir\VolumeDosName-%A%"
git submodule update --init -- Upstream/ReactOS/Source
Build\ReactOSSeries.cmd List %A%
Build\ReactOSSeries.cmd Apply %A%
Build\ReactOSSeries.cmd Apply %A%
call "%M%\Tests\UserMode\BuildModule.cmd" "%S%" "%B%\build"
call "%T%\Build.cmd" "%S%" "%B%\test"
python -B "%T%\Compare.py" --scan "%B%\test\VDN.exe" "%B%\build\dll\win32\fltlib\fltlib.dll" "%B%\compare"
```

在 x86 Native Tools 命令提示符中使用 `A=i386` 及独立构建目录即可复跑另一 ABI。[BuildModule.cmd](../UserMode/BuildModule.cmd) 编译实际 `fltlib`；[Build.cmd](Build.cmd) 编译探针并执行绑定该源树 `volume.c` 的 [Fixture.c](Fixture.c)，应输出 `PASS VolumeDosName fixture ... cases=10`。[Compare.py](Compare.py) 在两个新目录中运行同一 EXE，分别核实系统和应用目录 DLL 的 `loaded=` 路径；退出码、逐项结果和汇总均须通过。

默认 15 项覆盖根、GUID、NT 设备、短缓冲、精确容量和查证不存在的名字。`--scan` 只枚举已有卷；采到无挂载路径或仅目录挂载的卷时才增加相应项。`OPTIONAL` 表示未采到，不算通过，也无需更改盘符或挂载点。[宿主观测和夹具覆盖](../../Analysis/VolumeDosName.md)

## 在自己的 ReactOS 客体复跑专用探针

将匹配架构的同一 `VDN.exe` 分别放进两个新目录 `BASE`、`NEXT`。仅 `NEXT` 同时放入刚构建的 `fltlib.dll`。在可丢弃的已安装客体中清空 `VDN_SCAN`；在 `BASE` 设 `VDN_DLL=system`，在 `NEXT` 设 `VDN_DLL=local`，分别执行 `VDN.exe`，保留 stdout 和退出码。这 15 项不需要 RC2 介质、管理器控制命令或安装 minifilter。核对 `loaded=` 和 `DISK` 身份，再比较各行；此处不预设系统 DLL 一定是旧 stub。

## 复核历史 RC2 全量差分（可选，amd64）

要复现[记录的 10/3 → 9/3](../../Analysis/VolumeDosNameGuest.md)，另需匹配的 RC2 FIRST 独立子盘和稳定的双 mini 拓扑。使用封版 RC2 的系统 DLL、全量探针及 **RC2+100** 候选 DLL；身份见客体记录。可在独立 checkout 从 RC2 快照 `d4a4a07cdc4318dd4a8301e824de51276739fe45` 的默认 amd64 清单开始，**先应用其中的 050，再应用 100**，构建候选。全量探针源码在该快照的 `Tests/UserMode/FltUserProbe.c`（相对于本专题目录）。专题短序列的 DLL 用于上面的专用测试，两种基线的全量结果不可互换。

用自己的 `mkisofs`、封版 `PROBE.EXE` 与系统 `fltlib.dll` 准备下面各变量。`CANDIDATE` 为 RC2+100 DLL 路径，`REF` 为封版两文件所在目录，`MKISOFS` 为可执行文件路径，`PULL` 为回收的日志目录。

```bat
python -B "%T%\Pack.py" "%B%\test\VDN.exe" "%CANDIDATE%" "%REF%\PROBE.EXE" "%REF%\fltlib.dll" "%MKISOFS%" "%B%\rc2-cd"
```

[Pack.py](Pack.py) 核对封版参考哈希并在新目录生成只读光盘映像与 `manifest.json`。在子客体中从光盘执行 `RUN.CMD DIFF`（[采集脚本](RunGuest.cmd)）：脚本检查 FIRST 身份、两对相同的 EXE 及基线 DLL，保留原系统文件，只向客体已有的 `FLTQA` 写新的 `vdn-*` 记录。回收该组记录后在宿主运行：

```bat
python -B "%T%\Judge.py" "%B%\rc2-cd\manifest.json" "%PULL%"
```

[Judge.py](Judge.py) 核对身份、加载路径、专用探针前后相同的 FltMgr 状态、15 项差分及两个全量进程的退出码。全量只允许系统根的 DOS 名这一项转绿，其余调用逐行不变。`failures` 少一、`incomplete` 不变，仍不是全量通过。[测试源码许可](LICENSE.txt)
