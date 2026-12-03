@echo off
setlocal enableextensions
call "%~dp0VERIFY.CMD" || exit /b 2
cd /d C:\FLTQA || exit /b 2
if exist length.txt exit /b 2
if exist length-id.txt exit /b 2
sc query fltmgr >length-state.txt 2>&1
find "RUNNING" length-state.txt >nul || exit /b 2
copy /b RUNID.TXT length-id.txt >nul || exit /b 1
set "KUNDOWS_FLT_SCOPE=filters"
PROBE.EXE >length.txt 2>&1
set "rc=%ERRORLEVEL%"
>length-probe.rc echo %rc%
if not "%rc%"=="0" if not "%rc%"=="2" goto bad
find "FilterCreate(255 chars) hr=801F0013 handle=invalid" length.txt >nul
if errorlevel 1 goto bad
find "FilterCreate(256 chars) hr=80070057 handle=invalid" length.txt >nul
if errorlevel 1 goto bad
find "SUMMARY failures=0 " length.txt >nul
if errorlevel 1 goto bad
>length.rc echo 0
exit /b 0
:bad
>length.rc echo 1
exit /b 1
