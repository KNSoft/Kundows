@echo off
setlocal
if /i not "%SystemRoot%"=="C:\ReactOS" exit /b 2
cd /d C:\REGIRQL || exit /b 2
if exist run.rc exit /b 2
find "SETUP OK" setup.log >nul || exit /b 2
call :main >run.log 2>&1
set "rc=%errorlevel%"
>run.rc echo %rc%
type run.log
exit /b %rc%

:main
RIGAUDIT.EXE hash || exit /b 20
echo [PASSIVE: one ordinary FltRegisterFilter]
sc start RegPassive || exit /b 21
sc query RegPassive >passive-running.txt 2>&1 || exit /b 21
type passive-running.txt
find "RUNNING" passive-running.txt >nul || exit /b 21
RIGAUDIT.EXE passive >passive.txt 2>&1 || exit /b 22
type passive.txt
echo [APC: same ordinary FltRegisterFilter while the PASSIVE mini remains registered]
sc start RegApc || exit /b 23
sc query RegApc >apc-running.txt 2>&1 || exit /b 23
type apc-running.txt
find "RUNNING" apc-running.txt >nul || exit /b 23
RIGAUDIT.EXE both >both.txt 2>&1 || exit /b 24
type both.txt
echo [SCM stop in reverse order]
sc stop RegApc || exit /b 25
sc query RegApc >apc-stopped.txt 2>&1 || exit /b 25
type apc-stopped.txt
find "STOPPED" apc-stopped.txt >nul || exit /b 25
RIGAUDIT.EXE passive >one-left.txt 2>&1 || exit /b 26
type one-left.txt
sc stop RegPassive || exit /b 27
sc query RegPassive >passive-stopped.txt 2>&1 || exit /b 27
type passive-stopped.txt
find "STOPPED" passive-stopped.txt >nul || exit /b 27
RIGAUDIT.EXE after >after.txt 2>&1 || exit /b 28
type after.txt
echo [remove only the two owned services]
sc delete RegApc || exit /b 29
sc delete RegPassive || exit /b 29
sc qc RegApc >apc-deleted.txt 2>&1
sc qc RegPassive >passive-deleted.txt 2>&1
find "1060" apc-deleted.txt >nul || exit /b 29
find "1060" passive-deleted.txt >nul || exit /b 29
sc query FltMgr >manager-after.txt 2>&1 || exit /b 29
find "RUNNING" manager-after.txt >nul || exit /b 29
echo RUN OK
exit /b 0
