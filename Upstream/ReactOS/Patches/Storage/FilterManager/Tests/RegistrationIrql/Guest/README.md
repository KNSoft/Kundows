# AMD64 差分客体：复核包内流程与独立 IRQL 见证

[最终报告](../../../Analysis/RegistrationRundownGuest.md)列出当次证据。[EXPECT.TXT](EXPECT.TXT)标识 RC2-FIRST 衍生盘的八个系统文件（7 项冷置 + FIRST HAL）；它不是 OEM ISO 清单。报告中的文件身份不要求在另一编译环境重现时间戳或 PDB 字节。

**从源码编译。** 先按[宿主步骤](../README.md)建匹配的 amd64 FltMgr/import lib，并用 [Mini.py](../Mini.py) 编出 `RegPassive.sys`、`RegApc.sys`。在同一 x64/WDK 22621 提示符下运行：

```bat
call "%T%\RegistrationIrql\Guest\Build.cmd" "%B%" "%B%\guest-probes"
```

这一步只编链三个普通用户态探针及 `QaRundP.sys`、`QaRundA.sys`。[RundMini.c](RundMini.c) 在自己的 `DriverEntry` 中取样，等 IRQL 恢复后才读高度及保存记录。它是独立的 QA 客户，不属于系统后端，也不是包内 `IrqlMini.c` 的串口输出。

**同类机器复跑所需条件。** 由客体负责人在属于本次实验的已安装、无同名服务的 AMD64 ReactOS 副本准备匹配的 MP、SCM、FltMgr、系统 FltLib/FltMC、两只包内 mini 和 HAL。对照冷置清单与实际加载路径后，将三个 EXE、命令文件、`EXPECT.TXT` 放在客体 `C:\REGIRQL`；两只包内 mini 及独立见证 SYS 放在对应测试服务的 `system32\drivers` 位置。新的构建应以新身份另记，不能用原表宣称相同字节。按当次 `tasklist` 设置 `RIGSCMPID` 为 `services.exe` 的 PID，探针会验证映射路径和 PE 头。仅在该副本执行以下原始工作负载：

| 顺序 | 记录与判断 |
|---|---|
| [SETUP](SETUP.CMD)、[RUN](RUN.CMD)、[RELOAD](RELOAD.CMD) | 系统 FltLib 的公开枚举需逐行比对名称、精确高度、返回顺序、实例数和 frame；同一服务停止后按名缺席，重载后重新可见。三段检查独立 `.rc`。 |
| [WITNESS](WITNESS.CMD) | 两个独立 QA mini 保存其注册前后 IRQL 与 mandatory 注销记录。归档运行完成 `IRQL WITNESS OK` 后，直接可选卸载未启用加载权限，`80070522`、`.rc=48`；保留该结果。 |
| [OPTIONAL](OPTIONAL.CMD) | 此脚本以该次权限结果及仍可查询的同一次加载为前提；通过系统 FltMC 观察 `801F0010` 后仍运行、按名可查，再允许可选卸载，注销返回且 STOPPED。缺少前提时不得按该记录判分。 |

**离线复核。** [Check.py](Check.py) 读取同一次回收的工作负载目录、冷置/回收 JSON 与部署 `staging.json`；工作负载目录还须保留当时用于确定 SCM PID 的 `tasklist` 输出 `tasks.txt`。在宿主上运行：

```bat
python -B "%T%\RegistrationIrql\Guest\Check.py" "%LOGS%" "%COLD%" "%PULL%" "%STAGING%"
```

判定器核对八件配套和公开结果，区分原包脚本、独立 QA mini 与 CLI 路径。第一次直接调用的权限失败不算 veto；FltMC 返回进程码 0 也不单独算成功。这里只描述该种已安装差分测试；普通 OEM 从空盘安装另设收据。
