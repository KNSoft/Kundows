# Ex 锁契约的只读 ABI 对照

[Pairs.c](Pairs.c) 只用公开 WDK 头文件，没有 `DriverEntry`。[KitMatrix.py](KitMatrix.py) 在临时目录编译、链接并读取导入表；不执行生成的 native PE。目标是验证[头文件重定向、参数与名字](../../Analysis/ExtendedDDIs.md)，不是检验调度器。

在有 `cl`、`link`、`dumpbin` 和匹配 WDK 头文件的 x64 或 x86 Native Tools 命令提示符中运行。需要同一 Windows Kits 根目录下 `win8/km`、`winv6.3/km` 对应架构的 `fltMgr.lib`。从 Kundows 根目录：

```bat
set "T=Upstream\ReactOS\Patches\Storage\FilterManager\Tests"
python -B "%T%\ExtendedDDIs\KitMatrix.py"
```

如已按[客户端测试](../ClientDDIs/README.md)构建本分支模块，可在上条命令末尾加 `--legacy-module "%B%\drivers\filters\fltmgr"`。这样还会读取真实 SYS 和 import lib：五个旧名字在 64–68，三个 Ex 名不存在。显式 Ex 对 `winv6.3` 链接成功，对 `win8` 及本分支的库须在对应的三个名字上报未解析；仅凭编译器非零退出不算通过。WS03 SP1 / Win8 客户端仍按旧名链接，WinBlue 的默认宏生成 Ex 名；x86 另核对 `_Name@4` 与 `_NameEx@8` 的调用规约。
