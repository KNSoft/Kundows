@echo off
rem Copyright (c) 2026 Kundows contributors
rem SPDX-License-Identifier: MIT
rem
rem Permission is hereby granted, free of charge, to any person obtaining a copy
rem of this software and associated documentation files (the "Software"), to deal
rem in the Software without restriction, including without limitation the rights
rem to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
rem copies of the Software, and to permit persons to whom the Software is
rem furnished to do so, subject to the following conditions:
rem
rem The above copyright notice and this permission notice shall be included in all
rem copies or substantial portions of the Software.
rem
rem THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
rem IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
rem FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
rem AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
rem LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
rem OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
rem SOFTWARE.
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
set "qa=%~dp0"
for %%f in (AGGID.TXT PROBE.EXE QAAGLOW.SYS QAAGHIGH.SYS QAAGPEER.SYS) do if not exist "%qa%%%f" goto guard
if exist "%qa%fltlib.dll" goto guard
set "drv=%SystemRoot%\system32\drivers"
set "svc=HKLM\SYSTEM\CurrentControlSet\Services"
reg query "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion" /v ProductName | find "ReactOS" >nul
if errorlevel 1 goto guard
if /i "%~1"=="UNDO" goto undo
if not exist "%drv%\fltmgr.sys" goto guard
if not exist "%SystemRoot%\system32\fltlib.dll" goto guard
if exist agg-* goto guard
copy /b RUNID.TXT agg-id.txt >nul || goto guard
copy /b "%qa%AGGID.TXT" agg-kit.txt >nul || goto guard
ver > agg-env.txt
echo %COMPUTERNAME% %USERNAME% %SystemRoot% %PROCESSOR_ARCHITECTURE% >> agg-env.txt
call :state fltmgr RUNNING
if errorlevel 1 goto failed
for %%s in (QAAGLOW QAAGHIGH QAAGPEER) do (
    if exist "%drv%\%%s.sys" goto failed
    call :absent %%s
    if errorlevel 1 goto failed
)
call :install QAAGLOW 370101.611
if errorlevel 1 goto failed
call :install QAAGHIGH 370101.612
if errorlevel 1 goto failed
call :probe pre
if errorlevel 1 goto failed
find "LIMIT aggregate enumeration unavailable" agg-pre.txt >nul
if not errorlevel 1 goto failed

call :install QAAGPEER
if errorlevel 1 goto failed
call :probe mix
if errorlevel 1 goto failed
"%SystemRoot%\system32\fltmc.exe" filters > agg-cli.txt 2>&1
>agg-cli.rc echo %ERRORLEVEL%
rem The mixed search process has exited. Stop registration, not the SCM entry.
sc stop QAAGPEER >> agg-scm.txt 2>&1
call :state QAAGPEER STOPPED
if errorlevel 1 goto failed
call :probe post
if errorlevel 1 goto failed

call :cleanup
if errorlevel 1 goto held
call :probe final
rem FltUserProbe can return 2 on an empty/one-mini final inventory.
rem The checker restricts the allowed reasons and checks both complete scans.
if "%probeRC%"=="2" goto finished
if not "%probeRC%"=="0" goto failed
:finished
echo Captures complete; fixtures removed.> agg-done.txt
echo Now check the pulled files with CheckAgg.py.
exit /b 0

:install
rem CreateService must have succeeded for this run before recording ownership.
sc create %1 type= filesys start= demand binPath= system32\drivers\%1.sys depend= FltMgr > agg-op.tmp 2>&1
type agg-op.tmp >> agg-scm.txt
find "CreateService SUCCESS" agg-op.tmp >nul
if errorlevel 1 exit /b 1
>agg-%1.own echo %1
if not exist agg-%1.own exit /b 1
copy /b "%qa%%1.SYS" "%drv%\%1.sys" >> agg-scm.txt || exit /b 1
fc /b "%qa%%1.SYS" "%drv%\%1.sys" >nul || exit /b 1
if "%2"=="" goto startsvc
reg add "%svc%\%1\Instances" /v DefaultInstance /t REG_SZ /d AggTest /f >> agg-scm.txt || exit /b 1
reg add "%svc%\%1\Instances\AggTest" /v Altitude /t REG_SZ /d %2 /f >> agg-scm.txt || exit /b 1
reg add "%svc%\%1\Instances\AggTest" /v Flags /t REG_DWORD /d 1 /f >> agg-scm.txt || exit /b 1
:startsvc
sc qc %1 >> agg-scm.txt 2>&1
sc start %1 >> agg-scm.txt 2>&1
call :state %1 RUNNING
exit /b %ERRORLEVEL%

:probe
set KUNDOWS_FLT_SCOPE=filters
"%qa%PROBE.EXE" > agg-%1.txt 2>&1
set "probeRC=%ERRORLEVEL%"
>agg-%1.rc echo %probeRC%
exit /b %probeRC%

:state
sc query %1 > agg-op.tmp 2>&1
type agg-op.tmp >> agg-scm.txt
find "%2" agg-op.tmp >nul
if errorlevel 1 exit /b 1
>> agg-scm.txt echo STATE %1 %2
exit /b 0
:absent
rem At this pin sc.exe returns 0 even on many errors; qc prints the error code.
sc qc %1 > agg-op.tmp 2>&1
type agg-op.tmp >> agg-scm.txt
find "OpenService FAILED 1060:" agg-op.tmp >nul
if errorlevel 1 exit /b 1
reg query "%svc%\%1" >nul 2>&1
if not errorlevel 1 exit /b 1
exit /b 0

:undo
fc /b RUNID.TXT agg-id.txt >nul || goto guard
fc /b "%qa%AGGID.TXT" agg-kit.txt >nul || goto guard
call :cleanup
if errorlevel 1 goto held
echo Owned fixture cleanup complete. Original logs retained.
exit /b 0
:failed
>agg-fail.txt echo Incomplete test. See agg-scm.txt and the last capture.
call :cleanup
if errorlevel 1 goto held
exit /b 1
:cleanup
set "unclean="
for %%s in (QAAGPEER QAAGHIGH QAAGLOW) do if exist agg-%%s.own (
    call :remove %%s
    if errorlevel 1 set "unclean=yes"
)
if defined unclean exit /b 1
exit /b 0
:remove
rem Refuse a changed service path or file. Never unlink an active driver.
if exist "%drv%\%1.sys" (
    fc /b "%qa%%1.SYS" "%drv%\%1.sys" >nul
    if errorlevel 1 exit /b 1
)
sc qc %1 > agg-op.tmp 2>&1
find "OpenService FAILED 1060:" agg-op.tmp >nul
if not errorlevel 1 goto removedsvc
set "image="
for /f "tokens=1,2,*" %%a in (agg-op.tmp) do if "%%a"=="BINARY_PATH_NAME" set "image=%%c"
if /i not "%image%"=="system32\drivers\%1.sys" exit /b 1
call :state %1 STOPPED
if not errorlevel 1 goto delete
call :state %1 RUNNING
if errorlevel 1 exit /b 1
sc stop %1 >> agg-scm.txt 2>&1
call :state %1 STOPPED
if errorlevel 1 exit /b 1
:delete
sc delete %1 >> agg-scm.txt 2>&1
:removedsvc
call :absent %1
if errorlevel 1 exit /b 1
if exist "%drv%\%1.sys" del "%drv%\%1.sys"
if exist "%drv%\%1.sys" exit /b 1
del agg-%1.own
if exist agg-%1.own exit /b 1
>> agg-scm.txt echo REMOVED %1
exit /b 0
:held
echo Incomplete cleanup. Preserve logs and use UNDO on the same installation and CD.
exit /b 1
:guard
echo Use only the verified amd64 ReactOS FIRST installation and matching data CD.
echo Usage: RUNAGG.CMD CANDIDATE-or-UNDO approved-installer-sha256
exit /b 2
