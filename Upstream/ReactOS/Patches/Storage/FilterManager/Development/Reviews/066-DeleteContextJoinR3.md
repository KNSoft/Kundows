# DeleteContextJoinR3 独立准入

**通过。** 第 65 层 `SetupNoticeR3` 另审获准后，第 66 层可直接采用 `DeleteContextJoinR3.patch` 原字节。入线描述符用下列正式树号；交付 `layer-fields.json` 的树号只适用于未加声明的原交组合。准入限普通被动 2.00、已支持的四类非分页上下文按持有对象删除。

```text
正式第 66 层（64 → SetupNoticeR3 → DeleteContextJoinR3）
before_tree   2dc71eea5ce7003e6d80b32ddb0c19d6555733bc
after_tree    7d86d0b036730200c1471aea13d73f094cd9f913
inverse_tree  2dc71eea5ce7003e6d80b32ddb0c19d6555733bc
patch_sha256  47be986deea7b40a371703389e315a347ebbe77e44b9634b03b1ca31f1081ead

原交第 65 层（64 → DeleteContextJoinR3）
before_tree   81f87b5e2f77311fc599fa256f5b906974e15604
after_tree    231266ac9705261224a4c7a04b7f108d65c51a54
inverse_tree  81f87b5e2f77311fc599fa256f5b906974e15604
patch_sha256  47be986deea7b40a371703389e315a347ebbe77e44b9634b03b1ca31f1081ead
```

## 实放与重锚

- 清单逐项核同：`IntegratedSupportR3` 112/112（SHA256SUMS `a7b57340f648a5ea4fbe5c4435ae4cc69edcfc4a98743c1a56b83acc83ce779a`），`DeleteContextJoinR3` 12/12（`75851d06dd4ccc70882a06cb0b1f3e887faffb0eec1b33a7cde1e07b5bcb6734`），`DeleteContextR2` 11/11。新件 `evidence.json` SHA-256 `9640597c965a0b567853b5314ae59f14c8024ad37e62b2df9fa99c7b67d662ac`。
- 独立临时对象库，无真仓借库。取公开 ReactOS pin `4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6` 的完整树目录，必要 blob 按 Git 对象号核验；29,542 项完整索引保留未投影条目的模式和对象号，`write-tree --missing-ok` 核回 `4235676edbfe14f665fbb72c5ad712d55e123d9f`。按封包 Series 前 18 项逐树实放，再放 010 聚合至 64，命中封存树。
- Git 2.50.1.windows.1，六个 LF 实文件与索引用 `git apply --index --whitespace=error-all`，每步先 `--check`。正式线 **65、66、−66、−65、65、66、−66、−65**，原交线 **65、−65、65、−65**；两次再放均命中各自后像，均逆回 64。每步核树、实文件、`diff --check` 及正向 `--binary --full-index --no-renames` 全字节。两组前像之间、后像之间的差分均恰为 `SetupNoticeR3.patch`（`62d55e9943f334d4950d8832969fcdfab07a761eb1e020c6b493cf130d61a182`），仅 `dll/win32/setupapi/install.c` 声明 +6/−0。
- 旧件 `c8eff10dc571f92f5f7122190e6efc1259f441192c0a8655fcb29917d77134b2` 在两前像均仅报 `fltmgrint.h:391`。第 60 层已撤 `FltpSupportsDiskHandleContext`；仅在内存替换旧件第 408 行上下文为现存的 `FltpRetireHandleContexts` 声明，分别实放所得树及重生差分均等于新件结果。15,822 → 15,852 B，另仅 4 行 `index`、16 行 `@@` 起行变化。五路径模式均 `100644`，21 块按标称位置核对前后行，零偏移。206 条带符号增删行按文件、顺序及 LF 完全一致，7,498 B，SHA-256 `18ae523a0be458ed25e9dce2ff06c8dd765d8ce145d0e70e4f273d218e8ef0aa`。

| `drivers/filters/fltmgr/` | 块 | 增 / 删 |
|---|---:|---:|
| `DiskLifecycle.c` | 3 | 5 / 9 |
| `Filter.c` | 1 | 1 / 0 |
| `InstanceContext.c` | 13 | 166 / 21 |
| `fltmgr.spec` | 1 | 1 / 0 |
| `fltmgrint.h` | 3 | 2 / 1 |
| 合计 | 21 | 175 / 31 |

## 对象、锁与归还

以下行号取正式后像。`InstanceContext.c:1241–1309` 符合 [FltDeleteContext](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltdeletecontext)：`VOID FLTAPI`，IRQL ≤ APC_LEVEL，调用者已持非空引用。摘槽后 Get 不再命中此值，调用者的引用仍有效，须另行归还。重复删除、替换后迟删、按类先删均不再取得槽引用。

- **实例。** `Filter.c:308–350` 在非分页 filter 发布前初始化 `InstanceContextLock`。分配固定 filter；同型 Set 校验所属 filter，故同一对象在不同实例间也共用一把锁。Get、Set、按类删、按对象跟随 Owner、置 draining 与最终断链串行。锁内先核槽身份、清双向指针，锁外归还。draining 拒绝写与按类删，仍可凭有效实例读或凭持有对象删。`DiskLifecycle.c:123–139,513–540` 最后存储引用先退槽再还卷和 filter，覆盖 setup 谢绝、脱链后外持及 DISPATCH 最后一放。
- **卷。** `InstanceContext.c:1188–1237,1264–1277,1311–1342` 在 `FilterListLock` 下按本节点摘两条索引，共一份槽引用。`Volume == NULL` 不动私有退役链；锁外由原批次归还。手动摘实例不等于摘卷。
- **流。** `InstanceContext.c:630–710,1278–1289` 按 Owner 与 Payload 定位，再核 FsRtl 精确 entry，避免同一键重装后仅按 OwnerId 误摘新值。`FilterListLock` 排除管理方重装，查、摘各用 FCB FastMutex；两者之间 FsRtl 仍可先摘。它在释放互斥锁后回调，返回前 FCB 仍在（`filtrctx.c:455–541`、FastFAT `strucsup.c:2055`）。此时管理方只撤枚举及反向指针，原回调工作项唯一归还。
- **流句柄。** `InstanceContext.c:908–976,1290–1302` 依次取 `FilterListLock`、容器自旋锁。`RosTakeFatHandleEntry` 自链判定唯一赢家；最终 FO 删除也可先摘，摘至排队间已转交归还责任。管理方赢则锁外释放容器引用、链块和槽引用，否则留给预置工作项。对象删除不回查 FO，适用于 CLEANUP 后及地址复用。`filtrctx.c:119` 旧注释只提 detach；本层按对象删也参加该仲裁。
- **引用。** `InstanceContext.c:164–219,223–304` 分配自持 filter rundown，装槽另加一份，Get 或 KEEP 命中且有输出时增借；替换和按类删除将旧槽引用转交或锁外归还。非卷 `Used == 0` 时先初始化 Owner；`Work` 仅在零引用时复用这块存储。唯一减至零者在 APC 及以下直接销毁，DISPATCH 排工作项。`DestroyContext` 依次调用已登记 cleanup、释放池块、归还 filter。
- **退订。** `Unload.c:163–173`、`Filter.c:455–486`、`DiskLifecycle.c:169–233,320–350,626–678,1269–1308`：先关闭可见性、转移卷槽，置实例 draining 并撤成员；解生命周期锁后按槽 3、4 分别退流、流句柄。逐实例等 Base、CreateCalls 及适用的 SetCalls，回调 Start 返回后置 CreateStartDone。整批 Start 后才等 CreateOwners 及适用的 SetOwners 并 Complete；退卷在两阶段之间另等 DiskCreateOwners。随后还私有卷槽，再等对应父对象 rundown。注销待分配和延迟归还结清后才释放登记副本。

## Windows IDA MCP 对照

补充依据为已交的 `Contexts.md` 只读反编译与反汇编记录，核同 SHA-256 `748e002237d3e415554081eb63f7e19d89559f74618d204313dacecdd5bed595`。样本 `fltMgr.sys` AMD64 **10.0.26100.9974**，记录的 PE 与 IDB 输入 SHA-256 均为 `5afe3647c4903af4f5d49cad57ee89bb136ab8f44d10db81fa95f85600e85dd8`。以下为十六进制 RVA。

- `FltDeleteContext 4C30`：流路径 `5082/508E` 无关联即退，`509F` 摘节点，公共尾部 `4DB1/4DB6` 仅对实摘节点减一份关联引用。`FltCommitFinalizeComplete` 对同一指针先 Delete（`48C5D`）再 Release（`48C65`）。本树 `Taken` 分支及混合客户两次 Delete 后仍持一份引用与之吻合。未挂接值经 Delete 后禁止再 Set 是本树单用约束，本次样本未证实该限制。
- `FltGetContexts E140`：`E147/E14B` 取低 `003F`、六槽逐项查询；每个命中转交一份引用，无整表原子快照。样本还查询文件、事务，本树这两槽为空。`FltReleaseContexts 4280` 在 `429B→42A0` 至 `4308→430D` 逐项先还再清；本树 `Context.c:107–126` 先复制并清全表，再还四个受支持槽。归还责任和最终空表一致，重入时可见的清槽时序不同。Delete 本身不清调用者表槽；若单还须自行清槽再整表归还。

## 可达性与实测

`Context.c:29–126`、`InstanceContext.c:61–221`、`DiskLifecycle.c:87–102,585–614` 保留登记、选型、尺寸和启动门禁。普通 2.00、NULL 或仅 END 操作表、无名称回调；活动表及带上下文的 2.03 在分配 filter 前拒绝。内部 SET 分支仍仅空表或单一定长实例。默认 **OFF** 无已接通的卷源，仅单一定长实例、卷或流可分配；本次带生命周期回调的客户启动失败，未装值可删。四型表结构登记成功，OFF 分配和启动拒绝。

**ON** 需同树同开关的内核、私有头、导入库与 FltMgr。卷、实例、流、流句柄槽 0/1/3/4 可共存，每型一条，`NonPagedPool` 请求 1–65535 B；定长默认精确，允许较小请求时按登记量分配，变长按请求量。限已有本地 FastFAT 卷；流与流句柄按键操作需已发布实例、同卷普通打开及支持上下文的高级 FCB 头，排除卷打开、非缓冲打开和分页文件等；句柄还排除内部根及已 CLEANUP 的打开。生命周期回调关联的 FO 为空；模型显式构造带 FO 关联，不能据此推断活动 pre/post 可达。

- 正式后像独立提取 317 个 blob（6,207,320 B，路径摘要 `e2e3312c3e1704284325a6686337adddff87f27857c763b18be7398d34d20a89`），7 个生成头与交付相符。核同 5 份整文件、23 个同源切片（切片亦逐一命中 R2 摘要）、模型及原 `Client.c`、`Abi.c`。
- MSVC 19.52.37029，i386 / AMD64 × OFF / ON 各实编 `Context`、`Filter`、`InstanceContext`、`DiskLifecycle`、`Object`、`Unload`、`CreateOwner`、`filtrctx`、`file` 九单元，符号核同。`InstanceContext.obj` 独占 `_FltDeleteContext@4` / `FltDeleteContext` 及内部 `FltpRetireInstanceContext` 定义，后者由 `DiskLifecycle.obj` 引用。36 个原始 OBJ 摘要未跨目录复现，均内含绝对输出路径；AMD64 ON `InstanceContext` 仅换 `/Fo` 即改变摘要，68 个非空代码节逐字节相同。
- WDK 10.0.28000.0 `km/fltKernel.h:3956` 与同树 `fltkernel.h:1510` 原型一致。WS03 SP1 探针对两头、WDK 10.0.22621.0 与同树两库交叉链接，两架构共 8 组均仅从 `fltmgr.sys` 按名导入 18 项。双架构 dbg/retail DEF 摘要全部核同，`0x502` 90→91、`0x600` 93→94；只增本树 `FltDeleteContext @186`，删该行即复原，@167 仍空，@177/178 保留。
- 双架构分别复跑 OFF/ON 单型及混合桌面客户，映射和输出与收据相符。按实例/卷/流/流句柄，单型分配数与逐对象唯一 cleanup 数各为 OFF `1/1/1/0`、ON `12/9/14/14`；工作项 3/14，ON CLEANUP/CLOSE 为 7/7。覆盖双借、两种替换、APC 删除、清理重入删另一值、私有退役链、同键重装及延至注销等待的归还。混合 ON 实配 `37/21/1/65535` B，两轮批量借还、重复删除和退订等待后每型各清理 2 次，池、资源归零。普通头/卷前缀前后同长，i386 `40/64`、AMD64 `64/112` B。

结论限开发源码、离线编链与桌面顺序交错模型。执行体、设备、下层 I/O 和调度为模拟；未运行待验系统或驱动，未验证真实内核并发。
