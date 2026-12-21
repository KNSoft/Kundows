# Standard filter records

Build `Standard.c` in a clean x64 or x86 MSVC Native Tools prompt with kit
10.0.22621.0 selected (matching `shared`, `um`, and `um\<arch>` import libraries).
Use the x64 build unchanged on Windows 11 x64 and Kundows x64. The 5.02 console
subsystem and explicit entry point follow the topic's CRT-free guest probes.

```cmd
cl /nologo /TC /W4 /WX /O1 /Oi /GS- /Zl /D_WIN32_WINNT=0x0601 /DNTDDI_VERSION=0x06010000 Standard.c /link /nodefaultlib /entry:entry /subsystem:console,5.02 /incremental:no /Brepro kernel32.lib user32.lib fltLib.lib
```

Run `Standard.exe` alone in a clean directory with the installed FltLib and a
quiet filter table. It takes no arguments, uses the caller's existing access
and prints only metadata to stdout. `FilterCreate` opens one enumerated mini.

The probe checks one packed `FilterAggregateStandardInformation` row per call:
28 bytes for mini or 20 for legacy, then counted UTF-16 name and altitude.
An empty legacy altitude starts at the end. `emptyLegacy` reports actual
coverage; a legacy driver is optional. A separate AggregateBasic cursor checks
the first two rows. Full and AggregateBasic named queries check the mini's
frame, instance count (including zero), name and, for Basic, altitude.

The probe requires even byte lengths and rejects NULs and unpaired surrogates
in Standard names and altitudes. Only legacy altitudes may be empty. Mini
service names must fit in 510 bytes (255 UTF-16 code units) and contain
neither `/` nor `\`.

First, Next and Get use the observed size minus one, exact size and 16 spare
bytes. A short call must return `8007007A`, the exact need and untouched
storage. Failed First must set `INVALID_HANDLE_VALUE`. Next retries on the
same search. Success requires byte identity and untouched slack and guards.
End of list is `80070103` with zero bytes.

**0 PASS**: all comparisons completed. **1 FAIL**: contract violation or
unexpected API result. **2 INCOMPLETE**: fewer than two rows, no mini, or
the reference changed between scans. Repeat on a quiet system if it changed.
