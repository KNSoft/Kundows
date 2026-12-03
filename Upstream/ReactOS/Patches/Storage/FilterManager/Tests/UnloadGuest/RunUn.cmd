@echo off
rem Copyright (c) 2026 Kundows contributors. SPDX-License-Identifier: MIT
rem Candidate guest only. The target name is literal, never a parameter.
setlocal enableextensions
if /i not "%SystemRoot%"=="C:\ReactOS" goto guard
if /i not "%PROCESSOR_ARCHITECTURE%"=="AMD64" goto guard
if /i "%~d0"=="C:" goto guard
if /i not "%~1"=="CANDIDATE" if /i not "%~1"=="UNDO" goto guard
if not exist C:\FLTQA\FIRST.TXT goto guard
cd /d C:\FLTQA || goto guard
if not exist RUNID.TXT goto guard
set "want=%~2"
if "%want:~63,1%"=="" goto guard
if not "%want:~64%"=="" goto guard
for /f "delims=0123456789abcdefABCDEF" %%c in ("%want%") do goto guard
set "seen="
for /f "skip=1 delims=" %%h in (RUNID.TXT) do set "seen=%%h"
if /i not "%seen%"=="%want%" goto guard
set "os="
for /f "tokens=1,2,*" %%a in ('reg query "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion" /v ProductName') do if "%%a"=="ProductName" if "%%b"=="REG_SZ" set "os=%%c"
if not "%os%"=="ReactOS" goto guard
set "qa=%~dp0"
for %%f in (UNID.TXT QAUNMINI.SYS PROBE.EXE) do if not exist "%qa%%%f" goto guard
if exist "%qa%fltlib.dll" goto guard
set "sys=%SystemRoot%\system32"
set "file=%sys%\drivers\QAUNMINI.sys"
set "key=HKLM\SYSTEM\CurrentControlSet\Services\QAUNMINI"
if /i "%~1"=="UNDO" goto undo
for %%f in (drivers\fltmgr.sys fltlib.dll fltmc.exe) do if not exist "%sys%\%%f" goto guard
if exist un-* goto guard
if exist "%file%" goto guard
copy /b RUNID.TXT un-id.txt >nul || goto guard
copy /b "%qa%UNID.TXT" un-kit.txt >nul || goto guard
sc query fltmgr > un-manager.txt 2>&1
find "RUNNING" un-manager.txt >nul || goto failed
call :absent pre || goto failed
call :probe pre empty || goto failed

sc create QAUNMINI type= filesys start= demand binPath= system32\drivers\QAUNMINI.sys depend= FltMgr group= "FSFilter Activity Monitor" > un-create.txt 2>&1
find "CreateService SUCCESS" un-create.txt >nul || goto failed
copy /b un-id.txt un-mini.own >nul || goto failed
copy /b "%qa%QAUNMINI.SYS" "%file%" > un-copy.txt 2>&1 || goto failed
call :owned || goto failed
reg add "%key%\Instances" /v DefaultInstance /t REG_SZ /d QATest /f > un-install.txt || goto failed
reg add "%key%\Instances\QATest" /v Altitude /t REG_SZ /d 370101.621 /f >> un-install.txt || goto failed
reg add "%key%\Instances\QATest" /v Flags /t REG_DWORD /d 1 /f >> un-install.txt || goto failed
reg query "%key%\Instances" /s >> un-install.txt || goto failed
sc start QAUNMINI > un-live-start.txt 2>&1
find "RUNNING" un-live-start.txt >nul || goto failed
call :phase live RUNNING 010000000000000000000000 one || goto failed

rem The installed fltmc calls public FilterUnload once per invocation.
call :owned || goto failed
"%sys%\fltmc.exe" unload QAUNMINI > un-veto-api.txt 2>&1
>un-veto-api.rc echo %ERRORLEVEL%
find "Failed to unload the filter (0x801F0010)" un-veto-api.txt >nul || goto failed
call :phase veto RUNNING 020000000000000001000000 one || goto failed

call :owned || goto failed
"%sys%\fltmc.exe" unload QAUNMINI > un-allow-api.txt 2>&1
>un-allow-api.rc echo %ERRORLEVEL%
rem The pin prints a blank line on S_OK. Do not use this alone to pass.
for /f "delims=" %%l in (un-allow-api.txt) do goto failed
call :phase allow STOPPED 030000000000000002000000 empty || goto failed

rem Same SCM entry, same file. INTERROGATE refreshed its status after FilterUnload.
call :owned || goto failed
sc start QAUNMINI > un-reload-start.txt 2>&1
find "RUNNING" un-reload-start.txt >nul || goto failed
call :phase reload RUNNING 010000000000000000000000 one || goto failed
rem Ordinary mandatory cleanup of the new registration; not the optional test.
call :owned || goto failed
sc stop QAUNMINI > un-stop-scm.txt 2>&1
find "STOPPED" un-stop-scm.txt >nul || goto failed
call :phase stop STOPPED 030000000100000001000000 empty || goto failed
call :cleanup || goto failed
call :absent final || goto failed
call :probe final empty || goto failed
sc query fltmgr > un-end-manager.txt 2>&1
find "RUNNING" un-end-manager.txt >nul || goto failed
>un-done.txt echo Captures complete; owned service and file removed.
echo Score the pulled files with CheckUnload.py.
exit /b 0

:phase
rem sc query by itself can report cached RUNNING after a public unload.
sc interrogate QAUNMINI > un-%1-state.txt 2>&1
find "%2" un-%1-state.txt >nul || exit /b 1
reg query "%key%" /v QAWitness > un-%1-reg.txt 2>&1 || exit /b 1
find "%3" un-%1-reg.txt >nul || exit /b 1
call :probe %1 %4
exit /b %ERRORLEVEL%

:probe
set "KUNDOWS_FLT_SCOPE=filters"
"%qa%PROBE.EXE" > un-%1.txt 2>&1
set "rc=%ERRORLEVEL%"
>un-%1.rc echo %rc%
rem Here we require zero or exactly one mini. Only the unrelated named/dual-
rem cursor skip for that population is expected. Host scores the actual rows.
if not "%rc%"=="2" exit /b 1
find "SUMMARY failures=0 incomplete=1" un-%1.txt >nul || exit /b 1
if "%2"=="one" goto one
find "INCOMPLETE no enumerated minifilter for named query" un-%1.txt >nul
exit /b %ERRORLEVEL%
:one
find "INCOMPLETE need two registered filters to check short Next position" un-%1.txt >nul
exit /b %ERRORLEVEL%

:owned
fc /b un-mini.own RUNID.TXT >nul || exit /b 1
fc /b "%qa%QAUNMINI.SYS" "%file%" >nul || exit /b 1
:config
sc qc QAUNMINI > un-config.txt 2>&1
find "FILE_SYSTEM_DRIVER" un-config.txt >nul || exit /b 1
find "DEMAND_START" un-config.txt >nul || exit /b 1
set "image="
for /f "tokens=1,2,*" %%a in (un-config.txt) do if "%%a"=="BINARY_PATH_NAME" set "image=%%c"
if /i not "%image%"=="system32\drivers\QAUNMINI.sys" exit /b 1
exit /b 0

:absent
sc qc QAUNMINI > un-%1-qc.txt 2>&1
find "OpenService FAILED 1060:" un-%1-qc.txt >nul || exit /b 1
reg query "%key%" > un-%1-key.txt 2>&1
if not errorlevel 1 exit /b 1
exit /b 0

:undo
fc /b RUNID.TXT un-id.txt >nul || goto guard
fc /b "%qa%UNID.TXT" un-kit.txt >nul || goto guard
call :cleanup || goto held
echo Owned fixture cleanup complete. Original captures retained.
exit /b 0
:cleanup
if not exist un-mini.own goto noown
fc /b un-mini.own RUNID.TXT >nul || exit /b 1
if exist "%file%" (
    fc /b "%qa%QAUNMINI.SYS" "%file%" >nul
    if errorlevel 1 exit /b 1
)
call :absent cleanup
if not errorlevel 1 goto removed
call :config || exit /b 1
sc interrogate QAUNMINI > un-clean-state.txt 2>&1
find "STOPPED" un-clean-state.txt >nul
if not errorlevel 1 goto delete
find "RUNNING" un-clean-state.txt >nul || exit /b 1
call :owned || exit /b 1
sc stop QAUNMINI > un-clean-stop.txt 2>&1
sc interrogate QAUNMINI > un-clean-state.txt 2>&1
find "STOPPED" un-clean-state.txt >nul || exit /b 1
:delete
sc delete QAUNMINI > un-delete.txt 2>&1
call :absent cleanup || exit /b 1
:removed
if exist "%file%" del "%file%"
if exist "%file%" exit /b 1
del un-mini.own
if exist un-mini.own exit /b 1
exit /b 0
:noown
if exist "%file%" exit /b 1
call :absent cleanup
exit /b %ERRORLEVEL%
:failed
>un-fail.txt echo Incomplete; retain logs and witness before UNDO.
:held
echo Preserve C:\FLTQA. Use UNDO on the same CD and installation or restore the clean guest.
exit /b 1
:guard
echo Use RUNUN.CMD CANDIDATE-or-UNDO approved-installer-sha256 on the verified ReactOS QA guest.
exit /b 2
