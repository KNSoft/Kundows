# Public FltLib probe

**Use `CheckCursor.py` only with layer 70:** it expects `LIMIT` for both Standard enumeration and named queries. If the target supports `FilterAggregateStandardInformation`, use the [Standard probe](Standard/README.md) instead.

See [Filter queries](../../Analysis/FilterQuery.md) for the record layouts and Windows probe results.

From a matching x64 or x86 Native Tools prompt, `Build.cmd <new-output-directory>` builds [FltUserProbe.c](FltUserProbe.c) with SDK headers. Run the EXE alone in an empty test directory so `loaded=` identifies the installed DLL. In `cmd`, `set KUNDOWS_FLT_SCOPE=filters` selects the focused scans, named query, 255/256 boundary and independent retry control. Clear the variable for the full probe. `0` means the selected comparisons completed, `1` means a failure, and `2` means incomplete coverage without failures. Inspect `LIMIT`, `SUMMARY`, returned counts and actual rows, not just the exit code. This probe does not request a real driver load or unload.

The [045-only regression](../../Analysis/FltLibStatus.md) tested the client with simulated I/O before 050. In this checkpoint the [status fixture](StatusHost.c) tests the combined client: its last two cases go through the public functions from 050. See the [RC2 runner instructions](../RC2/README.md). The installed-image five-group test and the separate failing full-scope run are recorded in [RC2Guest.md](../../Analysis/RC2Guest.md).

## 076: `FilterInstanceFindFirst` with a missing filter name

Use the system FltLib and confirm that `KundowsMissing76a343` is not loaded. For each target (x86 and x64), copy [Missing.c](Missing.c) to a separate empty directory and run these commands there in the matching MSVC 14.52.37025 Native Tools prompt with Windows SDK 10.0.22621.0:

```cmd
cl /nologo /TC /W4 /WX /O1 /Oi /GS- /Zl /D_WIN32_WINNT=0x0601 /DNTDDI_VERSION=0x06010000 /FoMissing.obj /FeMissing.exe Missing.c ^
  /link /nodefaultlib /entry:entry /subsystem:console,5.02 /incremental:no /Brepro kernel32.lib fltLib.lib
Missing.exe
echo %ERRORLEVEL%
```

Both Windows runs met the pass criteria: exit code `0` and, for each class (`0`, `1`, `2`), `hr=0x801F0013`, `bytes=0xDEADBEEF`, `INVALID_HANDLE_VALUE` (`0xFFFFFFFF` on x86, `0xFFFFFFFFFFFFFFFF` on x64), `unchanged=1` (all 4096 bytes still `0xA5`) and `rc=0`.
This public API check covers only the missing-name case for layer 076. Neither run used a Kundows guest.

## 083: `FilterVolumeFindNext` retry and end of enumeration

Use the system FltLib. For each target (x86 and x64), copy both sources to a fresh directory and run these commands there in the matching MSVC 14.52.37025 Native Tools prompt with WDK 10.0.22621.0 headers and user-mode libraries:

```cmd
cl /nologo /TC /W4 /WX /O1 /Oi /GS- /Zl /D_WIN32_WINNT=0x0601 /DNTDDI_VERSION=0x06010000 /FoVolume.obj /FeVolume.exe Volume.c ^
  /link /nodefaultlib /entry:entry /subsystem:console,5.02 /incremental:no /Brepro kernel32.lib fltLib.lib
Volume.exe
echo %ERRORLEVEL%
cl /nologo /TC /W4 /WX /O1 /Oi /GS- /Zl /D_WIN32_WINNT=0x0601 /DNTDDI_VERSION=0x06010000 /FoEnd.obj /FeEnd.exe End.c ^
  /link /nodefaultlib /entry:entry /subsystem:console,5.02 /incremental:no /Brepro kernel32.lib fltLib.lib
End.exe
echo %ERRORLEVEL%
```

All four Windows runs exited `0`. They tested only the public FltLib API. None ran in a Kundows guest. See each C source for the exact exit criteria. Treat measured sizes and counts as specific to these runs.

- [Volume.c](Volume.c) requires the first two rows to remain stable in both Basic and Standard and to have distinct, nonempty names. Exit `0` means the reference and retry checks passed in both directions: a one-byte-short `Next` reported `0x8007007A` and the required size, then an exact-size retry in the other class on the same handle matched the second reference row.
- [End.c](End.c) needs a successful `First` and EOF within 4096 `Next` calls per class. Exit `0` means both classes reached `Next=0x80070103` with intact guards and successful closes. **Check the EOF byte count and buffer separately in stdout.** Neither determines the exit code. Both runs showed `bytesIn=0xDEADBEEF bytes=0x00000000 changed=1 bufferUnchanged=1` for each class.

## `FilterFindNext`: short-buffer retry on the same handle

The short-buffer test covers Full and AggregateBasic. Only Full has an independent control cursor. The original five results stand: the `MANUAL` probe exited 2. Standard enumeration and named query remain `LIMIT`s.

On a separate, quiet layer 70 install at `C:\Kundows` (English x64 Debug, Native ON), install both `Flags=1` samples using the development kit's original INFs. Confirm that `FltMgr` is `RUNNING`, then proceed in order:

1. Load `NullFilter` (`VerificationKitR4/MANUAL`) and attach `Null Instance` to the FAT16 data volume.
2. Load `InstanceSampleR2` (`VerificationKitR4/INSTANCE`, altitude 385742, zero instances). Keep both registrations fixed.

Run the x64 probe with the system FltLib and no private DLL in the working directory. Enter each line separately in `cmd`. Check that all three `fltmc` queries below exit 0.

```cmd
"%SystemRoot%\System32\fltmc.exe" instances -f NullFilter > instances.txt
echo %ERRORLEVEL%
```

First verify the sole row in `instances.txt`: `Null Instance` at `370020` on the actual FAT16 data volume. Retain this table separately.

```cmd
"%SystemRoot%\System32\fltmc.exe" filters > before-filters.txt
echo %ERRORLEVEL%
set "KUNDOWS_FLT_SCOPE=filters"
FltUserProbe.exe > probe.txt
set "rc=%ERRORLEVEL%"
echo %rc%
set "KUNDOWS_FLT_SCOPE="
"%SystemRoot%\System32\fltmc.exe" filters > after-filters.txt
echo %ERRORLEVEL%
```

Record the probe's `%rc%` and confirm identical filter lists. Unload `InstanceSampleR2`, detach `Null Instance`, then unload `NullFilter`.

From `Tests/UserMode` in a full topic checkout, run [CheckCursor.py](CheckCursor.py) with Python 3.10+ and [CheckAgg.py](../Aggregate/Guest/CheckAgg.py). Keep the three distinct logs outside the checkout. Replace `RC` with the recorded probe exit code. The offline check cannot verify the target volume or capture process exits.

```cmd
python -IB CheckCursor.py X:\logs\probe.txt RC X:\logs\before-filters.txt X:\logs\after-filters.txt
```
