# Filter Manager: a short Next on two independent searches

On the Windows reference guest, giving `FilterFindNext` 21 bytes for a 22-byte record reported the required length. Retrying on the **same handle** returned the same second filter as an independent control search. On the pre-fix ReactOS guest, even a 65,536-byte buffer did not get past First: the installed library returned `E_NOTIMPL`.

## Reference installations

| | Windows reference | Pre-fix ReactOS comparison |
|---|---|---|
| Running system | Installed Windows 11 Enterprise 26H2 x64, OS build `10.0.26300.9457`, normal boot | Installed amd64 Debug, `0.4.17-dev-1387-g4fbbefd`, reports `5.2.3790` SP2; build label names MSVC `19.51.36263.0`, consistent with [the upstream pin][pin] |
| File evidence | Fixed PE versions: kernel `10.0.26100.9457`, `fltmgr.sys` `10.0.26100.9278`, native `fltlib.dll` `10.0.26100.1150`, `fltmc.exe` `10.0.26100.1882` | `fltlib.dll` and `fltmc.exe` present and matched the install media; `fltmgr.sys` was on the ISO but missing at the installed service image path |
| `sc.exe query fltmgr` / `qc fltmgr` | `RUNNING`, `BOOT_START` | `STOPPED` (Win32 exit `1077`), `DEMAND_START` |

The Windows guest driver SHA-256 was `33fe4804a039e5d52c53a3a656ebf6aa1ea767e955ca7ff1643e8ac55c2c7a09`; the two [static IDA inputs](KernelReference.md) are from a different revision. The pre-fix ReactOS install ISO was `2bffbc71fc69e84ccd1fc0c38e0150c44f2aa4709848de3bf6fb26f839508bc8` (SHA-256). This was a stock-library comparison on an existing installation, distinct from the [fresh-install copy check](Installation.md).

## Observed public calls

The x64 [FullCursor probe](../Tests/VM/FullCursor.c) uses [`FilterFindFirst`][first], [`FilterFindNext`][next] and [`FilterFindClose`][close] with `FilterFullInformation`. Sizes in the table are **decimal bytes**. The test token had effective Administrators membership. For each successful row the counted name fit the returned bytes, frame was `0` and `NextEntryOffset` was `0`.

| Call | Offered | HRESULT | Returned | Name / instances |
|---|---:|---|---:|---|
| Control First | 65,536 | `S_OK` | 28 | `bindflt` / 0 |
| Trial First, sized from the control | 28 | `S_OK` | 28 | `bindflt` / 0 |
| Control Next | 65,536 | `S_OK` | 22 | `UCPD` / 4 |
| Trial Next, one byte short | 21 | `0x8007007A` | 22 | no row |
| Trial Next, retry on that handle | 22 | `S_OK` | 22 | `UCPD` / 4 |
| Control Next; trial Next after retry | 65,536 each | `S_OK` each | 30 each | `WdFilter` / 4 on both |

Both closes returned `S_OK`. Thus a short Next did not consume this row, and advancing one search did not advance the other. This is a stable-membership observation, not a snapshot guarantee across loads or unloads. In a separate run SDK CDB `10.0.28000.3231` inspected **the probe's own process** noninvasively, with its PDB and [Microsoft public symbols][symbols] for FltLib. During the optional post-First wait, the caller's buffer contained `bindflt`, name length 14, instance count 0 and total length 28. This read was after the call, not inside the kernel.

Two controls stopped at First. On Windows with a restricted token (effective Administrators membership **0**, `TokenElevation` still **1**), the result was `0x80070005` (access denied). On ReactOS with effective Administrators membership **1** it was `0x80004001` (`E_NOTIMPL`). Each offered 65,536 bytes; the pre-filled byte count `0xFEEDFACE` was untouched on both failures. Neither run reached Next or Close. At the pin [`FilterFindFirst` is a user-mode stub][stub]; the latter result does not establish what a loaded manager would have returned.

SHA-256 of the captured cursor stdout (original CRLF): Windows authorized `ceb8ae13deecba51c3f4390d551bb23e8bff9642350a855c1ec42142f0f3dda3`; Windows restricted `7080e5aa8ed4fa974f92fd9f012d6cd77cdb12decf0cb3a1900a8647f9ea519d`; pre-fix ReactOS `721be09f53ba0309473abaf073211470491a4b869f32a72be9ff3689a8bda73b`. All three processes exited `0`: the program records calls, it does not score them.

## What the system commands measured

* On Windows the authorized `fltmc filters`, `volumes` and `instances` returned **14 registered filters, 6 volumes and 24 instances**, respectively. `bindflt` was listed despite having no instances. Scoping `instances` to `FileInfo` returned four rows; scoping it to the system drive returned seven. All five commands exited `0`. These populations have different meanings.
* With the Windows restricted token, `filters`, `volumes` and `instances` all **printed** `0x80070005`. Their process exit codes, in that order, were **1, 0, 0**. SCM query remained readable.
* On ReactOS `fltmc filters` and `volumes` each printed a listing failure (`0x80004001`) and exited `0`. `instances` printed only CRLF and exited `0`: the [pin's CLI][cli] has no such command. A blank line is not evidence of an empty instance enumeration.

## Reproduce

Start in the checkout root in an **x64 Native Tools Command Prompt** with MSVC and the Windows SDK. Build in a new empty directory. The probe uses SDK declarations and import libraries only; it needs no ReactOS build.

```bat
set "SRC=%CD%\Upstream\ReactOS\Patches\Storage\FilterManager\Tests\VM\FullCursor.c"
set "OUT=%TEMP%\FullCursor-%RANDOM%-%RANDOM%"
mkdir "%OUT%"
cl /nologo /TC /W4 /Od /GS /Z7 /D_WIN32_WINNT=0x0601 /Fo"%OUT%\FullCursor.obj" /Fe"%OUT%\FullCursor.exe" "%SRC%" ^
  /link /entry:entry /nodefaultlib /subsystem:console,5.02 /debug:full /incremental:no /pdbaltpath:FullCursor.pdb fltlib.lib kernel32.lib user32.lib
```

Copy **only** `%OUT%\FullCursor.exe` into an empty directory on each installed x64 system so it uses that system's FltLib. Run in `cmd.exe` there. For the authorized comparison use an already authorized token and a quiet system with at least three registered minifilters. With fewer rows, the full retry comparison may not be possible.

```bat
set "FLT_ENUM_HOLD="
FullCursor.exe > cursor.txt
echo %ERRORLEVEL% > cursor.rc
sc.exe query fltmgr
sc.exe qc fltmgr
fltmc.exe filters
fltmc.exe volumes
fltmc.exe instances
fltmc.exe instances -f FileInfo
fltmc.exe instances -v %SystemDrive%
```

Record both the text and the exit code of each CLI command before running the next one. Record OS build, module versions and effective token; the restricted control used `runas /trustlevel:0x20000` on Windows, not a second user's logon. Compare names **between handles in the same run**, not with a fixed machine inventory. For an optional debugger read, `FLT_ENUM_HOLD=1` makes the probe retain its first successful result for 90 seconds; inspect `heldInfo`, `heldResult` and `heldBytes` using the matching probe PDB. No driver installation or service changes are needed.

[pin]: https://github.com/reactos/reactos/tree/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6
[stub]: https://github.com/reactos/reactos/blob/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6/dll/win32/fltlib/stubs.c#L109-L121
[cli]: https://github.com/reactos/reactos/blob/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6/base/applications/fltmc/fltmc.cpp
[first]: https://learn.microsoft.com/en-us/windows/win32/api/fltuser/nf-fltuser-filterfindfirst
[next]: https://learn.microsoft.com/en-us/windows/win32/api/fltuser/nf-fltuser-filterfindnext
[close]: https://learn.microsoft.com/en-us/windows/win32/api/fltuser/nf-fltuser-filterfindclose
[symbols]: https://learn.microsoft.com/en-us/windows-hardware/drivers/debugger/microsoft-public-symbols
