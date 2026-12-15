# Filter Manager — ordinary eleven-layer series

> Historical snapshot: use Kundows `bcfeceb2b8d2def8737bce9ffb3c7e93756b2589` **without the overlay** for the eleven-layer commands below. See [development scope](README.md) for the current series.

Independent review closed the known lifecycle and registration-reader issues. Both the [matched AMD64 RC2-FIRST derivative](Analysis/RegistrationRundownGuest.md) and the [x64 Debug OEM installation on a blank disk](Analysis/OrdinaryOemGuest.md) passed their respective public checks. The OEM report retains the original QA wrapper exit 21. See [source and build identities](Analysis/OrdinaryEleven.md). The [standalone MIT Dispatcher](../../../../../Modules/FilterManager/Dispatcher/README.md) is not a kernel backend in this series. The original `Series.tsv` at S selects 17 preceding default patches plus these eleven:

| Layers in build order | Implementation and evidence |
|---|---|
| [005](005-InstallFltMgrDriver.patch) | [Install the demand-start FltMgr driver during Setup](Analysis/Installation.md). |
| [010](Development/Layers/019-010-FilterLifetime.diff) → [012](Development/Layers/020-012-RegistrationIrql.diff) → [020](Development/Layers/021-020-FilesystemServiceUnload.diff) | [Registration, start, retirement and service unload](Analysis/Lifecycle.md); [dedicated PASSIVE configuration reader](Analysis/RegistrationIrql.md). |
| [030](Development/Layers/022-030-RegisteredFilterQueries.diff) | [Referenced lookup, Full records, named bindings and per-open cursors](Analysis/Management.md). |
| [045](Development/Layers/023-045-FltLibManagementStatus.diff) → [050](Development/Layers/024-050-FltLibFilterQuery.diff) | [Load/unload status and synchronous control: Ratin Gao's unmerged PR #5100](Analysis/FltLibStatus.md); [public search and named query](Analysis/UserMode.md) are separate work. |
| [060](Development/Layers/025-060-AggregateBasicFilterQueries.diff) | [Global Aggregate Basic for minis and legacy peers](Analysis/Aggregate.md); Full remains mini-only. |
| [090 default port security](Development/Layers/026-090-DefaultPortSecurity.diff) → [090 public push locks](Development/Layers/027-090-PublicPushLocks.diff) | [Baseline contracts](Analysis/ClientDDIs.md), [client tests](Tests/ClientDDIs/README.md) and [WinBlue Ex ABI boundary](Analysis/ExtendedDDIs.md). |
| [100](Development/Layers/028-100-FltLibVolumeDosName.diff) | [R3 DOS name lookup](Analysis/VolumeDosName.md), [guest comparison](Analysis/VolumeDosNameGuest.md) and [repeatable probes](Tests/VolumeDosName/README.md). Build **after 050**. The only packaging change to 050 drops one trailing CMake context line for loader re-entry; its applied source is identical. |

See also the [Windows kernel reference](Analysis/KernelReference.md), [read-only cursor comparison](Analysis/Runtime.md), and the ClawSandbox [sample and signing check](Analysis/ClawSandbox.md), [actual RC1 and RC1+090 loader results](Analysis/ClawSandboxGuest.md) and [reproduction](Tests/ClawSandbox/README.md). Registered filters do not by themselves demonstrate attached volumes, instances or filtered I/O.

## Reproduce

From the root of a clean independent checkout, with the [build prerequisites](../../../../../Docs/Building.md):

```bat
git submodule update --init -- Upstream/ReactOS/Source
Build\ReactOSSeries.cmd List amd64
Build\ReactOSSeries.cmd Apply amd64
Build\ReactOSSeries.cmd Apply amd64
```

Run the [source-bound lifecycle, reader and client build tests](Tests/RegistrationIrql/README.md) in an MSVC/WDK prompt. The [guest workload and offline scorer](Tests/RegistrationIrql/Guest/README.md) distinguish packaged registration/reload from the independent IRQL and optional-unload witnesses. See also the [control-plane suites](Tests/RC2/README.md#source-and-host-tests), [090 host/ABI tests](Tests/ClientDDIs/README.md) and [100 provider comparison](Tests/VolumeDosName/README.md).

## Reproduce the historical RC2 receipt

Use a **separate** clean checkout detached at `d4a4a07cdc4318dd4a8301e824de51276739fe45`. Its issue README and [RC2 test instructions](Tests/RC2/README.md) cover verifying the applied checkout and building new media. The [seven patch hashes](Tests/RC2/seven-hashes.json), [source/media receipt](Tests/RC2/rc2-media.json) and `Tests/RC2/VerifySource.py` deliberately identify only those 17+7 layers, ReactOS tree `937d0e601c4136e61f02ea190272c0abb267e538` and 28 affected blobs. Do not refresh them to match a later tree.

On that historical amd64 installation, [FIRST, PAIR, LENGTH, AGG and UNLOAD](Analysis/RC2Guest.md) passed; the separate full probe returned 1 (10 failures / 3 incomplete). The [RC2+100 app-local DLL comparison](Analysis/VolumeDosNameGuest.md) gave 9/3, still exit 1. For the eleven-layer candidate use the [matched derivative report](Analysis/RegistrationRundownGuest.md) and the separate [OEM first-install record](Analysis/OrdinaryOemGuest.md).
