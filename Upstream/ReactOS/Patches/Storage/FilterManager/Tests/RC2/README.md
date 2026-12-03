# RC2: repeat the five serial checks

> For the seven-layer receipt, `VerifySource.py`, and historical guest procedure, use an independent checkout at `d4a4a07cdc4318dd4a8301e824de51276739fe45`. Do not run this identity check against the current eleven-layer tree. The source-bound host runners can also be used on a matching later build.

[Historical results](../../Analysis/RC2Guest.md) · [historical receipt](rc2-media.json) · [seven patch hashes](seven-hashes.json).

## Source and host tests

Use the [issue build instructions](../../README.md#reproduce) on a clean checkout. Run `VerifySource.py` on the applied default amd64/i386 tree. For the host cases use an x64 Native Tools prompt with CMake and Ninja on `PATH`, the matching SDK/WDK, RosBE and Python 3.10+. These commands use the real compiled modules and their generated headers; run them from the Kundows root:

```bat
set "T=%CD%\Upstream\ReactOS\Patches\Storage\FilterManager\Tests"
set "S=%CD%\Upstream\ReactOS\Source"
set "B=%CD%\OutDir\FltRC2-Ninja"
call "%T%\UserMode\BuildModule.cmd" "%S%" "%B%"
cmake --build "%B%" --target fltmgr fltmc libmsvcrt
call "%T%\Lifecycle\Run.cmd" --source "%S%"
python -B "%T%\Lifecycle\RunInterface.py" "%B%"
python -B "%T%\Aggregate\RunHost.py" "%B%"
python -B "%T%\UserMode\RunStatus.py" "%B%"
```

The status fixture here tests the combined DLL including `management.c`. The independent 045-only version remains in commit `0fd4cced9fe92537a973d6cbbea57d337a4fe3c9`. The seven-layer aggregate runner supplies the legacy inventory and includes the management regressions. Running a prefix-only query test against this tree would omit that dependency.

## Build the three data CDs

Use an x64 VS/WDK prompt; the historical probe and fixture builds used toolset `14.51.36231` and kit `10.0.26100.0`. Set `ISO` to your **new** installed-test BootCD path and `MKISO` to your built `mkisofs.exe`. Put `7z.exe` and ISO-capable `tar.exe` on `PATH` (or pass `--sevenzip` / `--tar` explicitly). Use fresh output directories:

```bat
set "O=%CD%\OutDir\RC2-fixtures"
set "C=%CD%\OutDir\RC2-control"
call "%T%\UnloadGuest\Build.cmd" "%O%"
python -B "%T%\UnloadGuest\Pack.py" --out "%O%" --mkisofs "%MKISO%"
cl /nologo /TC /W4 /WX /O1 /Oi /GS- /Zl /D_WIN32_WINNT=0x0600 /DNTDDI_VERSION=0x06000000 /Fo"%O%\cursor.obj" /Fe"%O%\cursor.exe" "%T%\VM\FullCursor.c" /link /nodefaultlib /entry:entry /subsystem:console,5.02 /incremental:no /Brepro kernel32.lib user32.lib fltLib.lib
python -B "%T%\RC2\MakeControlMedia.py" --installer "%ISO%" --fixtures "%O%" --cursor "%O%\cursor.exe" --mkisofs "%MKISO%" --out "%C%"
```

The outputs are `fixture-rc2.iso` (AGG + UNLOAD) in `O`, `first.iso`, `pair.iso` and `expected.json` in `C`. The control packer extracts the reference SYS, UP/MP kernels and CAB DLL/CLI from the **supplied installation ISO**, binds its hash into both CDs and checks their members by reading them back. References are for comparison only. Use `expected.json` and the fixture IDs in the new seed for a new run. The checked-in hashes identify the **historical run**. The AGG/UNLOAD fixture C inputs match their source receipt. `BuildMini.cmd` is the reviewed lifecycle revision (its hash differs from the earlier media build helper); FullCursor retains the same probe body with the repository license header. A fresh replay of the packaging commands recovered the historic system reference hashes from the original BootCD; it did not reproduce byte-identical QA media.

## Guest and evidence collection

Use a new isolated English amd64 Hyper-V Gen 1 guest, one blank disk, 1 vCPU and 1 GiB. Perform ordinary Setup to `C:\ReactOS` on FAT32, eject the BootCD and boot from the system disk. Give the run a newly generated name of the form `Kundows-FltQA-ROS-` + 12 lowercase hex digits. Keep an owner JSON with `Name` and `InstallerSHA256` for scoring. Record stdout **and** the exit code of each batch immediately. Use the current CD drive letter below.

| Stage | In the guest | What must be observed |
|---|---|---|
| FIRST | From the FIRST CD, `D:\FIRST.CMD <run-name>`; shut down normally and take a read-only first pull **before starting FltMgr**. | Installed files and probes match this run; type 2, start 3, `STOPPED`. |
| PAIR | Boot the same installation, mount PAIR, run `D:\VERIFY.CMD`, then `D:\PAIR.CMD CANDIDATE`. | Two distinct filters; short Next and retry on the same handle agree with the control. Stop, reload and removal change fresh results. |
| LENGTH | With the two minis stopped, `D:\LENGTH.CMD` from PAIR. | 255/256-unit missing names yield `801F0013`/`80070057`, invalid handles, in both the earlier pair and the new empty-baseline capture. |
| AGG | Mount the fixture CD. Run `D:\AGG\RUNAGG.CMD CANDIDATE <installer-sha256>`. | Basic adds a legacy peer alongside the two minis; Full does not. A new scan after peer stop omits it. |
| UNLOAD | After AGG cleanup, `D:\UNLOAD\RUNUN.CMD CANDIDATE <installer-sha256>`. Shut down and take a **separate** final pull. | Public optional veto with continued visibility; accepted unregister, same-name reload and mandatory stop. |

Run only on the empty fixture baseline. See the [AGG](../Aggregate/Guest/README.md) and [UNLOAD](../UnloadGuest/README.md) guards and cleanup. PAIR intentionally leaves its two demand-start fixture services stopped. Restore or discard the test guest after preserving the results. No third-party client is needed.

For each pull copy the guest's `C:\FLTQA` text and `.rc` files from the stopped private disk, with an `installed.json` array of `{Path, Present, Machine, SHA256}` measured from that system disk. Paths and allowed hashes are given by the run's `installed_expected`; `Machine` is `0x8664`. Keep the first and final pulls separate. [Get-RosLogs.ps1](../ReactOSGuest/Get-RosLogs.ps1) does this for a stopped single private disk, using an owner manifest with VM `Id`, `Name`, `VHD`, `Dir` and `InstallerSHA256`. With checkpoints use an equivalent read-only pull of the verified active child, not the parent alone. The run name and installer hash in `RUNID.TXT` must match on both pulls. Keep raw guest logs and machine-specific owner files local.

Set `FIRSTPULL`, `FINALPULL`, `OWNER` and `H` to the two pulls, the owner JSON path and the installation ISO's SHA-256. From the host:

```bat
python -B "%T%\RC2\rc2check.py" first "%FIRSTPULL%" "%OWNER%" --manifest "%C%\expected.json"
python -B "%T%\ReactOSGuest\CheckPair.py" "%FINALPULL%"
python -B "%T%\RC2\rc2check.py" lengths "%FINALPULL%" "%OWNER%" --manifest "%C%\expected.json"
python -B "%T%\Aggregate\Guest\CheckAgg.py" "%FINALPULL%" %H% "%O%\seed\AGG\AGGID.TXT"
python -B "%T%\UnloadGuest\CheckUnload.py" "%FINALPULL%" %H% "%O%\seed\UNLOAD\UNID.TXT"
```

For historical pulls, omit `--manifest` to use the checked-in RC2 receipt, and use the checked-in `AGGID.TXT` and `UNID.TXT`. Inspect `pair-all.rc` and the full `SUMMARY` separately: five exit-zero serial **scores** did not make that full probe pass.
