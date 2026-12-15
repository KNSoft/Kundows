# UNLOAD: veto, accepted unregister and same-name reload

[Build.cmd](Build.cmd) and [Pack.py](Pack.py) build both serial fixtures using the in-tree WDK client and public probe. Follow the [RC2 instructions](../RC2/README.md) for the stock BootCD, media and identity checks. Keep the host-generated `UNID.TXT` for scoring. The historical receipt identifies the earlier approved media, not any newly assembled CD.

[RunUn.cmd](RunUn.cmd) targets only `QAUNMINI` in the test guest. It starts from an empty mini inventory and runs the installed `fltmc.exe unload QAUNMINI`. [VetoMini.c](VetoMini.c) records the callback flags, count and return from unregister in its own service key. The first optional request returns `801F0010` and leaves the service running and freshly queryable. The second allows unregister; a fresh search is empty. Reload uses the same service and SYS; the final SCM stop has the mandatory flag. A successful status query or a zero CLI exit alone proves none of these transitions.

[CheckUnload.py](CheckUnload.py) correlates the public result, state, fresh Full and named queries, callback witnesses and cleanup. The [five historical guest scores](../../Analysis/RC2Guest.md) were serial. These calls are not a test of a concurrent STOP. [TestScore.py](TestScore.py) runs offline negative controls on the checker. If interrupted, keep logs and use the runner's `UNDO` mode with the same installer hash and fixture, or revert the private guest.

## RELOAD: NullFilter with zero instances

Use a fresh, isolated Kundows x64 Debug guest for one boot, separate from `QAUNMINI`. Follow the external `VerificationKitR4/README.md` for checksums and two-disk preparation only. Paths within the kit are relative to `VerificationKitR4/`. Stage `shared/GuestId.exe`, `shared/R2Sum.exe`, `optional/ControlRun.exe` and only the original Microsoft NullFilter package (`MANUAL/`) in `C:\Q01`. Skip MANUAL attach, probe and detach.

In guest `cmd`, run `cd /d C:\Q01`. Enter each command separately. Immediately follow each tool with `echo %ERRORLEVEL%` on a **new line**. Keep actual exits and console output; stop on any mismatch or reboot prompt.

**Before installation**, run `GuestId.exe /marker > before.txt` once. Use the kit's three R2Sum checks on it. Verify MP hashes, mounted FastFAT system (FAT32) and data (FAT16) disks, NT names, serials, `KW-070.TXT` and no NullFilter module.

Run `set "FM=%SystemRoot%\System32\fltmc.exe"` and verify `echo %FM%`. Require the NullFilter service key and installed SYS both missing (`reg.exe query` and `dir` each exit 1, not access denied). The first `sc.exe query FltMgr` must show exactly one service, `FltMgr`, and one state, `1 STOPPED`. Install the original INF once:

```bat
start /wait %SystemRoot%\System32\rundll32.exe setupapi.dll,InstallHinfSection DefaultInstall.NTamd64 132 %CD%\MANUAL\nullFilter.inf
fc.exe /b %CD%\MANUAL\nullFilter.sys %SystemRoot%\System32\drivers\NullFilter.sys
sc.exe qc NullFilter > qc.txt
reg.exe query HKLM\SYSTEM\CurrentControlSet\Services\NullFilter /s > reg.txt
sc.exe query FltMgr
```

Require identical SYS bytes, only dependency `FltMgr` and default `Null Instance` at `370020`, `Flags=1`. Use the **post-install** query: proceed on `RUNNING`; only if `STOPPED` and authorized, run `sc.exe start FltMgr`, then `sc.exe query FltMgr` and require `RUNNING`. Stop on any other state.

Check `"%FM%" volumes > volumes.txt` and `ControlRun.exe volumes > xvols.txt` for exactly those two volumes and the x64 system FltLib. Set `V` to the data volume's full NT name. Changes require write access and an enabled `SeLoadDriverPrivilege`. `whoami.exe /priv > priv.txt` checks only that the privilege is present (`Enabled` or `Disabled`); `fltmc` requests enablement for changes.

### Six phases

Resume at `c0`. Run each change once, unredirected, then collect tags left to right. Verify each phase before continuing. Expect exit 1 for `n0`, `dup`, `n3` and `n5`, 0 for all other table entries.

| Phase | Change tag | Exact command | Snapshot tags in order | NullFilter |
|---|---|---|---|---|
| 0 | - | - | `before` (already saved), `c0 x0 n0` | absent |
| 1 | `load` | `"%FM%" load NullFilter` | `c1 f1 x1 m1` | present |
| 2 | `dup` | `"%FM%" load NullFilter` | `c2 f2 x2 m2` | present |
| 3 | `unload1` | `"%FM%" unload NullFilter` | `c3 x3 n3 m3` | absent |
| 4 | `load2` | `"%FM%" load NullFilter` | `c4 f4 x4 n4 m4` | present |
| 5 | `unload` | `"%FM%" unload NullFilter` | `c5 x5 n5 end` | absent |

Use only the listed tags. Replace `N` with the phase number and `TAG` with `m1` through `m4` or `end`.

```bat
"%FM%" filters > cN.txt
"%FM%" instances -f NullFilter > fN.txt
ControlRun.exe filters > xN.txt
ControlRun.exe filter NullFilter > nN.txt
GuestId.exe /marker > TAG.txt
```

Between `n5` and `end`, require no instances from `"%FM%" instances -v "%V%" > v51.txt` and the same two volumes from `"%FM%" volumes > postvol.txt` and `ControlRun.exe volumes > xpost.txt`.

- **Absent:** `c` says `No filters found`; `x` reports FilterFindFirst `0x80070103` (0 bytes); `n` reports FilterCreate `0x801F0013`.
- **Present:** `c` lists only `NullFilter 0 0` (instances, frame); `f` says `No instances found`. `x`: one 34-byte FilterFullInformation record, Next `0x80070103`, successful close. `n4`: successful Create, GetInformation (same Full record) and Close.
- **GuestId:** same `boot`, strictly increasing `now`, same disks, marker and MP hashes, full module table through `END`. Expect one `NullFilter.sys` only in `m1`, `m2`, `m4` and one `fltmgr.sys` throughout except possibly `before`.

### Offline check

After shutdown, work in an **external evidence directory**. All paths below are relative to it. Copy [CheckReload.py](CheckReload.py) there and the **25** original snapshot files to `Q01/<tag>.txt` (printable ASCII, CRLF through the last line, verbatim ControlRun JSONL). Keep setup and extra volume checks separately.

Write UTF-8 `rows.json` from actual observations only. Set `case` to `RELOAD`. Map all 25 log tags and five change tags to **30 integer exits** in `exits`. For each change, record the literal unexpanded `command`, matching `actual` exit and ordered `console` lines (omit prompts, echoes, line endings and exit reports). Expect `[]` except for `dup`. Single-entry format example, **not a measurement**:

```json
{"case":"RELOAD","exits":{"dup":1},"changes":{"dup":{
  "command":"\"%FM%\" load NullFilter","actual":1,
  "console":["Failed to load the filter (0x80070420)","An instance of the service is already running."]}}}
```

Run `python -IB CheckReload.py Q01 rows.json`. The checker tests the 25 snapshot files, 30 required recorded exit codes and five change records for consistency only. The procedure requires `"case":"RELOAD"`, but the checker accepts an omitted `case` and extra integer entries in `exits`. It does not authenticate evidence (including commands and exits), separate console streams or verify setup, disks, the marker, MP hashes or in-memory hashes. A pass cannot prove continuity between samples, object identity or reclamation, callback behavior or concurrent unload safety.
