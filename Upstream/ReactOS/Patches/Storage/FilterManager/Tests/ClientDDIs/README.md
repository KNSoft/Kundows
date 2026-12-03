# 090：从实际编译的模块检查默认 DACL 和基线锁

> 下文的短清单与导出计数来自 `294b3788`。在合流检出上相同命令会选择普通十一层；测试按所需名字核验，不以原总数判分。

在**独立干净 checkout** 的根目录使用 x64 Native Tools 命令提示符，准备 Python、RosBE、CMake/Ninja、同架构 Windows SDK/WDK。路径不要有空格，`B` 使用新目录。以下命令选择本分支正常清单（005、045、默认端口安全描述符、基线锁）：

```bat
git submodule update --init -- Upstream/ReactOS/Source
Build\ReactOSSeries.cmd List amd64
Build\ReactOSSeries.cmd Apply amd64
Build\ReactOSSeries.cmd Apply amd64
set "F=%CD%\Upstream\ReactOS\Patches\Storage\FilterManager"
set "B=%CD%\OutDir\Flt090-%VSCMD_ARG_TGT_ARCH%"
call "%F%\Tests\UserMode\BuildModule.cmd" "%CD%\Upstream\ReactOS\Source" "%B%"
set "PATH=%VSINSTALLDIR%Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"
ninja -C "%B%" fltmgr libfltmgr
python -B "%F%\Tests\ClientDDIs\Run.py" "%B%" both
```

对 i386，在 x86 目标提示符下把三个 loader 命令的架构换成 `i386`，选择带 `km\x86\fltmgr.lib` 的 WDK。独审使用过 x64 kit `10.0.26100.0` 和 x86 kit `10.0.22621.0`。对已有的同版本只读 Ninja 构建，可给 `Run.py` 加 `--scratch` 指向一个**已存在**的私有目录。

* [Run.py](Run.py) 读取真实 `fltmgr.sys` 的 PE 导出，用 WDK 和本次构建的 import lib 分别链接同一个 [WS03 SP1 客户端](Client.c)。两次 IAT 都须按名包含五个基线锁和两个描述符函数。只执行用户态宿主程序，不加载测试 SYS。
* [Host.c](Host.c) 绑定实际 `Object.c`、`Misc.c` 和 pin 的锁慢路。它分别记录**普通临界区深度、guarded 深度、IRQL**。PASSIVE/APC × 有无外层普通区 × 有无外层 guarded 区 × 共享/排他共 16 组。持锁时普通深度增加一层，释放后恢复；guarded 深度与 IRQL 均不变。仅看 `KeAreApcsDisabled()` 的布尔值不能检出嵌套计数错误。
* 两个读者、排队的写者、后来的读者用实际线程检查排斥与唤醒；读者在临界段内取得自己的文件句柄，写者摘下并关闭原句柄后，读者仍能读回同一临时文件。这不测内核调度优先级或产品回调。
* [Win.c](Win.c) 用系统 API 检查 DACL、SID、掩码及 `AccessCheck` 的结果。CONNECT 和 ALL 分开测试，受限令牌均被拒；分配失败和部分 ACL 构造失败均须保留错误、输出 NULL、无遗留分配。未更改宿主服务或系统对象的 ACL。

本分支的 amd64 `both` 实跑通过：两套 import lib 各得到 7 个所需名字，16 组深度检查、竞争与文件引用期、两种 DACL 掩码及失败回滚均通过。实编 PE 保留 23 个原名/序号，新增 5 个。程序以首个失败终止；完整输出而非单一链接成功才是此项判据。另见[基线与 Ex 的 ABI 对照](../ExtendedDDIs/README.md)、[实际客体加载结果](../../Analysis/ClawSandboxGuest.md)及[原创夹具许可](LICENSE.txt)。
