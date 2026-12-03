# RC2 amd64：空盘安装与串行客体验收

**2026-12-02，FIRST、PAIR、LENGTH、AGG、UNLOAD 五项均 PASS，宿主判定均 exit 0；五项内无首差。** 候选树 `937d0e601c4136e61f02ea190272c0abb267e538`，补丁顺序 005/010/020/030/045/050/060。安装 ISO SHA-256 为 `47e19c5f4dba960a78b8ef16dc6df4b25669fb8bf097bac2bb5fbd8239e3bc71`；AGG/UNLOAD 数据盘为 `ace39a645b0e1ac9615e492cc5d42753143389b93169d6a802b05b8ec92bb14d`。四张盘均在安装前对过封版清单。

## 首次桌面

新建无网卡的 Gen 1 客体，1 vCPU、1 GiB 静态内存。英文 text-mode Setup 在唯一的 3072 MB RAW 空盘上建立 MBR/FAT32；移除安装盘，从 `C:\ReactOS` 完成图形设置并进入桌面。`SystemSetupInProgress=0`。FIRST 未启动管理器：`Type=2`、`Start=3`、`ImagePath=system32\drivers\fltmgr.sys`，SCM 为 `1 STOPPED`，Win32/service exit `1077/0`。

正常关机后，从实际系统盘只读取得的四个 PE 均为 AMD64；哈希及两个只读探针均与清单相符。第二阶段 `VERIFY.CMD` 在客体逐字节复核，exit 0。

| 首次安装文件（相对 `C:\ReactOS\system32`） | SHA-256 |
|---|---|
| `drivers\fltmgr.sys` | `a440907535349e0781100f83dae591af78653076e58053bafcb8f52467b5a435` |
| `fltlib.dll` | `9b79aabe9e69526df7a6b53ae1334c12b918411d716c182ccdaa12deeec576f1` |
| `ntoskrnl.exe`（匹配交付的 MP 内核） | `63ef74aa678a8dadbcc0a8d4ebe6f3fcfd7a03a9b1e3eb1981fff299de8e546b` |
| `fltmc.exe` | `36e56291f04c45286bcbd78444a3fe65bc28a414fd25be7d4ee65e5687a0dc45` |

## 宿主对客体原始日志的判定

| 项目 | 客体批处理 / 宿主判定 exit | 实际观测 |
|---|---|---|
| FIRST | `0 / 0` · `rc2check.py first` | 运行标识绑定安装器；系统盘身份与首次服务状态均匹配。 |
| PAIR | `0 / 0` · `CheckPair.py` | 两只 mini 的 Full 顺序为 `QAFLTB → QAFLTA`，均为 0 实例、frame 0。独立控制游标的第二行是 A；另一游标 Next 给 25 B 返回 `8007007A`、需 26 B，原句柄给 26 B 得到同一 A。再 Next 均为 `80070103`、两次 Close 均成功。停止 B、同名重载 B、再停两只，新搜索依次为 1、2、0 行。 |
| LENGTH | `0 / 0` · `rc2check.py lengths` | 双 mini 与空基线的两个进程均加载系统 `fltlib.dll`；255 字符不存在名返回 `801F0013`，256 字符返回 `80070057`，句柄均 invalid。双 mini focused exit 0；空基线 focused exit 2（无 mini 可作命名查询），长度两行均实际执行。 |
| AGG | `0 / 0` · `CheckAgg.py` | Full / AggregateBasic 行数：两 mini `2/2` → 加 peer `2/3` → 只停 peer `2/2` → 全清 `0/0`。混合时只有 Basic 首行是 `QAAGPEER`（legacy，空 altitude）；同句柄跨到 mini 的 Next 给 4 B 返回 `8007007A`、需 60 B，精确重试得 `QAAGHIGH`（`370101.612`），下一行 `QAAGLOW`（`370101.611`）。两只 mini 也都在 Full；`fltmc filters` 与 Full 一致。停止 peer、服务键和 SYS 仍在时，旧行已消失。 |
| UNLOAD | `0 / 0` · `CheckUnload.py` | 公共 `FilterUnload` 仅作用于 `QAUNMINI`。首次 `801F0010`（flags=0，call=1），SCM 仍 `RUNNING`，新进程的全局 Full 和按名 Full 均可查。第二次 flags=0、call=2，有注销返回见证；`sc interrogate` 为 `STOPPED`，Full 为空。同一服务和 SYS 重载后恢复可查；普通 SCM stop（flags=1，call=1）后再次为空，服务、文件已删除。两次 CLI 自身均 exit 0。 |

**覆盖边界。** AggregateStandard 枚举及命名查询返回 `80070057`，focused 的 `LIMIT` 不计成功。PAIR 随附的全量探针另为 **FAIL，exit 1，10 failures / 3 incomplete**；首差是 `FilterGetDosName` 对 `C:\` 返回 `80004001`。本次结论只覆盖表中串行路径；并行 STOP、Type/Start 交接和 callback claim 留待小修验证。

[封版清单](../Tests/RC2/rc2-media.json)保存整树、24 层输入、28 个实际源码 blob、系统文件与 QA 盘的身份；[复跑说明](../Tests/RC2/README.md)区分此历史安装与从新构建生成的参考值。
