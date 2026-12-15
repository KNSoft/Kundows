# Filter Manager — NT 5.2 development

**70 source layers.** `fltmgr.sys` and `fltlib.dll` target `NTDDI_WS03SP1`.
`DLL_EXPORT_VERSION=0x600` sets the export level, not the target OS.

**Layer 70 (source).** Both modes manage passive minifilters. Native **OFF** (default) publishes
no volumes. **ON** adds instances and four context types on eligible, already mounted FastFAT volumes.
Neither mode delivers minifilter I/O callbacks or supports two-way port messaging.

`fltmc load` → `FilterLoad` → FltMgr (`0x88004`) → `FltLoadFilter` → `ZwLoadDriver` → `DriverEntry`.
`FltRegisterFilter` publishes the filter in frame 0. Call `FltStartFiltering` once to allow volume offers.
Attachment must pass `InstanceSetup` if supplied. Start can succeed with **zero instances**.

On [Windows](Analysis/KernelReference.md), forwarded I/O runs pre-callbacks from higher to lower altitude
and post-callbacks in reverse. Here `FltRegisterFilter` rejects active operation tables (`STATUS_NOT_SUPPORTED`),
including PassThrough's CREATE entry. The manager forwards CREATE directly; its internal synchronous READ
and SET (Basic/EOF) paths have no minifilter subscribers.

`FltGetFileNameInformation`, `FltGetFileNameInformationUnsafe`, `FltGetDestinationFileNameInformation`,
`FltCreateFile`, `FltCreateFileEx`, `FltRequestOperationStatusCallback` (`@145`) and `FltSendMessage` return
`STATUS_NOT_IMPLEMENTED`. FltLib send/get/reply return `E_NOTIMPL`. `FltParseFileName` only splits supplied
UTF-16 text. No name objects are produced; `FltReleaseFileNameInformation` (`@23`) is a no-op.
The kernel lacks exports required by the original ClawSandbox, including `PsSetCreateProcessNotifyRoutineEx` and `ExAllocatePool2`.

**AutoBoost FIXME:** Ex push locks have no holder tracking or priority floor.
Acquire a nonpaged `ERESOURCE` in shared or exclusive mode at or below `APC_LEVEL`; release on the same thread.
`FltAllocatePoolAlignedWithTag` accepts only `PagedPool` and `PagedPoolCacheAligned` (≤ `APC_LEVEL`),
or `NonPagedPool` and `NonPagedPoolCacheAligned` (≤ `DISPATCH_LEVEL`). Free once with the same live instance and tag.
See [registration (2.00/2.03) and Windows comparisons](Analysis/DeliveryAcceptance.md).

## Build and check

- **Normal Git checkout:** check the series with `python -IB Build/IntegrateFilterManager.py verify`.
- **[External overlay](Development/STATUS.md):** run `inspect pin` from the package, `List` → `Apply` → `Apply`
  in the receiving checkout, then `inspect target` from the package.

Install the [MSVC prerequisites](../../../../../Docs/Building.md). Run the included wrapper in `cmd.exe` at the checkout root:

```bat
Configure.cmd x64 Debug --native-fat
Build.cmd x64 Debug -OEM=Kundows
MakeISO.cmd x64 Debug
```

`--native-fat` sets `FLTMGR_NATIVE_FAT_VOLUME=ON` on Configure only (x64 or Win32).
Omitting it selects the default **OFF**, even when reconfiguring a cached ON build.
Use the kernel, FastFAT, FltMgr, private headers and import libraries from the same tree and configuration.

Check the [OEM](../../../../../Docs/OEM.md) defaults: editable `\Kundows` at Setup and the desktop watermark.
**Layer 70, R4B (MSVC x64 Debug, Native ON).** The plain `/FASTDETECT` run completed GUI Setup and ended at the boot menu on restart.
A separate VM used the default `Kundows (Debug)` entry, reached the desktop and shut down cleanly.
Run [two-volume checks](Analysis/DeliveryAcceptance.md#layer-70--two-volume-checks) on a fresh guest copy with a FAT32 system volume and a FAT16 data volume.

Mount the volume first. Native ON scans only at FltMgr entry and on starts that allow automatic attachment.
It requires a local fixed, non-hotplug MBR/GPT partition (SCSI/ATA/SAS/SATA), a current VPB, a successful
root open and an unshared FastFAT stack. There is no continuous scan or first-CREATE guarantee.

To attach or start with instance callbacks, use ON and one default instance subkey with DWORD `Flags`
(`1` blocks automatic attachment, `2` blocks manual attachment). With OFF, NullFilter can register but
its QueryTeardown callback prevents Start. With ON, its original INF (`Flags=1`) permits only manual attachment.

## System `fltmc`

**Layer 70 usage.** For later packages, follow the [reviews for each added layer](Development/ReviewIndex.md).
When switching packages, use the new build's `fltmc.exe` with its matching `fltlib.dll` and `fltmgr.sys`.

Start FltMgr on demand with `sc.exe start FltMgr` if stopped. For load, unload, attach and detach,
the CLI tries to enable an existing `SeLoadDriverPrivilege`. Even TRUE with `ERROR_NOT_ALL_ASSIGNED` stops the request.
FltLib waits for completion without adjusting privileges. FltMgr checks the caller independently.

1. Load an installed filter by short name: `fltmc load Service`. Check `fltmc filters` (the default view).
2. Run `fltmc volumes` and `fltmc instances [-f Filter | -v Volume]` to check for automatic attachment.
3. Where permitted, use `fltmc attach Filter Volume [-i Instance] [-a Altitude]` on a published volume.
   At layer 70, FltMgr uses the configured default name for `-a` without `-i`. Save the returned name.
   If name validation or output fails after attachment, list instances; **do not retry**.
4. Pass that name to `fltmc detach Filter Volume [Instance]` (quote names with spaces).
   Omitting it selects the highest match. QueryTeardown must allow the detach.
5. `fltmc unload Service` → `FilterUnload` → `FltUnloadFilter` → `IopUnloadDemandFsDriver`.
   Check `fltmc filters` and query by name with `FilterCreate` (`0x801F0013` if absent).

Optional unload requires a demand-start file system driver without devices or `AddDevice`. Its callback
must accept and call `FltUnregisterFilter`, which waits for references but does not unload the image.

- **Lists.** `0x80070103` on the final FindFirst prints an empty-list message; on FindNext it ends the list
  silently. A missing filter or volume in an instance query is an error.
- **Output.** To avoid CRT truncation, the CLI uses `WriteConsoleW` when it can query the console mode
  and BOM-less UTF-8 with CRLF for files and byte pipes. A write-only console (`>CON`) can garble text even on exit 0.
- **Exit codes.** **0** success, help or empty list; **1** operation or output error (including invalid UTF-16
  or a short write); **2** syntax error.

## Reproduce

See the [maintenance notes](Development/STATUS.md) and [review index](Development/ReviewIndex.md).
Use separate checkouts for [RC2](README-S.md#reproduce-the-historical-rc2-receipt) and the [eleven-layer series](README-S.md#reproduce).

For a reviewed checkout option (if supplied), start from layer 70 and select **one**. Never stack options.
The default build ignores `Development/Options/`; `Overlay` omits that directory.
This example covers passive registration with `FLT_REGISTRATION` 2.00, 2.02 or 2.03.
For other options, replace `RegistrationCompat/layer.json` below with `Setup/layer.json` (SetupAPI `AddService` cleanup)
or `InstanceFirstOrder/layer.json` (preserve the byte count on `FilterInstanceFindFirst` open/bind failure for valid filter names).
`InstanceSdkStrict/layer.json` is a standalone, header-only option: for Win8+ targets it adds `SupportedFeatures`
to both instance aggregate variants and selects `FLT_REGISTRATION` 2.03.
The layer 70 runtime still rejects `InstanceAggregateStandardInformation` queries and 2.02 registrations.
From the checkout root, create and verify a separate package (`../Opt` must not exist):

```bat
python -IB Build/IntegrateFilterManager.py pack ../Opt Upstream/ReactOS/Patches/Storage/FilterManager/Development/Options/RegistrationCompat/layer.json
python -IB ../Opt/Overlay/Build/IntegrateFilterManager.py --repo . verify
```

[Use the new overlay](Development/STATUS.md) only on a fresh S checkout with ReactOS at the pin.

## Source identity

ReactOS tree **`a625574ba4f6af25b437f12b0eedde3b9d7286fa`**.
Kundows S `bcfeceb2b8d2def8737bce9ffb3c7e93756b2589`, ReactOS pin `4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6`.
For i386/amd64 the [single Series](../../Series.tsv) selects 18 rows through 005 and
[one aggregate from 010](010-NativeDevelopment.patch). Never apply the archived diffs separately.
The [source ledger](Development/layers.json) records layer order, hashes and tree boundaries.

| Input | SHA-256 |
| --- | --- |
| Series | `c251607c93de00606a1771d4957b011525743f4302c40de21fa28b59bb5182ba` |
| Aggregate | `485dcb9125be20b59237247762ace5b4e5c878a71d8e0b4cc1c0efb726562310` |
| Layer lock | `a1accda054f7617023a0840bbf45a7c2d36abc34e77cb453c74a49572b809b64` |

[Scope, attribution, verification and updates](Development/STATUS.md) ·
[Kundows MIT](Development/licenses/Kundows-MIT.txt) · [ReactOS COPYING](Development/licenses/ReactOS-COPYING).
Original notices apply, including Ged Murphy and Copyright 2023 Ratin Gao
([unmerged PR #5100](https://github.com/reactos/reactos/pull/5100), GPL-2.0-or-later).
