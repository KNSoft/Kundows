@echo off
setlocal
if /i not "%SystemRoot%"=="C:\ReactOS" exit /b 2
cd /d C:\REGIRQL || exit /b 2
if exist reload.rc exit /b 2
find "RUN OK" run.log >nul || exit /b 2
call :main >reload.log 2>&1
set "rc=%errorlevel%"
>reload.rc echo %rc%
type reload.log
exit /b %rc%

:main
RIGAUDIT.EXE hash || exit /b 31
sc qc RegPassive >reload-unclaimed.txt 2>&1
type reload-unclaimed.txt
find "1060" reload-unclaimed.txt >nul || exit /b 32
sc create RegPassive type= filesys start= demand depend= FltMgr group= "FSFilter Activity Monitor" binPath= "system32\drivers\RegPassive.sys" || exit /b 32
set "P=HKLM\SYSTEM\CurrentControlSet\Services\RegPassive\Instances"
reg add "%P%" /v DefaultInstance /t REG_SZ /d Selected /f || exit /b 32
reg add "%P%\Selected" /v Altitude /t REG_SZ /d 0123456.8110 /f || exit /b 32
reg add "%P%\Selected" /v Flags /t REG_DWORD /d 1 /f || exit /b 32
sc qc RegPassive || exit /b 32
reg query "%P%" /s || exit /b 32
echo [before the first start]
RIGNAME.EXE absent || exit /b 33
RIGAUDIT.EXE before || exit /b 33
echo [first ordinary PASSIVE load]
sc start RegPassive || exit /b 34
sc query RegPassive >reload-first-running.txt 2>&1 || exit /b 34
type reload-first-running.txt
find "RUNNING" reload-first-running.txt >nul || exit /b 34
RIGNAME.EXE live || exit /b 34
RIGAUDIT.EXE passive || exit /b 34
echo [first ordinary stop: keep the same service and SYS for restart]
sc stop RegPassive || exit /b 35
sc query RegPassive >reload-first-stopped.txt 2>&1 || exit /b 35
type reload-first-stopped.txt
find "STOPPED" reload-first-stopped.txt >nul || exit /b 35
RIGNAME.EXE absent || exit /b 35
RIGAUDIT.EXE after || exit /b 35
echo [same-name reload: no service or file mutation between stop and restart]
sc start RegPassive || exit /b 36
sc query RegPassive >reload-second-running.txt 2>&1 || exit /b 36
type reload-second-running.txt
find "RUNNING" reload-second-running.txt >nul || exit /b 36
RIGNAME.EXE live || exit /b 36
RIGAUDIT.EXE passive || exit /b 36
echo [second ordinary stop and final absence]
sc stop RegPassive || exit /b 37
sc query RegPassive >reload-second-stopped.txt 2>&1 || exit /b 37
type reload-second-stopped.txt
find "STOPPED" reload-second-stopped.txt >nul || exit /b 37
RIGNAME.EXE absent || exit /b 37
RIGAUDIT.EXE after || exit /b 37
sc delete RegPassive || exit /b 38
sc qc RegPassive >reload-deleted.txt 2>&1
type reload-deleted.txt
find "1060" reload-deleted.txt >nul || exit /b 38
sc query FltMgr >reload-manager.txt 2>&1 || exit /b 38
find "RUNNING" reload-manager.txt >nul || exit /b 38
RIGAUDIT.EXE hash || exit /b 39
echo RELOAD OK
exit /b 0
