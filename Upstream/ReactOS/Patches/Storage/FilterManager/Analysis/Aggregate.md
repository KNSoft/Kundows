# Aggregate filter enumeration: WS03 SP1 and Windows 11

> **Historical scope.** The 060 patch (layer 25) added Basic enumeration but not Standard, so `fltmc filters` fell back to Full and listed only minifilters. [Layer 071](../README.md) adds Standard for enumeration and named minifilter queries, so `fltmc filters` can also list legacy filters.

**[060](../Development/Layers/025-060-AggregateBasicFilterQueries.diff) implements `FilterAggregateBasicInformation` for the pin's single frame.** A search now returns actual registered legacy drivers as well as registered minifilters. Legacy Basic requires only a counted driver name; inventing an altitude, instance count or frame ID for it would produce the wrong record. The evidence supports keeping Standard unavailable on the WS03 SP1 target. Consequently a direct Basic search can see a legacy peer that `fltmc filters` does not display.

## Caller-visible contract

The version boundary comes from the [indexed DDI][enumerate], [named DDI][get] and public [Basic][basic] / [Standard][standard] records. The ReactOS service targets `NTDDI_WS03SP1`; the Windows 11 build was inspected statically. No WS03 SP1 binary was sampled. Here `N` and `A` are UTF-16 **byte** lengths, excluding any terminator.

| Global information class | WS03 SP1 / result with 060 | Windows 11 x64 record |
|---|---|---|
| `FilterFullInformation` (0) | Supported; minifilters only. No change to the result. | Frame ID, live instance count, service name. `14 + N` bytes. |
| `FilterAggregateBasicInformation` (1) | Supported starting with WS03 SP1 (also XP SP2 with Filter Manager rollup); mixed registered list. 030 alone returned `STATUS_NOT_SUPPORTED` for this global query. | Mini: discriminator `1`, frame ID, instance count, service name and default altitude: `24 + N + A`. Legacy: discriminator `2`, final component of the **driver object name**, `12 + N`; no altitude. |
| `FilterAggregateStandardInformation` (2) | Vista and later. Keep `STATUS_INVALID_PARAMETER` for global and named queries; 045/050 deliver `0x80070057`. | Mini: `28 + N + A`. Legacy: `20 + N + A`; no mini frame/count. The class adds flags and the legacy altitude length/offset. A legacy driver can have no mapped altitude on the examined build; that is not grounds to return an empty altitude for every driver. |

These sizes describe **one** record. In particular the legacy name starts after the active **legacy arm**, not after `sizeof` the entire union. `NextEntryOffset=0`, byte offsets are relative to the beginning of the record, and the last string needs no trailing padding or NUL. The kernel name-based query is for an identified **minifilter**; `FilterCreate` does not open a legacy driver returned by aggregate enumeration. Named Basic on a mini already worked with 030.

First returns one record and a search handle; Next takes the same class/handle in the normal enumeration. A short DDI buffer returns `STATUS_BUFFER_TOO_SMALL` and the required bytes without a partial record. For a management request, 030 returns `STATUS_FLT_BUFFER_TOO_SMALL`; 045/050 translate this to `HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER)` (`8007007A`). Retry **First** after a failed First, or **Next on the existing handle** after a short Next. An empty/exhausted enumeration is `STATUS_NO_MORE_ENTRIES` / `80070103`. The [First][first] and [Next][next] contracts do not promise a stable inventory across calls. See [030's transport measurements](Management.md#r3-handoff-ordinary-manager-requests).

**CLI consequence.** [ReactOS `ListFilters` at the pin][cli] asks for **Standard first and Full on any failed First**. After success it prints that first record, continues Next in the successful class, and closes the handle. It never asks for Basic. On a mixed 060 fixture this CLI therefore shows the mini rows only. On a legacy-only fixture its Full fallback finds no rows, even though Basic First succeeds. `wmain`'s exit code 0 does not establish that anything was listed. The separate Windows user-mode study locates the same class choice in [`fltMC!ListFiltersCommand` (RVA `3330`)](UserMode.md); a successful Windows 11 Standard query avoids the fallback.

## Why a complete Basic list is possible

Read-only IDA decompilation and disassembly of `fltMgr.sys` and `ntoskrnl.exe`, Windows AMD64 fixed PE version **10.0.26100.9974**. [KernelReference.md](KernelReference.md) records the SHA-256s, PDB GUID/age. Positions below are hexadecimal RVAs.

| Recheck | Normal behavior |
|---|---|
| `nt!IoRegisterFsRegistrationChangeMountAware` `7278E0` (insertion `727A0B`–`727A30`); `nt!IoEnumerateRegisteredFiltersList` `7274A0` (`727504`–`72754A`) | The kernel has a registration-ordered inventory of driver objects. It returns actual count, and references the elements that fit even when the caller's array is short. |
| `fltMgr!FltpGetLoadedLegacyFiltersList` `590C0` (calls at `590FA`, `59189`); `FltpEnumerateAggregateFilterInformation` `58CD0` (`58DAF`, `58E33`, `58E65`, `5900A`) | FltMgr obtains that inventory, **visits it from its last element**, and recognizes its own driver object by identity. At that position it emits the corresponding frame's minis. Other drivers supply legacy records. The mini formatter call is at `58F67`, the legacy formatter call at `76D54`. The manager itself is not a display row. |
| `fltMgr!FltpGetLegacyFilterInformation` `4A82C` (`4A86B`–`4A887`, `4A8C2`–`4A8D9`, `4A92C`, `4A9B5`–`4A9D4`) | Uses the counted `DRIVER_OBJECT.DriverName`. With a directory separator only the final component is copied; otherwise the counted name itself is used. Short capacity reports the size. The Basic branch writes the legacy discriminator and name at offset 12 without requesting group or altitude data. |
| Same formatter (`4A8ED`, `4A950`–`4A9AF`); `FltpCalculateLegacyFilterAltitude` `4C898` (`4C8E2`, `4C912`, `4C943`, `4C9D3`–`4CA14`) | Only the Standard branch asks for a group-derived altitude. It can represent a missing mapping with a zero-length altitude. The public Standard documentation describes assignment by load-order group starting with Vista. |

The [pin's I/O manager][iolist] already supplies the necessary metadata:

* `IoRegisterFsRegistrationChange` appends an entry for the driver and its callback to the notification list; `IoUnregisterFsRegistrationChange` removes the matching entry. `IoEnumerateRegisteredFiltersList` walks **head to tail**, returning referenced `PDRIVER_OBJECT`s. The WS03 SP1 headers and kernel export the [public DDI][legacylist]. Its capacity is **bytes**; the returned total is **objects**. Do not confuse it with `FltEnumerateFilters`, whose capacity is pointer slots and whose results are minis.
* `DriverEntry` in `drivers/filters/fltmgr/Interface.c` sets `DriverData.DriverObject` and registers filesystem notifications before 010 enables filter registration. Thus a healthy 010/030 manager has exactly one identifiable frame position. No scanner, additional callback registration, kernel export, registry walk or filesystem-volume enumeration is needed to observe it. The documented high-to-low order is the order of the **global filter view**. Do not infer the device order or attachments of an individual volume from it. In particular, the remarks for `IoEnumerateRegisteredFiltersList` describe decreasing distance; the reason for reversing the array **here** is the observed aggregate consumer plus the pinned producer's insertion/traversal order, not a rule for every provider.
* The loader assigns the I/O manager-owned [driver object name][driverobj] before invoking `DriverInit` and frees the name when deleting the object ([`driver.c`][driverlife], `IopGetDriverNames`, `IopDeleteDriver`). Using only these referenced objects keeps the name alive while formatting. Do not use the name of a device, a guessed service from a filename, or an externally supplied pointer.

## Implementation boundary

The sealed 060 adds `Aggregate.c` and selects the indexed implementation in `AggregateIndex.inc` through `fltmgrint.h`; `Query.c` from the packaged 030 already contains the selector. The built tree includes this file directly. Each Basic request captures current legacy registrations through the public kernel DDI. Later registrations above the manager are returned first; the single frame expands to 030's descending-altitude mini list; earlier peers below follow. An empty mini frame consumes zero indices. A partial native array is **not** an aggregate success: its referenced prefix is released before resizing. Persistent growth during the bounded retries reports `STATUS_RETRY`, no row and no cursor movement. Stack storage covers small inventories; larger allocations use the kernel-reported count, checked against the byte-capacity limit.

The I/O list lock and `FilterListLock` are not nested. A mini has a rundown reference while its information is formatted; all temporary native object references and any pool array are released before return. Nothing is retained in an idle search other than 030's cursor. Full and named queries do not call the native legacy enumerator. If the ready manager is missing from the captured list, the patch returns `STATUS_INVALID_DEVICE_STATE`. Several manager entries would require a real multi-frame association: the patch returns `STATUS_NOT_SUPPORTED` rather than presenting frame zero multiple times.


## Verification and guest handoff

The [host runner](../Tests/Aggregate/README.md) exercises the pinned inventory and the actual `ListFilters` class choice (1,688 checks including the 376 management regressions on amd64). The [RC2 guest](RC2Guest.md) supplied the independent mixed Basic vs mini-only Full records and the retry across the peer-to-mini boundary. This result concerns membership, not per-volume stack order.

[enumerate]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltenumeratefilterinformation
[get]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltgetfilterinformation
[basic]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltuserstructures/ns-fltuserstructures-_filter_aggregate_basic_information
[standard]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltuserstructures/ns-fltuserstructures-_filter_aggregate_standard_information
[first]: https://learn.microsoft.com/en-us/windows/win32/api/fltuser/nf-fltuser-filterfindfirst
[next]: https://learn.microsoft.com/en-us/windows/win32/api/fltuser/nf-fltuser-filterfindnext
[cli]: https://github.com/reactos/reactos/blob/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6/base/applications/fltmc/fltmc.cpp#L264-L332
[iolist]: https://github.com/reactos/reactos/blob/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6/ntoskrnl/io/iomgr/volume.c#L821-L869
[legacylist]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/ntifs/nf-ntifs-ioenumerateregisteredfilterslist
[driverobj]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/ns-wdm-_driver_object
[driverlife]: https://github.com/reactos/reactos/blob/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6/ntoskrnl/io/iomgr/driver.c
