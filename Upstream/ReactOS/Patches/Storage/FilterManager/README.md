# Filter Manager — NT 5.2 development

**115 source layers.** `fltmgr.sys` and `fltlib.dll` target `NTDDI_WS03SP1`.
`DLL_EXPORT_VERSION=0x600` sets the export level, not the target OS.

**Layer 71 — `fltmc filters` (default).** `fltmgr.sys` and `fltmc.exe` **must come from the same build**.
Layer 70 tests and ISOs do not cover later layers. See the [layer reviews](Development/ReviewIndex.md).

- The CLI first requests `FilterAggregateStandardInformation` (class 2): 28-byte minifilter headers
  and 20-byte legacy headers. By-name queries support only minifilters. Scope: a single frame and valid, supported data.
- Any negative HRESULT from class 2 `FilterFindFirst` triggers a retry with `FilterFullInformation`.
  The CLI never grows its 1024-byte buffer. If the buffer is too small for `FilterFindNext`, API callers
  can retry with a larger buffer on the same handle.
- At layer 71, legacy altitudes are empty.
- **Layer 72.** FltMgr derives legacy altitudes from the driver's service `Group` only in permitted
  `PASSIVE_LEVEL` query contexts. Missing, unrecognized or unreadable groups yield an empty altitude.
- **Layer 73.** Only `fltmc filters` diagnostics change: a final `0x80070002` from First or Next
  reports that FltMgr is not loaded. For other failures the CLI requests the system message for
  the full HRESULT; if that fails, it prints the HRESULT and the lookup error.
- **Layer 74.** `FltGetFilterFromName` and `FltGetVolumeInstanceFromName` compare names at or below
  `APC_LEVEL` using a resident uppercase map built at `PASSIVE_LEVEL`. Both reject odd `Length` or
  `MaximumLength`, `Length > MaximumLength` and a missing buffer with nonzero capacity.
- **Layer 75.** FltMgr still targets `NTDDI_WS03SP1`. Client headers select `FLT_REGISTRATION`
  2.00 for WS03 SP1, 2.02 for Vista through Windows 7 and 2.03 for Windows 8+. `FltRegisterFilter`
  accepts only passive registrations of the exact size with flags 0 or 1. Through layer 85,
  2.02/2.03 required a NULL operation table. For both versions, the three name callbacks and
  version-specific tail slots must be NULL. For these two versions (not 2.00), Native FAT OFF requires
  a NULL context table; ON allows multiple sizes (layer 107) for volume, instance, stream and stream handle.
- **Layer 76.** On open or bind failure, FltLib's `FilterInstanceFindFirst` (classes 0–2) preserves
  the caller's byte count for valid filter names and zeroes it for names containing a backslash.
  The manager's error still takes precedence. Native Windows API tests on x86 and x64 covered only
  the same missing filter name (`0x801F0013`, count unchanged in all three classes).
- **Layer 77.** For Windows 8+ targets, SDK headers add `SupportedFeatures` to both arms of
  `INSTANCE_AGGREGATE_STANDARD_INFORMATION` at byte offsets +36 (minifilter) and +24 (legacy).
  This is a header-only change. Runtime instance queries still support only classes 0–2,
  not `InstanceAggregateStandardInformation`.
- **Layer 78.** `FltGetFileSystemType` (Vista+ headers, `@189` at `0x600+`) reads the cached type
  at or below `DISPATCH_LEVEL`, even while draining. Hold an instance or volume reference throughout.
  Use resident output at high IRQL. Success does not imply the volume is still mounted.
- **Layer 79.** On MSVC x86/x64, `FltGetRoutineAddress` (project `@190`) looks up FltMgr exports
  at or below `APC_LEVEL`. It compares NUL-terminated narrow names case-sensitively and returns
  `NULL` on a miss. Both the routine itself and exported stubs can match.
- **Layer 80.** `FltGetIrpName` (`@144`) adds eight diagnostic names (`0xEA–0xEB`, `0xF4–0xF9`).
  Codes `0x1C–0xE9` return `<Invalid IRP Code>`. The ANSI strings are borrowed and read-only.
  The new names do not enable operation registration or dispatch.
- **Layer 81.** `FltParseFileName` (`@180`, at or below `APC_LEVEL`) keeps `Extension.Buffer` just
  past a trailing dot in the final component: at the first stream colon or the counted end.
  Both lengths are zero. With no dot before the stream, the extension remains `NULL/0/0`.
- **Layer 82.** With Native FAT ON, `FltAllocateContext` (`@96`) zeroes the requested 1–65,535 bytes
  of variable-size volume, instance, stream and stream handle contexts. This extends the 2.02/2.03
  behavior to passive 2.00. Fixed-size allocations and Native FAT OFF are unchanged.
- **Layer 83.** For published Native FAT volumes, the five-argument `FltGetVolumeInformation`
  (`@187`, `0x600+` only) and six-argument `FltEnumerateVolumeInformation` (`@136`) support both
  Basic and Standard. `FilterVolumeFindFirst` and `FilterVolumeFindNext` accept either class per call.
  On an index miss, `@136` preserves `BytesReturned`. Management reports zero bytes at end of list.
- **Layer 84.** `FltIsFltMgrVolumeDeviceObject` (`@191`, `0x600+`) checks FltMgr ownership and
  the FastFAT volume marker at or below `APC_LEVEL`. Hold a device reference throughout.
  The marker can outlive the attachment.
- **Layer 85.** `FltGetContextsEx`/`FltReleaseContextsEx` (`@192`/`@193`, `0x600+`) process up to
  seven whole slots; `@177`/`@178` keep six. Only volume, instance, stream and (with Native FAT ON)
  stream handle lookups can return references. File, transaction and section have no producers.
- **Layer 86.** `FltRegisterFilter` treats an END-only operation table as NULL for 2.02/2.03
  as well as 2.00. Active tables, even post-only ones, still fail with `STATUS_NOT_SUPPORTED`.
  Neither mode delivers minifilter I/O callbacks.
- **Layer 87.** `FltGetIrpName` (`@144`) now uses a lookup table. It keeps all 50 diagnostic
  names and returns `<Invalid IRP Code>` for the other 206 byte values.
- **Layer 88.** `FltParseFileNameInformation` (`@194`, at or below `APC_LEVEL`) parses only an
  existing `FLT_FILE_NAME_INFORMATION` record in place. It does not query or create names.
  The additions to `fltmgr.spec` in layers 84–88 preserve prior export names and ordinals.
- **Layer 89.** `fltmc volumes` prints DOS name, volume name, file system and status (`Detached`
  if flagged, otherwise blank). The SDK and CLI add ReFS, OpenAFS and CIMFS labels. Unmapped types
  show `<Unknown>`. Native FAT ON still reports only attached FastFAT volumes.
- **Layer 90.** Adds modification notices dated 2026-12-22 for the `IrpNames` table in `Misc.c`
  and the `fltmc volumes` display in `fltmc.cpp`. No behavior changes.

**Build and install `fltlib.dll` and `fltmgr.sys` together.** For volume FIND (layer 91) and instance FIND (layer 92),
the new driver accepts legacy requests from old clients. The new DLL cannot use a driver that predates
the corresponding change. First resets new cursors before lookup; legacy searches restart only on success.

- **Layer 91.** `FilterVolumeFindFirst` opens type 4. First and Next each send one `ULONG` (Basic 0
  or Standard 1). Legacy type `0x1000` uses `0x1001` and `0x1002` respectively.
- **Layer 92.** `FilterInstanceFindFirst` binds a filter ID (type 0). `FilterVolumeInstanceFindFirst`
  saves the volume name (type 2) and resolves it on each FIND, using the caller's device map
  for DOS names. Both searches send one `ULONG` per FIND (classes 0–2, no instance Standard).
  Legacy types `0x1010`/`0x1011` keep the parent ID and take a type/class pair.
- **Layer 93.** `fltmc filters` and `fltmc instances` align altitudes at the first dot without truncation.
- **Layer 94.** Use `fltmc help <command>` for display help. `instances -f` and `-v` now pass even
  empty names to FltLib. Displays ignore search close errors. See exit codes below.
- **Layer 95.** For an empty name, `FltParseFileName` keeps the input pointer in `FinalComponent.Buffer`.
  A trailing separator still yields a NULL buffer.
- **Layer 96.** `FltGetRequestorProcessIdEx` (`@195`, HANDLE) and `FltGetRequestorSessionId`
  (`@196`, Win7+ headers) are exported only at `0x600+`. Both PID widths use the captured process
  for IRPs and the current attachment otherwise. The session comes from the thread's owning process.
  `FltIs32bitProcess` (`@197`, no version gate) returns TRUE on x86. On x64 the saved CREATE result
  can be FALSE even for WOW64 callers.
  If `Data->Thread` is NULL, `@196` returns `STATUS_UNSUCCESSFUL` without writing the output.
  A process without a session can yield `0xFFFFFFFF` on success.

**Layer 97 onward (source only).**

- **Layer 97.** `FltSupportsFileContexts` (`@198`, ≤ `APC_LEVEL`) checks for a V1+ FCB header with a
  non-NULL `FileContextSupportPointer`. It tests the slot address, not the value stored there.
  The SP1 initializer sets V0. This query neither creates nor emulates file contexts.
- **Layer 98.** `FltAllocateGenericWorkItem`, `FltFreeGenericWorkItem` and `FltQueueGenericWorkItem`
  (`@199`–`@201`, ≤ `DISPATCH_LEVEL`) operate on caller-owned items. Queue only on a live filter or
  instance. Both modes start two dedicated FltMgr threads for `DelayedWorkQueue` before registration.
  Critical and HyperCritical use executive queues. The `PASSIVE_LEVEL` callback can free or requeue
  the item before the queue call returns. Instances accept work through `InstanceTeardownComplete`.
  FltMgr holds rundown protection until the callback returns. Never wait for your own detach,
  unregister or unload, or block all workers waiting for work on their queue.
- **Layer 99.** `FltDecodeParameters` (`@202`) returns addresses of MDL, buffer and length fields in
  an existing IOPB, plus the required access. Absent fields yield NULL. Only FSCTL minors 0 and 4
  qualify. Unsupported requests return `STATUS_INVALID_PARAMETER` without changing outputs.
  Decoding neither locks pages nor dispatches I/O.
- **Layer 100.** `FltInitializeFileLock` and `FltUninitializeFileLock` (`@203`/`@204`, ≤ `APC_LEVEL`)
  delegate to FsRtl with both callbacks NULL at initialization. Callers provide `FILE_LOCK` storage
  and synchronization. These routines do not process lock requests.
- **Layer 101.** Set the `OPLOCK` slot to NULL before each `FltInitializeOplock` (`@205`), even on
  reuse. This pin's FsRtl initializer leaves it untouched. `FltUninitializeOplock` (`@206`) enters a
  critical region; callers still synchronize access. `FltCurrentBatchOplock` and `FltOplockIsFastIoPossible`
  (`@207`/`@208`) only query state. All four require IRQL ≤ `APC_LEVEL`.
- **Layer 102.** Both layer 92 instance searches now request `GENERIC_READ | GENERIC_WRITE` on the
  fixed manager path. Read-only access no longer suffices. `FilterInstanceFindFirst` uses an overlapped
  handle; `FilterVolumeInstanceFindFirst` uses synchronous nonalertable I/O. FltLib waits for pending
  requests in both cases. The FIND wire format and the layer 76 byte-count rules still apply.
- **Layer 103.** `FltAllocateContext` accepts `PagedPool` for instance and stream contexts, and for
  stream handle contexts with Native FAT ON. Volume contexts and reference counts stay resident.
  Release paged contexts at or below `APC_LEVEL`. If the last reference drops at `DISPATCH_LEVEL`,
  FltMgr defers cleanup to a worker.
- **Layer 104.** `fltmc` looks up the full HRESULT for ordinary FltLib errors. On `0x80070002`,
  `filters`, `volumes`, `instances` (all or `-v`), `attach` and `detach` report only that FltMgr.sys
  is not loaded (17 languages). `instances -f`, `load` and `unload` use ordinary error reporting.
- **Layer 105.** `FltAllocateCallbackData`, `FltReuseCallbackData` and `FltFreeCallbackData`
  (`@209`–`@211`) manage generated callback data (CBD). On Windows, separate calls submit I/O.
  An ordinary CBD has no IRP or requestor thread. There is no submission path or I/O callback delivery.
  Keep the instance and optional file object alive. Only the allocating filter may reuse or free
  its idle CBD. Both operations free the manager-owned MDL chain. Reuse clears both IOPB targets.
- **Layer 106.** Windows can direct opens below an instance. Here `FltCreateFile` and `FltCreateFileEx`
  use `IoCreateFile` on the normal stack (`Instance = NULL`, `Flags = 0`). Trusted kernel callers at
  `PASSIVE_LEVEL` can open only existing local files (`FILE_OPEN`, `FILE_NON_DIRECTORY_FILE`,
  `OBJ_KERNEL_HANDLE`). Supply a stable `\Device\HarddiskVolumeN\...` path without reparses.
  Access and sharing checks apply, including for writes. Request `SYNCHRONIZE` explicitly for
  synchronous opens. Use `FltClose` and dereference any file object returned by Ex separately.
- **Layer 107.** With Native FAT ON, passive 2.00/2.02/2.03 filters can register up to three distinct
  fixed sizes (0–65,535 bytes) and one variable size per supported context type. FltMgr picks the
  smallest exact or explicitly allowed larger size. Only if none matches does it use the variable row.
  Supply a nonzero pool tag. This implementation does not assign the default described in WDK 26100.
- **Layer 108.** Windows defines `FltSupports*Contexts` as file object capability queries. In both
  modes, hold a live, successful open through the call (≤ `APC_LEVEL`). FltMgr checks the current
  mounted VPB and matches the volume's `DriverObject` to that of the registered FastFAT control
  device. Other file systems return FALSE. No FltMgr attachment is required.
  `FltSupportsStreamContexts` (`@158`) and `FltSupportsStreamHandleContexts` (`@162`) both test the
  FCB flag `FSRTL_FLAG2_SUPPORTS_FILTER_CONTEXTS`. `FltSupportsFileContexts` still needs the V1+ slot
  absent on SP1 FastFAT. A positive query does not guarantee that FltMgr can set a context.
- **Layer 109.** `FltEnumerateInstanceInformationByVolumeName` (`@212`) and
  `FltEnumerateInstanceInformationByDeviceObject` (`@213`) support classes 0–2 on published Native FAT
  volumes in one frame. Public declarations require `FLT_MGR_WIN8`; exports require `0x600+`.
  Device lookup requires FltMgr directly atop the FastFAT volume. Native names and devices allow
  IRQL ≤ `APC_LEVEL`; drive letters require `PASSIVE_LEVEL` with special APCs enabled.
  Both calls count only instances they can reference and preserve `BytesReturned` on an index miss.
  Name lookup skips retiring volumes. Type 2 FIND still clears the count first and preserves
  `STATUS_FLT_DELETING_OBJECT` if only retiring matches remain.
- **Layer 110.** Redirected `fltmc` output uses the system OEM code page. The CLI still converts
  lone LF to CRLF and preserves the first output error.
- **Layer 111.** `FltIsDirectory` (`@171`) clears the result first. Keep a successful FastFAT open and a live
  matching instance throughout. Only eligible paging file and volume opens return FALSE without a query (≤ `APC_LEVEL`).
  A running system needs Native FAT ON to publish volumes and instances. With OFF, only a host model can test these paths.
  Ordinary queries require Native FAT ON, `PASSIVE_LEVEL`, special APCs enabled, no top-level IRP and a synchronous,
  nonalertable, buffered open. FltMgr accepts only a full `STATUS_SUCCESS` reply and rechecks the open and binding.
- **Layer 112.** `FltAllocateFileLock` and `FltFreeFileLock` (`@214`/`@215`, ≤ `APC_LEVEL`) use FsRtl.
  Allocation returns NULL for a non-NULL completion callback or on failure. The pinned FsRtl stores
  `UnlockRoutine` but does not call it. Synchronize access and drain all requests before freeing
  each allocated lock once. `FltProcessFileLock` is not exported.
- **Layer 113.** `FltQueryVolumeInformationFile` (project `@216`, no version gate) supports only
  `FileFsSizeInformation` (3, 24 bytes), `FileFsDeviceInformation` (4, 8 bytes) and
  `FileFsFullSizeInformation` (7, 32 bytes). Other classes and Native FAT OFF yield `STATUS_NOT_SUPPORTED`.
  ON requires `PASSIVE_LEVEL`, special APCs enabled and no top-level IRP (`STATUS_INVALID_DEVICE_STATE`
  otherwise). Supply distinct writable outputs. A missing required pointer yields `STATUS_INVALID_PARAMETER`.
  Hold a live matching instance and a stable, successful FastFAT open (ordinary, synchronous, nonalertable,
  buffered). Exclude the private mount root, paging files and volume opens. A busy file object yields
  `STATUS_DEVICE_BUSY`. FltMgr calls `IoQueryVolumeInformation` on the full stack for exactly the class size.
  It copies from its 8-byte-aligned local buffer only after exact-size `STATUS_SUCCESS` and a successful recheck of the
  open and binding. A short caller buffer or any other `NT_SUCCESS` reply yields `STATUS_INFO_LENGTH_MISMATCH`.
  Optional `LengthReturned` reports the completed count even on error or failed recheck. Preflight failures
  and IRP allocation failure (`STATUS_INSUFFICIENT_RESOURCES` with the internal count still `MAXULONG`)
  leave it untouched.
- **Layer 114.** `FltAllocateCallbackDataEx` (project `@217`, `0x600+`, IRQL ≤ `APC_LEVEL`) clears
  the output first. Its public declaration requires `FLT_MGR_WIN7`. Only `Flags` bit 0 matters.
  With it clear, Ex follows the ordinary `FltAllocateCallbackData` path (zero flags, no IRP). Both paths
  borrow the instance and optional file object until free and leave `Thread` NULL.
  With bit 0 set (`FLT_ALLOCATE_CALLBACK_DATA_PREALLOCATE_ALL_MEMORY`), Native FAT OFF returns
  `STATUS_NOT_SUPPORTED`. With ON, a NULL or wrong-type instance yields `STATUS_INVALID_PARAMETER`.
  A missing volume or device, or device `StackSize` outside 1–126, yields `STATUS_INVALID_DEVICE_STATE`.
  `IoAllocateIrp(StackSize, FALSE)` precedes nonpaged owner allocation. Either failure returns
  `STATUS_INSUFFICIENT_RESOURCES`; owner allocation failure also frees the IRP. With exclusive access to
  the idle CBD, reuse resets the private IRP via `IoReuseIrp` and free releases it via `IoFreeIrp`.
  FltMgr never sends this IRP and does not guarantee `IoAllocateIrpEx` low-memory behavior.
- **Layer 115.** `FltQueryInformationFile` (project `@218`, no version gate) uses the public
  six-parameter Windows ABI. Windows supports multiple classes; here only `FileStandardInformation`
  (class 5, 24 bytes) is available. Native FAT OFF returns `STATUS_NOT_SUPPORTED` with outputs untouched.
  With Native FAT ON, layer 113's checks apply: `PASSIVE_LEVEL`, special APCs enabled, no top-level IRP
  and distinct writable outputs. Hold a live matching instance and keep the existing FastFAT open stable.
  Only ordinary files and directories opened for synchronous, nonalertable, buffered I/O qualify.
  Other classes yield `STATUS_NOT_SUPPORTED`. A busy file object yields `STATUS_DEVICE_BUSY`.
  A short buffer yields `STATUS_INFO_LENGTH_MISMATCH`. Bytes beyond the first 24 stay untouched.
  `IoQueryFileInformation` requests 24 bytes through the full stack without instance targeting or
  generated I/O callbacks. FltMgr copies the record only after `STATUS_SUCCESS` with exactly 24 bytes
  and a successful recheck of the open and binding. Any other `NT_SUCCESS` reply yields
  `STATUS_INFO_LENGTH_MISMATCH`. Optional `LengthReturned` reports the count even on error or failed
  recheck. Preflight failures and `STATUS_INSUFFICIENT_RESOURCES` with an internal count of `MAXULONG`
  (including IRP allocation failure) preserve both outputs.
  This query and `FltIsDirectory` use 8-byte-aligned local buffers. On the pinned kernel, IRP allocation
  failure or an inline error can leave `FileObject->Event` cleared.

**Do not distribute layers 087–089 separately.**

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
`FltRequestOperationStatusCallback` (`@145`) and `FltSendMessage` return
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

**Layer 110 usage.** For later packages, follow the [reviews for each added layer](Development/ReviewIndex.md).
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
- **Output.** `fltmc` uses `WriteConsoleW` only for character devices that pass `GetConsoleMode`.
  Otherwise it writes `CP_OEMCP` bytes with `WriteFile`. Conversion can replace characters, and a
  write-only console (`>CON`) may garble text if its output code page differs.
- **Exit codes.** **0** for success, valid help or an empty list. Enumeration failures print a diagnostic
  and return **1** for `filters` but **0** for `volumes` and `instances`. Output errors (including invalid
  UTF-16 or a short write), unknown commands or help topics and display syntax errors return **1**.
  `load`, `unload`, `attach` and `detach` return **1** for operation errors and **2** for syntax errors.

## Reproduce

See the [maintenance notes](Development/STATUS.md) and [review index](Development/ReviewIndex.md).
Use separate checkouts for [RC2](README-S.md#reproduce-the-historical-rc2-receipt) and the [eleven-layer series](README-S.md#reproduce).

Use the retained `Development/Options/` only at commit `0b25b85248cc54431ac0466afb6404ee942bad89`
or in a separate layer 70 checkout. Never stack options.

## Source identity

ReactOS tree **`02501a2916364d7baff5a9fe355c9f0df608f400`**.
Kundows S `bcfeceb2b8d2def8737bce9ffb3c7e93756b2589`, ReactOS pin `4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6`.
For i386/amd64 the [single Series](../../Series.tsv) selects 18 rows through 005 and
[one aggregate from 010](010-NativeDevelopment.patch). Never apply the archived diffs separately.
The [source ledger](Development/layers.json) records layer order, hashes and tree boundaries.

| Input | SHA-256 |
| --- | --- |
| Series | `c251607c93de00606a1771d4957b011525743f4302c40de21fa28b59bb5182ba` |
| Aggregate | `aa0d3d2b5477746c6062cb064d327c59bf9f518db79b8a1294ab367baf33214e` |
| Layer lock | `af245d5739f7533ad91ed54b81d8866d6f80180135c25185187b558265e97453` |

[Scope, attribution, verification and updates](Development/STATUS.md) ·
[Kundows MIT](Development/licenses/Kundows-MIT.txt) · [ReactOS COPYING](Development/licenses/ReactOS-COPYING).
Original notices apply, including Ged Murphy and Copyright 2023 Ratin Gao
([unmerged PR #5100](https://github.com/reactos/reactos/pull/5100), GPL-2.0-or-later).
