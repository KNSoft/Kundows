# OEM first install and public Filter Manager checks

[Recorded x64 Debug BIOS result and file hashes](../../../Analysis/OrdinaryOemGuest.md). Use a clean checkout and its normal `Configure.cmd x64 Debug`, `Build.cmd x64 Debug -OEM=Kundows`, `MakeISO.cmd x64 Debug` workflow. Record the actual ISO SHA-256 and the linked images for each new build.

1. Start Text Mode Setup on a single new independent RAW disk with zero partitions. Use the default `\Kundows` directory. Eject the installer at the first reboot; complete graphical Setup and boot to the desktop from the disk.
2. **Before attaching QA tools, running FltMC or starting FltMgr**, record `%SystemRoot%`, `sc qc FltMgr`, `sc query FltMgr`, and `dir %SystemRoot%\system32\drivers\fltmgr.sys`. The initial checks are `C:\Kundows`, Type 2, Start 3 and `STATE 1 STOPPED`. Keep the command output and individual exit codes. After shutdown, take a read-only first capture: compare the five installed production files with this build, resolving the kernel against the MP image; compare the HAL separately. In the offline `SYSTEM` hive, follow `Select\Current` to `ControlSetNNN\Services\FltMgr` and verify `Type`, `Start` and `ImagePath`.
3. Build only the QA files on the host. From an x64 MSVC prompt with SDK/WDK 22621, pass **this OEM build's** `libfltmgr.lib` and a new output directory:

   ```bat
   python -B Build.py "%OEM_FLTMGR_LIB%" "%QA_OUT%"
   ```

   [Build.py](Build.py) uses [IrqlMini.c](../IrqlMini.c) with only the test product-name literal changed in a private copy of its guard. The [read-only probe](OemProbe.c) uses the installed FltLib by absolute path. Supply `RegPassive.sys` and `OEMPROBE.EXE` on a non-bootable QA medium after the first capture.

4. Boot the same installation. From `tasklist` set `OEMSCMPID` to the current `services.exe` PID. Run `OEMPROBE.EXE boot`, then `sc start FltMgr`, `sc query FltMgr` and `OEMPROBE.EXE before`. Expect the manager `RUNNING` and a fresh empty enumeration. Confirm that the `RegPassive` service and driver file do not exist. Copy the QA mini to `%SystemRoot%\system32\drivers` and configure it:

   ```bat
   sc create RegPassive type= filesys start= demand depend= FltMgr group= "FSFilter Activity Monitor" binPath= "system32\drivers\RegPassive.sys"
   set "I=HKLM\SYSTEM\CurrentControlSet\Services\RegPassive\Instances"
   reg add "%I%" /v DefaultInstance /t REG_SZ /d Selected
   reg add "%I%\Selected" /v Altitude /t REG_SZ /d 0123456.8110
   reg add "%I%\Selected" /v Flags /t REG_DWORD /d 1
   ```

5. Save stdout and the immediate exit code for each command. Compare the actual public results:

   | Stage | Commands and expected observations |
   |---|---|
   | Live | `sc start RegPassive`, `sc query RegPassive`, `OEMPROBE.EXE live`, `%SystemRoot%\system32\fltmc.exe filters`. Expect `RUNNING`; named and enumerated rows both `RegPassive / 0123456.8110 / 0 / 0`; the CLI also lists the mini. |
   | Volume | `OEMPROBE.EXE dos`: `C:\` and the path obtained independently from `QueryDosDeviceW(L"C:", …)` must both return `S_OK`, `C:`. |
   | Stopped | `sc stop RegPassive`, `sc query RegPassive`, `OEMPROBE.EXE after`, system `fltmc.exe filters`. Expect `STOPPED`, no mini in the loaded module list, fresh named `801F0013` with an invalid handle, empty `80070103` enumeration, and no CLI row. |
   | Cleanup | `sc delete RegPassive`, `sc qc RegPassive`, `sc query FltMgr`. Verify deletion, service not found (`1060`), manager still `RUNNING`. Compare the production files in the final read-only capture with the first one. |

**Verify the archived result.** With Python 3.11+, the original ISO and the two read-only captures (each containing `Kundows/` and `OEMQA/`), run:

```bat
python -B Check.py "%ISO%" "%FIRST_PULL%" "%AFTER_PULL%"
```

[Check.py](Check.py) checks the recorded media and installed identities, initial state, public rows, DOS names, CLI output and separate cleanup. It also checks the original wrapper's **exit 21**: its negative `find` returned 0 with only a file heading. For a fresh run, use the stepwise results above; do not treat a search exit code as proof of a missing filter.
