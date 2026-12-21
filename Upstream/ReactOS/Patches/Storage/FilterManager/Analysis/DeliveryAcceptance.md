# Filter Manager delivery checklist

**Layer 70 — source contract.** [ReactOS tree](../Development/layers.json) `a625574ba4f6af25b437f12b0eedde3b9d7286fa` · [Build and usage](../README.md#build-and-check).
MSVC i386/amd64 offline links (`DLL_EXPORT_VERSION=0x600`): FltMgr 94 exports in each mode (OFF/ON), FltLib 28. `0x502` specs only: 91/28 (no FltMgr `@69–71`).
WDK/SDK checks covered 45 FltMgr and 24 FltLib prototypes on both architectures. The remaining 49/4 match in calling convention and widths
where declared. SAL annotations, enum members and opaque tags differ. The three Ex push-lock declarations require WinBlue+ in the WDK but are visible here at WS03 SP1.

SetupAPI passes INF `Dependencies` as separate `MULTI_SZ` entries instead of one comma-joined name. An absent key differs from an empty list.
`dll/win32/setupapi/install.c` retains LGPL-2.1-or-later notices. Distribute `setupapi.dll` with `COPYING.LIB` and complete corresponding machine-readable source.

Kundows contributors, integration notice dated 2026-12-15: changes to `base/applications/fltmc/fltmc.cpp` (instance commands, privileges and output) and `drivers/base/bootvid/common.c` (4 bpp row order); original credits and licenses apply.

**Git topic checkout:** `Development/R4-Notices.zip` contains a reversible source supplement (restored author credits, change notices and licenses)
separate from the ISO and options; apply its patch only to a clean copy of the verified default layer 70 restore and revert it before rerunning the series loader or `Configure`.

Registration needs a default instance and decimal altitude. It tries `Instances` only if `Parameters\Instances` is absent.
Only the flag disabling service stop is allowed. Sizes must match exactly; versions 2.01 and 2.02 are rejected.

| `FLT_REGISTRATION` (i386/amd64) | Operations and callbacks | Contexts |
|---|---|---|
| 2.00 (48/88 B) | NULL or END-only operations. Start rejects name callbacks. | Allocation or Start can reject a registered table. OFF can allocate one fixed-size type (volume, instance or stream), but cannot start with stream contexts. |
| 2.03 (60/112 B) | Operations, name callbacks and all three extension callbacks must be NULL. | OFF requires NULL. ON also accepts 0–4 entries followed by END, validated and copied before publication. |

With Native ON, both versions can mix volume, instance, stream and stream-handle contexts, one entry per type.
Use `NonPagedPool`, 1–65535 B, fixed or variable, without custom allocators. Only 2.03 variable-size allocations guarantee a zeroed payload.
Binding either stream type requires an instance and a supported buffered FastFAT open on its volume. Lifecycle callbacks supply no file object.
Release each Get result and returned old value. Set never consumes the allocation reference. Manual detach preserves the volume context.

**Optional `RegistrationCompatR4`** (not part of layer 70) adds restricted passive 2.02 registration and selects 2.03 for Win8+ in `fltkernel.h`.
It passed offline MSVC link checks for i386 and amd64 but was not run in a guest.
Microsoft's unmodified `nullFilter.c` (AMD64/Win10, COFF only) compiled with `/external:I /external:W0`, extra architecture macros and WDK `dontuse.h`; plain `/I` failed.

## Windows x64 — static comparison

`fltMC.exe` 10.0.26100.9549 · `fltLib.dll` 10.0.26100.1150 · `fltMgr.sys` 10.0.26100.9974 · `ntoskrnl.exe` 10.0.26100.10248.

- **Registration.** The Windows x64 sample checks for major version 2 in `FltRegisterFilter`. No 2.02 driver load was verified. Layer 70 rejects 2.02.
  The WDK 2.02 layout (56/104 B on x86/x64) adds two slots to 2.00: `TransactionNotificationCallback` and `NormalizeNameComponentExCallback`.
- **Client headers.** Layer 70 builds FltMgr for `NTDDI_WS03SP1` (2.00, 48/88 B). Its `fltkernel.h` selects 2.02 for all Vista+ targets and defines 2.03 only as a constant.
  WDKs 26100 and 28000 select 2.02 for Vista through Win7 and add `SectionNotificationCallback` for Win8+ (2.03, 60/112 B).
  Standalone MSVC C/C++ probes of the project header passed for WS03 SP1 but failed for Vista, Win7 and Win8 (`PKTRANSACTION` undeclared; also C4200 in `ntifs.h` for Win7/8 C++ under `/WX`).
- **Commands.** Load, unload and both attach forms now use `FAILED(hr)` to match the sample. Nonnegative results pass; detach still requires `S_OK`.
  For these commands Windows exits 1 on bad syntax and adjusts privileges only for load/unload. This CLI keeps exit 2 for syntax errors.
  It also accepts a positional instance name and rejects empty or unterminated attach results. Windows accepts a terminated empty name.
- **RELOAD (Windows, static only).** For a duplicate load, the predicted path is `ntoskrnl` NTSTATUS `STATUS_IMAGE_ALREADY_LOADED` (`0xC000010E`) via FltMgr
  → Win32 1056 (`ERROR_SERVICE_ALREADY_RUNNING`) → FltLib `FilterLoad` HRESULT `0x80070420` → `fltMC` exit 1.
  After normal unregistration, synchronous `FilterGetInformation` (Full) on the old handle should return `0x801F000B` (`ERROR_FLT_DELETING_OBJECT`) and 0 B. A same-name reload does not rebind the handle.
  Kundows uses `QueryId`. Only its host model tested an old handle: `0x801F000B` and 0 B for both Full and AggregateBasic.
- **`FltStartFiltering` (existing volumes).** Windows enumerates all instance subkeys for each eligible volume in the filter's frame.
  It checks name and altitude conflicts per volume. Instance `Flags` bit `0x1` blocks automatic attachment even with a NULL `InstanceSetupCallback`.
  Layer 70 skips the volume snapshot if that bit is set. With a single valid default definition cached and automatic attachment allowed,
  it takes a fresh snapshot of published volumes. If that succeeds, it tries the definition on each volume in the snapshot.
  Both continue after individual attachment failures, so startup can succeed with zero instances.
- **Omitted name.** For NullFilter at `370020.1`, layer 70 FltMgr selects the default `Null Instance` for `FilterAttachAtAltitude` (R3)
  and `NullFilter@370020.1` for `FltAttachVolumeAtAltitude` (R0). Windows FltMgr uses `NullFilter_370020.1` for both. Manually specifying `Null Second` bypasses this choice.
- **`FilterInstanceCreate`.** Both return `0x801F0015` for a missing named instance when filter and volume resolve. After unload the filter lookup fails first (`0x801F0013`).
- **Lists.** Both report empty lists. Windows retries Full after any failed filter FindFirst and can exit 0 on volume or instance errors.
  Here only FindFirst rejecting Standard triggers fallback: Full for filters (minifilters only) and instances, Basic for volumes (NT names).
  Both DLLs can map FLT statuses to positive HRESULTs. Windows accepts nonnegative row results; this CLI requires `S_OK`, as returned by this manager.
- **Instance FindFirst (valid synchronous R3 calls, classes 0–2).** In steady state, if a filter or volume resolves but has no instances, both return `0x80070103` (STOP) and 0 bytes.
  If the named filter is absent, both return `0x801F0013`. Windows preserves `*lpBytesReturned`; layer 70 writes 0. See **Kernel records** for R0 STOP lengths.
  Neither failure transfers a handle (`INVALID_HANDLE_VALUE`). After First succeeds, close the original handle even if Next returns STOP.
  In steady state, both look up 255-`WCHAR` names without `\` in `FilterInstanceFindFirst`. Windows also looks up empty names and names with `\` (≤255 `WCHAR`); layer 70 rejects them.
  Both reject 256 `WCHAR`. On rejection (`0x80070057`) or a case-insensitive lookup miss (`0x801F0013`), Windows preserves `*lpBytesReturned`; layer 70 writes 0.
- **Kernel records.** Volume Basic uses `2 + N` bytes in both (N = UTF-16 device name bytes, no NUL). Windows accepts Standard (`18 + N`); here it returns `STATUS_INVALID_PARAMETER`.
  Layer 70 exports `FltEnumerateVolumeInformation` (@136) but not the five-argument single-volume query `FltGetVolumeInformation`.
  Instance Basic/Partial/Full headers are 8/12/20 B in both, followed by counted strings without NULs or padding.
  At the end of a valid volume or instance enumeration, both return `STATUS_NO_MORE_ENTRIES`. Windows preserves `BytesReturned`; this tree writes 0.
- **AggregateStandard.** Layer 70 rejects both classes. Windows filter rows (class 2) pack name and altitude after a 28 B minifilter or 20 B legacy header.
  Minifilter instance rows (class 3) pack instance name, altitude, volume device name and filter name after a 40 B header (`SupportedFeatures` at +36).
- **`FltParseFileName`.** A trailing dot gives a zero-length extension in both. Windows points just past the dot; here `Extension->Buffer` is NULL.
- **`FltGetIrpName` (@144).** 42 names match. Windows also names `EA–EB`, `F4–F8` (`IRP_MJ_RESERVED-12` through `-8`) and `F9` (`IRP_MJ_QUERY_OPEN`).
  Layer 70 returns `<Invalid IRP code>` for those eight. For `1C–E9` (206 codes), only the case differs: Windows returns `<Invalid IRP Code>`.
- **One instance.** In both, Top and Bottom each require `FltObjectDereference`; Upper and Lower return NULL and `STATUS_NO_MORE_ENTRIES`.
- **`FltCompareInstanceAltitudes`.** Both compare valid decimal altitudes by significant digits: `370020 < 370020.010 < 370020.1 = 0370020.100 < 370020.101`.
  Only the sign is guaranteed: negative if the first altitude is lower, zero if equal and positive if higher.
- **Two instances.** Suppose one volume has only NullFilter's A (`Null Instance`, `370020`) and B (`Null Second`, `370020.1`), published in that order.
  In steady state, both list A → B by filter and B → A by volume. Without a name, `FltGetVolumeInstanceFromName` and both detach APIs select B (highest).
  Windows `FltDetachVolume` queues teardown and may return success before unlinking. Windows `FilterDetach` and both layer 70 detach APIs wait for completion.
- **`FltAllocateContext`.** On [Windows 11 and later](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltallocatecontext#remarks), the default allocator guarantees zeroed variable-size payloads for both 2.00 and 2.03 registrations.
  Layer 70 (Native ON) guarantees this only for 2.03. The Windows sample also requests zeroing for the fixed-size instance context (`NonPagedPool` = 0), but the API does not guarantee it.
  PAIR200/203 write all 8 instance bytes and 21 volume bytes before reading either payload, so their receipts cannot show the initial contents.
- **Contexts.** `FltGetContexts` takes independent references. Windows checks six slots and releases before clearing each.
  Here file and transaction slots stay empty; `FltReleaseContexts` clears the table first. In both, `FltDeleteContext` removes the association
  but leaves `FltReleaseContext` to the caller. Here Delete at or below `APC_LEVEL` also prevents Set on a never-attached object.
- **Instance contexts (2.00, `PASSIVE_LEVEL`).** Both set `OldContext` to NULL on the first KEEP. On conflict (`STATUS_FLT_CONTEXT_ALREADY_DEFINED`),
  KEEP adds a reference only when returning the old value. REPLACE and `FltDeleteInstanceContext` transfer the slot reference or release it if `OldContext` is omitted.
  Get adds a reference on success. Get and Delete on an empty slot return `STATUS_NOT_FOUND` and NULL.
- **`FltGetVolumeContext`.** On an empty slot, layer 70 returns `STATUS_NOT_FOUND` and sets the output to NULL, as documented by
  [Microsoft Learn](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltgetvolumecontext#return-value).
  The Windows x64 sample (`fltMgr.sys` 10.0.26100.9974) leaves the output unchanged.
- **Manual detach (`PASSIVE_LEVEL`, slot references only).** Static analysis places instance context removal and cleanup (INSTANCE ID 3 or PAIR) after `InstanceTeardownComplete` returns in both managers.
  After the sole instance detaches, the registered filter can still get its context on the published volume. In PAIR200/203, `FilterUnload` then calls `FltUnregisterFilter`, which runs volume cleanup before returning.
- **`FltGetVolumeGuidName`.** Hold a published volume reference at `PASSIVE_LEVEL`, special APCs enabled, no top-level IRP. Avoid mount callbacks and `InstanceSetup`.
  Both keep the online MountMgr link's optional trailing `\` (96/98 B excluding NUL). A probe or short buffer reports `STATUS_BUFFER_TOO_SMALL` and the size, preserving `Length` and data.
  NUL needs two spare bytes. On success this tree writes `BufferSizeNeeded` if supplied, following the WDK contract; Windows leaves it unchanged.
- **`FltGetVolumeFromName` (@74).** For ordinary local volumes, `Filter`, a counted `VolumeName` (`PCUNICODE_STRING`) and `RetVolume` are required. On success, call `FltObjectDereference` once on the volume.
  Layer 70 expands `X:` to `\??\X:`, accepts `\??\X:`, `\DosDevices\X:` and `\Device\HarddiskVolume1` unchanged, and rejects trailing `\` and volume GUID names.
  Windows tries the name as given and retries with `\??` (adding `\` if needed) only on a negative status other than `STATUS_ACCESS_DENIED`. Syntax alone does not imply a mount or successful lookup.
- **`FltIsVolumeWritable` (local FastFAT).** WDK: call at `PASSIVE_LEVEL` and check `NTSTATUS` before reading `IsWritable`. Layer 70 declares the routine but neither implements nor exports it.
  Learn lists `STATUS_INVALID_DEVICE_REQUEST` for unsupported queries. If `IOCTL_DISK_IS_WRITABLE` returns that status, the Windows sample returns `STATUS_SUCCESS` with `TRUE`.
  Only `STATUS_MEDIA_WRITE_PROTECTED` yields success with `FALSE`. `TRUE` does not guarantee a write will succeed. No live test was run.
- **`FilterGetDosName`.** On successful local lookups, both strip one trailing `\` from the first path if present. Capacity in `WCHAR` units includes NUL (3 for `X:`, 1 for no path).

## Layer 70 — OEM build and Setup

One MSVC AMD64 Debug build (Native ON) completed with exit code 0. BootCD ISO SHA-256 `4ca019e724f106b74667401f2eb38a6a7c10b5eff631d52bc6245a81f66245f0`.
The seven MP files plus `setupapi.dll` and `rundll32.exe` on the Setup media matched the final build byte for byte (9/9).
HALMP was relinked before imaging (same PDB GUID, age 1 → 2).

**Original ClawSandbox (offline).** Four missing MP kernel exports prevent SYS binding: `PsSetCreateProcessNotifyRoutineEx`, `SeLocateProcessImageName`, `ZwGetNextProcess` and `ExAllocatePool2`.
All 19 FltMgr imports (SYS) and four FltLib imports (DLL) match by name. `FltGetFileNameInformation` and `FltGetDestinationFileNameInformation`
always return `STATUS_NOT_IMPLEMENTED`. `FltReleaseFileNameInformation` is a no-op. `FilterSendMessage` always returns `E_NOTIMPL`.

**First attempt.** Text Setup reported success for the basic components, then displayed `Flushing cache`.
The first `live identity` mismatch was timestamped 50.6799 ms before Worker event 18514.
A later frame showed the wizard welcome page. Neither the boot entry nor the installation was verified.

**Revised check.** After text Setup reports success, eject the disc and confirm this boot's Worker event 18500.
Wait for 18514 from the same PID before capturing the boot menu.

- **Text Setup (R4B).** Boot the same ISO in a fresh Hyper-V Gen 1 VM (1 vCPU, 1 GiB, one blank 4 GiB IDE disk).
  At the CD menu (default `Live (Debug)`), use `Home` then `Enter` for `Kundows Setup (Text Mode)`. Choose quick FAT32, MBR + VBR and `\Kundows`.
  After ejection, the VM restarted with an empty DVD drive. The host sent only `Home` at the disk menu, powered off the VM and removed the drive.
  Offline, 9/9 installed files matched the media by SHA-256.
- **Plain boot.** On cold start without a DVD drive, FreeLoader still defaulted to the second entry, `Kundows (Debug)` (10 s).
  `Home` then `Enter` started the first entry, `Kundows` (`/FASTDETECT` only).
- **Logo.** The 153 native samples included 92 at 640×400, 31 at 640×480 and 30 at 800×600. The logo check covered 30 of the 31 at 640×480
  (0092–0121; 0 invalid). All 12 visible samples (0093–0104) tied for highest mean logo luma (≈33.6992); `boot-0093` was the first.
  In each, the installed kernel's 190×224 OEM bitmap matched upright at (225,94) (42,560/42,560 positions allowing for fade and RGB565 quantization).
  The vertically flipped bitmap did not match. Logo duration and animation were not measured.
- **BOOTVID.** [Layer 53](../Development/Reviews/053-BootVid.md) indexes uncompressed 4 bpp rows from the pixel base with a positive stride.
  On AMD64, converting the bottom-up stride (−96 bytes) to `ULONG` put the second row address 4 GiB too high. This run does not explain
  the earlier black screen or the MP breakpoint in a separate `/SOS` run.
- **GUI Setup.** The script sent `Enter` once on each of ten pages (Server defaults). The native 800×600 completion page showed
  a 15 s restart countdown and reported “You have successfully installed Kundows.” The VM restarted automatically (Worker 18514, same PID 21904).
  The menu again defaulted to `Kundows (Debug)`. Only `Home` was sent. Two captures 11.7 s apart showed the first entry selected with no countdown.
- **Evidence.** The wizard script exited 0. Host check 30 exited 1 (`$home` conflicted with read-only `$HOME`); independent check 31 passed.
  The host powered off the VM at the menu (Worker 18502), archived and verified the cold disk, then unregistered the VM (VMMS 13003).
  Check 39 confirmed removal and found no R4B first-difference files.
  No subsequent OS boot, desktop or orderly guest shutdown was tested on this plain-boot VM.

- **Default Debug (R4B).** A separate VM used a cold copy of the disk from text Setup.
  On both cold starts, FreeLoader booted `Kundows (Debug)` when the countdown expired.
  On the first boot, GUI Setup completed and restarted the guest. The host powered off the VM at the boot menu.
  The second boot reached the OEM desktop with the New Hardware Wizard for `Other ACPI device` in the foreground.
- **Desktop.** In both rounds, `Ctrl+Alt+Del` opened Security and `Esc` returned to the wizard. The two full Security frames matched pixel for pixel.
  Check 21 exited 1: the first return differed from the initial desktop at 164 pixels (`x=151..314, y=443`, zero-based, inclusive). The cause is unknown.
  The second round used a fresh baseline (view-125) captured after the first return (view-122). These frames matched outside
  the original clock area (`x=704..799, y=572..599`). All 14 pixels that changed on the second return were inside that area.
- **Shutdown.** `shutdown.exe -s -t 0` from Run shut down the guest cleanly (Worker 18508, `Off`).
  At each offline check, 9/9 files matched the media by SHA-256: after text Setup, before the desktop boot and after shutdown.
  The fully decompressed `desktop-off.vhd.gz` matched the cold disk in size (4,294,967,808 bytes) and SHA-256; after VM removal (VMMS 13003), no VM references to the disk remained.

- **R4B plain-boot recheck.** Attach only a fresh copy of the cold disk archived at the boot menu after GUI Setup, without adding test tools or minifilters.
  Verify offline that `C:\Q01` is absent. Select `Kundows` (`Home`, then `Enter`; `/FASTDETECT` only). At the first desktop, use `Win+R` to open `cmd.exe` (80×25).
  At `C:\Users\Administrator>`, run `cd /d C:\` and verify `C:\>`. Immediately after this and each of the next five commands, run `echo %ERRORLEVEL%` on a separate line and require `0`.
  `sc.exe qc FltMgr`: require `FILE_SYSTEM_DRIVER`, `DEMAND_START`, `CRITICAL`, group `FSFilter Infrastructure` and configured path `system32\drivers\fltmgr.sys`.
  `sc.exe query FltMgr`: require `STOPPED`, `WIN32_EXIT_CODE=1077` (service status, not process exit) and `SERVICE_EXIT_CODE=0`.
  `sc.exe start FltMgr`, then `sc.exe query FltMgr`: require `RUNNING` and both service exit fields zero in each, with `PID=0` and `FLAGS=0` on `start` only.
  `C:\Kundows\System32\fltmc.exe filters`: require `No filters found`. Verify the full `shutdown.exe -s -t 0` line, then press `Enter` separately (no further `echo`). Confirm clean shutdown (Worker 18508, `Off`).
  Before boot and after shutdown, verify all nine installed files offline against the pinned Setup-media SHA-256 records (`ntkrnlmp.exe` → `ntoskrnl.exe`, `halmp.dll` → `hal.dll`).

**VMs 1–3 (STOP).** On VM 1, Worker event 18500 was not yet visible when the check ran after `Live`. On VM 2, the checker mistakenly rejected an unrelated event in the same channel (SynthStor 12148).
On VM 3, `Home` then `Enter` selected the plain `Kundows` entry. The first `Look` check exited 1 (`ambiguous video head`); no desktop frame was captured and no SCM commands ran.
A later query scoped to VM 3 reproduced the ambiguity (one enabled head at 800×600×32, one disabled at 0×0×0) but cannot establish which rows `Look` saw.
The host preserved the evidence before unregistering all three VMs. VM 3's VHD and VMRS copies matched the originals byte for byte at export and on recheck; no VM references to its disk remained.

**VM 4 (R7, STOP).** The checker excluded only disabled secondary heads reporting 0×0×0 and required the sole enabled head to match the same VM and device across captures.
`Home` then `Enter` selected the plain `Kundows` entry. Two frames 6.9434352 s apart showed the first desktop with the New Hardware Wizard for `Other ACPI device`. After `Win+R` → `cmd.exe`, a screenshot showed `C:\Users\Administrator>`.
In slot 10, the first external scoring run exited 1 (`step 3: desktop/initial: row 0`). The text origin was `(50,69)`, previously `(6,25)`. No SCM commands ran. VM 4 was returned with eight files retained. The VHD and VMRS copies matched byte for byte at both Export and Recheck. The differing VMCX and VMGS versions were preserved separately. No references remained after unregistration. The result remains STOP.

**VM 5 (R8, permanent STOP).** The host completed 51 slots, including 24 console actions and 21 external scoring runs (text origin `(50,69)`).
`cd /d C:\` and the four `sc.exe` commands for FltMgr (`qc`, `query`, `start`, `query`) each returned 0. FltMgr went from `STOPPED` (Win32 exit code 1077) to `RUNNING` (both exit codes 0).
The host typed `C:\Kundows\System32\fltmc.exe filters` but never sent `Enter`. Slot 52 never started.
The original Worker logged event 18510. After the host reboot, an external check reported VM 5 as `Saved`. The guest did not shut down cleanly.

The host preserved eight files. At both `Export` and `Recheck`, the VHD and VMRS copies matched their originals byte for byte. For both VMCX and VMGS, the original and exported files were sealed separately. VM recovery remains unverified.
`Retire` stopped on a sharing violation when it tried to open the registered VMCX for reading with `FileShare.Read`. It never called `Remove-VM`. VM 5 was neither unregistered nor returned. No `Confirm` was recorded.

## Layer 70 — two-volume checks

**First MANUAL VM.** With `cmd.exe` already typed in Run, step `08 Enter` failed the foreground check and exited 1.
The host did not send `Enter`, and the NullFilter sample was not installed. The eight frames from that check were not saved.
All 12 later frames from the same Worker showed the New Hardware Wizard for `Other ACPI device` in the foreground.
Save succeeded. Export returned normally, but the original event check failed. The host later verified VMMS event 18303 and returned the VM (removal confirmed).

**Revised procedure.** Check two frames before opening Run with `Win+R`. Keep the original pixel-for-pixel foreground check.
On a separate VM, both 800×600 frames showed the `Other ACPI device` wizard. The top 572 rows matched exactly; the gap between captures was 5.006 s.

**MANUAL (fresh copy, incomplete).** VM `2fe8420d-ad13-4978-a12d-eaf5049f9c4c`, Worker PID 25876. `before`, `loaded` and `end` reported the same Debug boot `134418141509843750`.
`rundll32` exited 0 for NullFilter's original INF (`DefaultInstall.NTamd64 132`). `fc /b` confirmed the installed SYS matched the package.
The default `Null Instance` had `Flags=1`. FltMgr went from `STOPPED` to `RUNNING` on demand. FltLib listed two volumes.
Both instances were attached and detached by name on the FAT16 data volume `\Device\HarddiskVolume2` only: A = `Null Instance` (`370020`), B = `Null Second` (`370020.1`).

| `fltmc` step (all exited 0) | Instances | Observation |
|---|---:|---|
| Load NullFilter | 0 | Frame 0. `loaded` listed both `fltmgr.sys` and `NullFilter.sys`. |
| Attach A | 1 | Attach returned `Null Instance`; `instances -v` showed `370020`. The probe ran only here. |
| Attach B | 2 | By filter (`f3`, `r15`): A → B. By volume (`v31`, `r16`): B → A. `r17` opened **A** by name, queried all three classes and closed successfully. |
| Detach B | 1 | Only A remained. |
| Detach A | 0 | NullFilter was still present. `r27`: `FilterInstanceCreate` returned `0x801F0015` (instance absent). |
| Unload | — | Empty filter list. `r29` (`FilterCreate`) and `xgone1` (`FilterInstanceCreate`) both returned `0x801F0013` (filter absent). Both volumes remained visible. `end` listed `fltmgr.sys` but not `NullFilter.sys`. |

For `r15` and `r16`, FltLib returned the same order as the corresponding `fltmc` list in all three classes.
Basic returned 34 B for A and 30 B for B; Partial and Full returned 50 and 124 B per instance. All six enumerations ended with `0x80070103`, 0 bytes and a successful close.

**Probe.** `FltUserProbe` (`scope=filters`) exited 2 (`failures=0 incomplete=1`). Two `LIMIT` reports: Standard enumeration and the Standard query by name both returned `0x80070057`.
One `INCOMPLETE`: checking cursor position after `Next` with a short buffer required a second registered filter. MANUAL is not a full pass.

**Evidence.** All 45 host `call`/`done` pairs (Stage through Cold) recorded exit 0. Guest exit codes (77): 69 × 0, 7 × 1 (`nokey`, `nosys`, `r02`, `r07`, `r27`, `r29`, `xgone1`), 1 × 2 (probe).
The receipt covers 61 TXT files (64,078 B) and four screenshots. Both Rows checks (content and order) passed for `r01`–`r30`.
The guest shut down cleanly (Worker `19725:18508`); 9/9 installed system files matched the media. After removal (VMMS `7038:13003`), VM, CIM and storage references were zero.

**Data disk.** The cold disk differed from the original in 203 bytes across six sectors. The FAT access date of `KW-070.TXT` advanced from 2026-12-14 to 2026-12-15; all 42 marker bytes matched.
The other changes were FAT entries, directory entries and data for the new `RECYCLED` directory and its `INFO2` and `DESKTOP.INI` files. The evidence does not identify the writer.

**[CURSOR](../Tests/UserMode/README.md) — PASS (VM3, short `Next` only).** MANUAL remains `INCOMPLETE` (exit 2).
With two passive filters registered throughout the probe, a short `Next` did not skip the second row. This matches the [Windows analysis](KernelReference.md).

The host saved, exported and unregistered the first two VMs. Neither ran the probe.

- **VM1.** Both INFs installed. Before either filter loaded, `config` exited 1 at the `qc2-01` foreground check. Cause unknown.
- **VM2.** Before installation, `identity` exited 1 at `err`. All eight frames differed in the top 572 rows. The last showed `END` without a ready prompt.

**VM3.** `52ff283b-6c06-49e7-97d5-8656ce18d505`, Worker PID 26620, x64 Debug boot `134418855639843750`, Native ON.
Only `Ready` waited longer (8 frames/3 s → 48 frames/20 s). `Inspect` kept its eight-frame limit.
Both original INFs set `Flags=1`. The only attachment was manual: `Null Instance` on FAT16 `\Device\HarddiskVolume2`.
Before and after the probe, `fltmc filters` (`c3`, `c4`) and 4096 B Full controls (`x3`, `x4`) agreed. Each pair matched byte-for-byte.
Frame 0: `InstanceSampleR2` (0 instances), then `NullFilter` (1). AggregateBasic altitudes: `385742` and `370020`, respectively.

**Probe.** `FltUserProbe` (`scope=filters`, system `FLTLIB.DLL`) exited 0: `SUMMARY failures=0 incomplete=0`.
Both scans returned `0x8007007A` at 4 B for `First` (invalid handle) and `Next` (live handle). Both reached EOF (`0x80070103`, 0 B) and closed successfully.

| Scan | Successful `First` retry | Successful `Next` retry on the same handle |
|---|---|---|
| `SCAN filters.full` | 46 B → `InstanceSampleR2` | 34 B → `NullFilter` |
| `SCAN filters.aggregate-basic` | 68 B → `InstanceSampleR2` | 56 B → `NullFilter` |

**Independent Full witness.** `cursor_pair` compared two searches: `cursor witness="NullFilter" retry="NullFilter"`. Both `FindClose` calls succeeded.
Process handles: 14 → 14 over 16 rounds. Standard enumeration and named query each reported `LIMIT` (`0x80070057`).

**Teardown.** Unload `InstanceSampleR2` → detach `Null Instance` → unload `NullFilter` (all exited 0).
Both volumes remained, with no filters or data-volume instances. Module counts: 63 → 66 → 64. `end` listed `fltmgr.sys` but neither sample.
Guest exits: 47×0, 4×1 (expected absences). Clean shutdown (Worker `19833:18508`).
Cold disk: 31 TXT files (43,458 B); 9/9 system files matched the media. Data disk: 203 B differed across six sectors; 42 B marker unchanged. Writer unknown.

**Offline review.** The first check read the mouse pointer as `??` in the blank space after `more.com c3.txt`. No command text was obscured. The original exit 1 is preserved.
The recheck corrected only the same two blank cells in `c3` and `c4` (zero-based row 17, columns 49–50). Both matched the MANUAL pointer template on black exactly.
Each command reappeared in full after scrolling. The recheck exited 0.

After VM removal (VMMS `7081:13003`), no VM, CIM or storage references remained. Neither disk was attached.

**[Windows](Runtime.md#observed-public-calls).** `FilterFindNext` returned `0x8007007A` at 21 B. The same-handle 22 B retry matched the control: `UCPD` second, `WdFilter` third.

**[RELOAD](../Tests/UnloadGuest/README.md#reload-nullfilter-with-zero-instances) — NullFilter, zero instances.** [Offline checker](../Tests/UnloadGuest/CheckReload.py).
VM `fca2b62a-aafd-4624-8953-a22af8ac044b`, Worker PID 16208, one x64 Debug boot `134418930979531250` (Native ON).
`before` listed neither `fltmgr.sys` nor `NullFilter.sys`. FltMgr was `STOPPED` both before and after installation with the original NullFilter INF (`Flags=1`).
`sc.exe start FltMgr` brought it to `RUNNING` before `c0`, `x0` and `n0`. All five later module tables listed `fltmgr.sys`.
Actual `fltmc` exits: load 0 → duplicate load 1 → unload 0 → reload 0 → unload 0. Only `dup` printed output:

    Failed to load the filter (0x80070420)
    An instance of the service is already running.

`GuestId` module tables, `fltmc filters` (`c0`–`c5`) and fresh FltLib Full searches (`x0`–`x5`) agreed on NullFilter in all six phases:

- **Absent** (`before`, `m3`, `end`): `FilterFindFirst` returned `0x80070103` (0 B). `FilterCreate` returned `0x801F0013` at `n0`, `n3` and `n5`.
- **Present** (`m1`, `m2`, `m4`): one `NullFilter.sys` and one 34 B Full row, zero instances, frame 0. `f1`, `f2` and `f4` reported `No instances found`.
  `FilterFindNext` returned `0x80070103` (0 B) and `FilterFindClose` succeeded in each search.
- **After reload** (`n4`): a fresh `FilterCreate` succeeded, `FilterGetInformation` matched the 34 B row and `FilterClose` succeeded.

Both volumes remained visible after the final unload. The guest tested only fresh handles. The snapshots cannot establish the kernel `NTSTATUS`, object identity or release of the last reference.

**Evidence.** 33 TXT files (72,123 B); 49 guest exits: 43 × 0, 6 × 1 (`nokey`, `nosys`, `n0`, `dup`, `n3`, `n5`).
Reviewers cross-checked fields partly obscured by the mouse pointer against the cold-disk logs and either scrolled views or the remaining visible pixels;
the captures showed the duplicate-load diagnostic, all five change commands and all 49 guest exit codes in full.
After clean shutdown (Worker `19842:18508`), 9/9 system files on the cold disk matched by SHA-256: seven from `install.json` and two from `SetupMedia70.json`.
The data disk differed in 203 bytes across six sectors (`data_identical=false`). The 42 B `KW-070.TXT` marker was unchanged in all six samples. Writer unknown.
After VM removal (VMMS `7086:13003`), no VM, CIM or storage references remained. Both disks and their verified archives were retained.

`CheckReload.py` exited 0: 25 of 33 TXT files, the 30 required recorded guest exit codes and all five change records were consistent.
The check covered only the six snapshots, not the entire run.

**AUTO (separate INF, `Flags=0`).** VM `c0e8d587-d90b-4e6a-9d56-43c632867ba5`, Worker PID 21704, Debug boot `134418176458281250`.
`fltmc load` and `unload` both exited 0. **0 → 2 → 0** instances without an attach command.
AUTO produced one `Null Instance` at `370020` per volume (frame 0). The same `NullFilter.sys` with the original MANUAL INF (`Flags=1`) produced none automatically.
By filter, `fltmc` and FltLib Full (`f1`, `r05`) listed `\Device\HarddiskVolume2` before `\Device\HarddiskVolume1`. This order is not guaranteed.
Per-volume lists and named queries (`r06`–`r09`) agreed in all three classes (Basic/Partial/Full: 34/50/124 B).
After unload both volumes remained visible. `r12` and `r13` returned `0x80070103` and 0 bytes for all three classes.
`FilterInstanceCreate` returned `0x801F0013` on both volumes (filter absent).

**INSTANCE (`InstanceSampleR2`, `Flags=1`).** VM `29edf515-1005-442f-a8d4-616db2214b55`, Worker PID 21068, Debug boot `134418204199531250`.
`fltmc` reported **0 → 1 → 0** instances after load, manual attach and detach. Only the FAT16 data volume `\Device\HarddiskVolume2` had `InstanceSampleR2 Instance` (`385742`).
After unload the filter list was empty and both volumes remained visible. `ReadInstance.exe` matched 43/43 ISR2 events (`state=current`, `overflow=0`, `result=MATCH`). References acquired/released: 12/12.

- KEEP conflicted at #11 (`0xC01C0002`) and returned a reference to ID 1. After REPLACE installed ID 2 (#12), held references still yielded ID 1 (#15, #17). Cleanup followed at #18.
- `FltDeleteInstanceContext` removed ID 2 (#22). Get returned `0xC0000225` (#23), but the reference from Delete still yielded ID 2 (#25) before cleanup (#26).
- Inside `InstanceTeardownComplete`, `FltGetInstanceContext` still returned ID 3 (#39) and `FltReleaseContext` returned at #40. The trace does not mark the callback's return.
  Cleanup of ID 3 (#41) preceded `FilterUnload` (#42). `FltUnregisterFilter` returned at #43.

The host recorded 38 `call`/`done` pairs. Of 38 guest exits, 36 were 0 and two were 1 (pre-install `nokey` and `nosys`).
The guest shut down cleanly (Worker `19743:18508`); 9/9 installed system files matched the media. After VM removal (VMMS `7048:13003`), no VM, CIM or storage references remained.

**First PAIR203 VM (STOP).** The host's foreground check against `reg-01` failed at step 15 (`config`, exit 1). `ContextPairR3` was installed but never loaded.
None of the eight `Inspect` frames were saved. The 12 later captures cannot establish the cause.
The host saved, exported and unregistered the VM (VMMS `7059:13003`). The final check found no VM, CIM, Worker or storage references.

**PAIR (`ContextPairR3`, instance `Flags=1`).** Each run below used a separate clean copy of layer 70 (AMD64 Debug, Native ON).
Both tested only restricted passive registrations (no I/O callbacks). The packages shared the INF and `ReadPair.exe` but had different SYS and CAT files.

| Case | `FLT_REGISTRATION` | VM | Worker PID | Debug boot | SYS / CAT SHA-256 prefixes | Clean shutdown (Worker) / removal (VMMS), record:event |
|---|---|---|---:|---|---|---|
| PAIR200 | 2.00 (88 B) | `b3f4033a-175a-4421-b537-dd46ca44c5d6` | 27684 | `134418255059843750` | `1aebad07` / `cc2c8348` | `19752:18508` / `7053:13003` |
| PAIR203 (new VM) | 2.03 (112 B) | `0ea07f91-b7e7-4262-895d-0d25cd8d4f9b` | 29876 | `134418362619218750` | `b6196aa8` / `3ffe2f6f` | `19772:18508` / `7064:13003` |

In each run, `fltmc` reported **0 → 1 → 0** instances after load, manual attach and detach.
Only `\Device\HarddiskVolume2` (FAT16) had `ContextPairR3 Instance` (`385763`). After unload, `fltmc` listed both volumes and no filters.
`ReadPair.exe` matched 29/29 events in each CPR3 record (736 B, `state=current`, `overflow=0`, `result=MATCH`). All events were at `PASSIVE_LEVEL`.

- Setup installed both contexts with KEEP (#6–7, no `OldContext` requested) and released both allocation references (#10–11).
- `FltGetContexts` returned both payloads intact (instance: 8 B fixed; volume: 21 B variable) in Setup (#8), Query (#14), Start (#21) and Complete (#24).
  The driver had already filled both payloads, so these reads cannot show their initial contents.
  Only #8 compared the pointers with the original allocations. Both matched (`same_alloc=0x03`); later zeros mean no comparison.
- Four batches borrowed eight references. Each `FltReleaseContexts` call cleared both result slots (`0x03 → 0x00`). `cleared=8` counts slots, not cleanups.
- In Query, Top and Bottom each returned the current instance pointer (#16–17). The driver called `FltObjectDereference` once per result.
  Upper and Lower both returned `0x8000001A` with NULL pointers (#18–19). PAIR did not compare altitudes.
- #25 marks the return of `FltReleaseContexts` inside `InstanceTeardownComplete`. The trace does not mark the callback's return.
  Instance cleanup ran once (#26). When `FilterUnload` began (#27), the volume cleanup count was still zero.
  Volume cleanup ran once (#28) before `FltUnregisterFilter` returned (#29).

This order is consistent with the static Windows analysis. Neither run called `FltGetVolumeContext` after detach.

Each host receipt covers 22 original TXT files (39,391 B) and two screenshots. All nine installed system files matched the media in both runs.
Guest exits per run: 34 × 0 and 2 × 1 (pre-install `nokey` and `nosys`).

## Layer 51 — historical guests

MSVC AMD64 Debug, Native ON, tree `c8df66c1038a7585efa2f3fd1037edf01e40dc99`. Fresh OEM Setup: 7/7 installed hashes matched the media.
BootCD ISO SHA-256 `5e7631dcac3bf5f8e040f7d4ecc652a094bf02cb53cfa396ff7acfe274385bb1`.
Same unsigned `NullFilter.sys` from Microsoft's unmodified source, SHA-256 `4336bce5385d2565a2e3987b993bd43a831fb58f411c3bba8bd3c0d8d4d2af7d`.

- **Original INF (`Flags=1`).** VM `12806866-9766-4360-ba79-2fd3fa6cab7c`, boot `134417949329843750`.
  One FAT32 volume. FltMgr listed NullFilter with zero instances while SCM reported `STOPPED` (`WIN32_EXIT_CODE=1077`). Unload cleared the list.
- **AUTO (`Flags=0`).** VM `0f004dae-f3a9-4533-8bd8-043202f40298`, boot `134417972879843750`.
  Two disks, FAT32 and FAT16. **0 → 2 → 0** instances. FltLib confirmed one automatic `Null Instance` at `370020` per volume after a single load.
  After unload both volumes stayed published. `FilterInstanceCreate` returned `0x801F0013` on each (filter absent).

Different guests and disk counts prevent isolating `Flags`. The old `fltmc filters` reported failure (`0x80070103`) on empty lists but exited 0.
`load` and `unload` exited 0. Neither exit codes nor later queries reveal the original `FilterLoad` or `FilterUnload` HRESULT. Even a failed load could exit 0.
