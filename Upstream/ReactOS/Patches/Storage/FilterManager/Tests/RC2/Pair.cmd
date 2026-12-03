@echo off
rem Copyright (c) 2026 Kundows contributors. SPDX-License-Identifier: MIT
rem Candidate-only second boot. RUNQA and the stopped-disk identity check come first.
setlocal
if /i not "%SystemRoot%"=="C:\ReactOS" goto wrong
if /i "%~d0"=="C:" goto wrong
if /i not "%1"=="CANDIDATE" goto wrong
cd /d C:\FLTQA
set "qacd=%~dp0"
if not exist FIRST.TXT goto wrong
if exist pair-log.txt goto wrong
call "%~dp0VERIFY.CMD"
if errorlevel 1 goto wrong
if not exist "%SystemRoot%\system32\drivers\fltmgr.sys" goto wrong
if not exist PROBE.EXE goto wrong
if not exist CURSOR.EXE goto wrong
set drivers=%SystemRoot%\system32\drivers
set svc=HKLM\SYSTEM\CurrentControlSet\Services
set log=C:\FLTQA\pair-log.txt
for %%s in (QAFLTA QAFLTB QAFLTC) do if exist "%drivers%\%%s.sys" goto wrong
call :absent QAFLTA
if errorlevel 1 goto wrong
call :absent QAFLTB
if errorlevel 1 goto wrong
call :absent QAFLTC
if errorlevel 1 goto wrong
sc qc fltmgr >> "%log%" 2>&1
sc start fltmgr >> "%log%" 2>&1
call :state fltmgr RUNNING
if errorlevel 1 goto halted
set KUNDOWS_FLT_SCOPE=filters
PROBE.EXE > pre-focus.txt 2>&1
>pre-focus.rc echo %ERRORLEVEL%
set FLT_ENUM_HOLD=
CURSOR.EXE > pre-cursor.txt 2>&1
>pre-cursor.rc echo %ERRORLEVEL%
call :load QAFLTA 123456.31
if errorlevel 1 goto halted
call :load QAFLTB 123456.32
if errorlevel 1 goto halted
call :state QAFLTA RUNNING
if errorlevel 1 goto halted
call :state QAFLTB RUNNING
if errorlevel 1 goto halted

set KUNDOWS_FLT_SCOPE=filters
PROBE.EXE > pair-focus.txt 2>&1
>pair-focus.rc echo %ERRORLEVEL%
set KUNDOWS_FLT_SCOPE=
CURSOR.EXE > pair-cursor.txt 2>&1
>pair-cursor.rc echo %ERRORLEVEL%
PROBE.EXE > pair-all.txt 2>&1
>pair-all.rc echo %ERRORLEVEL%
call :state QAFLTA RUNNING
if errorlevel 1 goto halted
call :state QAFLTB RUNNING
if errorlevel 1 goto halted

sc stop QAFLTB >> "%log%" 2>&1
call :state QAFLTB STOPPED
if errorlevel 1 goto halted
set KUNDOWS_FLT_SCOPE=filters
PROBE.EXE > pair-one.txt 2>&1
>pair-one.rc echo %ERRORLEVEL%
sc start QAFLTB >> "%log%" 2>&1
call :state QAFLTB RUNNING
if errorlevel 1 goto halted
CURSOR.EXE > pair-reload.txt 2>&1
>pair-reload.rc echo %ERRORLEVEL%
sc stop QAFLTB >> "%log%" 2>&1
call :state QAFLTB STOPPED
if errorlevel 1 goto halted
sc stop QAFLTA >> "%log%" 2>&1
call :state QAFLTA STOPPED
if errorlevel 1 goto halted
set KUNDOWS_FLT_SCOPE=filters
PROBE.EXE > pair-after.txt 2>&1
>pair-after.rc echo %ERRORLEVEL%
if not exist "%qacd%PHASE.CMD" goto km
call "%qacd%PHASE.CMD" CANDIDATE
if errorlevel 1 goto halted
:km
if not exist "%SystemRoot%\bin\kmtest.exe" goto completed
cd /d "%SystemRoot%\bin"
kmtest.exe --list > C:\FLTQA\kmlist.txt 2>&1
>C:\FLTQA\kmlist.rc echo %ERRORLEVEL%
kmtest.exe --list-all > C:\FLTQA\kmall.txt 2>&1
>C:\FLTQA\kmall.rc echo %ERRORLEVEL%
kmtest.exe FsRtlDissect > C:\FLTQA\dissect.txt 2>&1
>C:\FLTQA\dissect.rc echo %ERRORLEVEL%
cd /d C:\FLTQA
:completed
echo Both fixtures stopped. Inspect the cursor transcript.> pair-done.txt
exit /b 0

:absent
reg query "%svc%\%1" > pair-state.txt 2>&1
if errorlevel 1 exit /b 0
exit /b 1
:state
sc query %1 > pair-state.txt 2>&1
type pair-state.txt >> "%log%"
find "%2" pair-state.txt >nul
exit /b %ERRORLEVEL%
:load
copy /b "%qacd%%1.SYS" "%drivers%\%1.sys" >> "%log%" 2>&1
if errorlevel 1 exit /b 1
sc create %1 type= filesys start= demand error= normal binPath= system32\drivers\%1.sys depend= FltMgr group= "FSFilter Activity Monitor" > pair-state.txt 2>&1
type pair-state.txt >> "%log%"
find "CreateService SUCCESS" pair-state.txt >nul
if errorlevel 1 exit /b 1
reg add "%svc%\%1\Instances" /v DefaultInstance /t REG_SZ /d QAInstance /f >> "%log%" 2>&1
if errorlevel 1 exit /b 1
reg add "%svc%\%1\Instances\QAInstance" /v Altitude /t REG_SZ /d %2 /f >> "%log%" 2>&1
if errorlevel 1 exit /b 1
rem FLTFL_INSTANCE_SETUP_AUTOMATIC_ATTACHMENT is suppressed by Instances\...\Flags=1.
reg add "%svc%\%1\Instances\QAInstance" /v Flags /t REG_DWORD /d 1 /f >> "%log%" 2>&1
if errorlevel 1 exit /b 1
sc qc %1 >> "%log%" 2>&1
reg query "%svc%\%1\Instances" /s >> "%log%" 2>&1
sc start %1 >> "%log%" 2>&1
call :state %1 RUNNING
exit /b %ERRORLEVEL%
:halted
echo Fixture transition incomplete. See pair-log.txt; shut down the guest normally.
exit /b 1
:wrong
echo Requires the matching candidate-only CD, a completed first run and unused fixture names.
exit /b 2
