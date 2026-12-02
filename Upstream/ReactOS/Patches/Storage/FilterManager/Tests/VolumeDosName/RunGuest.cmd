@echo off
rem Copyright (c) 2026 Kundows contributors. SPDX-License-Identifier: MIT. See LICENSE.txt.
setlocal enableextensions
if /i not "%~1"=="DIFF" goto guard
if /i not "%PROCESSOR_ARCHITECTURE%"=="AMD64" goto guard
if /i "%~d0"=="%SystemDrive%" goto guard
set "q=%SystemDrive%\FLTQA"
set "kit=%~dp0"
if not exist "%q%\FIRST.TXT" goto guard
if not exist "%q%\RUNID.TXT" goto guard
if exist "%q%\vdn-*" goto guard
if exist "%kit%BASE\fltlib.dll" goto guard
for %%f in (BASE\VDN.EXE BASE\PROBE.EXE NEXT\VDN.EXE NEXT\PROBE.EXE NEXT\FLTLIB.DLL RC2.REF VDN.ID) do if not exist "%kit%%%f" goto guard
set "seen="
for /f "usebackq skip=1 delims=" %%h in ("%q%\RUNID.TXT") do set "seen=%%h"
if /i not "%seen%"=="47e19c5f4dba960a78b8ef16dc6df4b25669fb8bf097bac2bb5fbd8239e3bc71" goto guard
fc /b "%kit%RC2.REF" "%SystemRoot%\system32\fltlib.dll" >nul || goto guard
fc /b "%kit%BASE\PROBE.EXE" "%q%\PROBE.EXE" >nul || goto guard
fc /b "%kit%BASE\PROBE.EXE" "%kit%NEXT\PROBE.EXE" >nul || goto guard
fc /b "%kit%BASE\VDN.EXE" "%kit%NEXT\VDN.EXE" >nul || goto guard
copy /b "%q%\RUNID.TXT" "%q%\vdn-run.txt" >nul || goto guard
copy /b "%kit%VDN.ID" "%q%\vdn-kit.txt" >nul || goto guard
>"%q%\vdn-env.txt" echo %SystemRoot%
>>"%q%\vdn-env.txt" echo %kit%NEXT
sc query fltmgr >"%q%\vdn-svc1.txt" 2>&1
set "VDN_SCAN="
set "KUNDOWS_FLT_SCOPE="
set "VDN_DLL=system"
pushd "%kit%BASE" || goto guard
VDN.EXE >"%q%\vdn-old.txt" 2>&1
>"%q%\vdn-old.rc" echo %ERRORLEVEL%
popd
set "VDN_DLL=local"
pushd "%kit%NEXT" || goto guard
VDN.EXE >"%q%\vdn-new.txt" 2>&1
>"%q%\vdn-new.rc" echo %ERRORLEVEL%
popd
sc query fltmgr >"%q%\vdn-svc2.txt" 2>&1
pushd "%kit%BASE" || goto guard
PROBE.EXE >"%q%\vdn-all0.txt" 2>&1
>"%q%\vdn-all0.rc" echo %ERRORLEVEL%
popd
pushd "%kit%NEXT" || goto guard
PROBE.EXE >"%q%\vdn-all1.txt" 2>&1
>"%q%\vdn-all1.rc" echo %ERRORLEVEL%
popd
echo Logs in %q%\vdn-*; run Judge.py on the host.
exit /b 0
:guard
echo Need a fresh isolated amd64 RC2 child with verified FIRST files and the comparison CD. 1>&2
exit /b 2
