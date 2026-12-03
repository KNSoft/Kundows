@echo off
setlocal enableextensions
if /i not "%SystemRoot%"=="C:\ReactOS" exit /b 2
if /i not "%PROCESSOR_ARCHITECTURE%"=="AMD64" exit /b 2
if /i "%~d0"=="C:" exit /b 2
if not exist C:\FLTQA\FIRST.TXT exit /b 2
if not exist C:\FLTQA\RUNID.TXT exit /b 2
set "expected="
set "seen="
for /f "usebackq delims=" %%h in ("%~dp0RC2HASH.TXT") do set "expected=%%h"
for /f "skip=1 delims=" %%h in (C:\FLTQA\RUNID.TXT) do set "seen=%%h"
if "%expected:~63,1%"=="" exit /b 2
if /i not "%expected%"=="%seen%" exit /b 2
set "ref=%~dp0REF"
set "sys=%SystemRoot%\system32"
if exist C:\FLTQA\fltlib.dll exit /b 1
fc /b "%~dp0PROBE.EXE" C:\FLTQA\PROBE.EXE >nul || exit /b 1
fc /b "%~dp0CURSOR.EXE" C:\FLTQA\CURSOR.EXE >nul || exit /b 1
fc /b "%ref%\fltmgr.sys" "%sys%\drivers\fltmgr.sys" >nul || exit /b 1
fc /b "%ref%\fltlib.dll" "%sys%\fltlib.dll" >nul || exit /b 1
fc /b "%ref%\fltmc.exe" "%sys%\fltmc.exe" >nul || exit /b 1
fc /b "%ref%\ntoskrnl.exe" "%sys%\ntoskrnl.exe" >nul
if not errorlevel 1 goto verified
fc /b "%ref%\ntkrnlmp.exe" "%sys%\ntoskrnl.exe" >nul || exit /b 1
:verified
echo RC2 installed payload and probes match. Installer %expected%
exit /b 0
