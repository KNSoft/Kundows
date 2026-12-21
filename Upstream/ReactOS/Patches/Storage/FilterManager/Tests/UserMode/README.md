# Public FltLib probe

**Use `CheckCursor.py` only with layer 70:** it expects `LIMIT` for both Standard enumeration and named queries. If the target supports `FilterAggregateStandardInformation`, use the [Standard probe](Standard/README.md) instead.

See [Filter queries](../../Analysis/FilterQuery.md) for the record layouts and Windows probe results.

From a matching x64 or x86 Native Tools prompt, `Build.cmd <new-output-directory>` builds [FltUserProbe.c](FltUserProbe.c) with SDK headers. Run the EXE alone in an empty test directory so `loaded=` identifies the installed DLL. In `cmd`, `set KUNDOWS_FLT_SCOPE=filters` selects the focused scans, named query, 255/256 boundary and independent retry control. Clear the variable for the full probe. `0` means the selected comparisons completed, `1` means a failure, and `2` means incomplete coverage without failures. Inspect `LIMIT`, `SUMMARY`, returned counts and actual rows, not just the exit code. This probe does not request a real driver load or unload.

The [045-only regression](../../Analysis/FltLibStatus.md) tested the client with simulated I/O before 050. In this checkpoint the [status fixture](StatusHost.c) tests the combined client: its last two cases go through the public functions from 050. See the [RC2 runner instructions](../RC2/README.md). The installed-image five-group test and the separate failing full-scope run are recorded in [RC2Guest.md](../../Analysis/RC2Guest.md).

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
