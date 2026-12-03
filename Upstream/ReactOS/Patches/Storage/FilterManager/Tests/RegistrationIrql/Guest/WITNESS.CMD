@echo off
setlocal
if /i not "%SystemRoot%"=="C:\ReactOS" exit /b 2
cd /d C:\REGIRQL || exit /b 2
if exist witness.rc exit /b 2
find "0" reload.rc >nul || exit /b 2
find "RELOAD OK" reload.log >nul || exit /b 2
call :main >witness.log 2>&1
set "rc=%errorlevel%"
>witness.rc echo %rc%
type witness.log
exit /b %rc%

:main
RIGAUDIT.EXE hash || exit /b 40
RIGAUDIT.EXE after || exit /b 40
echo [FltMC installed path, mapped image and real execution]
RUNDPROBE.EXE cli >fltmc-witness.txt 2>&1
set "r=%errorlevel%"
>fltmc-witness.rc echo %r%
type fltmc-witness.txt
if not "%r%"=="0" echo FltMC mapping witness needs review; continue own mini checks.
echo [disposable independent witness services]
sc qc QaRundP >witness-p-unclaimed.txt 2>&1
sc qc QaRundA >witness-a-unclaimed.txt 2>&1
find "1060" witness-p-unclaimed.txt >nul || exit /b 41
find "1060" witness-a-unclaimed.txt >nul || exit /b 41
sc create QaRundP type= filesys start= demand depend= FltMgr group= "FSFilter Activity Monitor" binPath= "system32\drivers\QaRundP.sys" || exit /b 41
sc create QaRundA type= filesys start= demand depend= FltMgr group= "FSFilter Activity Monitor" binPath= "system32\drivers\QaRundA.sys" || exit /b 41
set "P=HKLM\SYSTEM\CurrentControlSet\Services\QaRundP"
set "A=HKLM\SYSTEM\CurrentControlSet\Services\QaRundA"
reg add "%P%\Instances" /v DefaultInstance /t REG_SZ /d Selected /f || exit /b 42
reg add "%P%\Instances\Selected" /v Altitude /t REG_SZ /d 0123456.8110 /f || exit /b 42
reg add "%P%\Instances\Selected" /v Flags /t REG_DWORD /d 1 /f || exit /b 42
reg add "%A%\Parameters\Instances" /v DefaultInstance /t REG_SZ /d Selected /f || exit /b 42
reg add "%A%\Parameters\Instances\Selected" /v Altitude /t REG_SZ /d 0123456.8120 /f || exit /b 42
reg add "%A%\Parameters\Instances\Selected" /v Flags /t REG_DWORD /d 1 /f || exit /b 42
reg add "%P%\Parameters\Witness" /v AllowOptional /t REG_DWORD /d 0 /f || exit /b 42
reg add "%A%\Parameters\Witness" /v AllowOptional /t REG_DWORD /d 0 /f || exit /b 42
sc qc QaRundP
sc qc QaRundA
reg query "%P%\Instances" /s
reg query "%A%\Parameters\Instances" /s
echo [ordinary registration with non-debug IRQL witness]
sc start QaRundP || exit /b 43
RUNDPROBE.EXE p || exit /b 43
sc start QaRundA || exit /b 44
RUNDPROBE.EXE a || exit /b 44
sc query QaRundP >witness-p-running.txt 2>&1
sc query QaRundA >witness-a-running.txt 2>&1
find "RUNNING" witness-p-running.txt >nul || exit /b 44
find "RUNNING" witness-a-running.txt >nul || exit /b 44
reg query "%P%\Parameters\Witness" /v Registration >witness-p-raw.txt 2>&1
reg query "%A%\Parameters\Witness" /v Registration >witness-a-raw.txt 2>&1
sc stop QaRundA || exit /b 45
sc query QaRundA >witness-a-stopped.txt 2>&1
find "STOPPED" witness-a-stopped.txt >nul || exit /b 45
RUNDPROBE.EXE stop-a || exit /b 45
sc stop QaRundP || exit /b 46
sc query QaRundP >witness-p-stopped.txt 2>&1
find "STOPPED" witness-p-stopped.txt >nul || exit /b 46
RUNDPROBE.EXE stop-p || exit /b 46
reg query "%P%\Parameters\Witness" /v Mandatory >>witness-p-raw.txt 2>&1
reg query "%A%\Parameters\Witness" /v Mandatory >>witness-a-raw.txt 2>&1
RIGAUDIT.EXE after || exit /b 46
echo IRQL WITNESS OK
echo [optional unload in series, no open query handle held across requests]
sc start QaRundP || exit /b 47
RUNDPROBE.EXE p || exit /b 47
RUNDPROBE.EXE veto || exit /b 48
sc query QaRundP >witness-veto-running.txt 2>&1
find "RUNNING" witness-veto-running.txt >nul || exit /b 48
reg add "%P%\Parameters\Witness" /v AllowOptional /t REG_DWORD /d 1 /f || exit /b 49
RUNDPROBE.EXE allow || exit /b 49
sc interrogate QaRundP >witness-allow-stopped.txt 2>&1
find "STOPPED" witness-allow-stopped.txt >nul || exit /b 49
reg query "%P%\Parameters\Witness" /s >witness-optional-raw.txt 2>&1
RIGAUDIT.EXE after || exit /b 49
sc delete QaRundA || exit /b 50
sc delete QaRundP || exit /b 50
sc qc QaRundA >witness-a-deleted.txt 2>&1
sc qc QaRundP >witness-p-deleted.txt 2>&1
find "1060" witness-a-deleted.txt >nul || exit /b 50
find "1060" witness-p-deleted.txt >nul || exit /b 50
RIGAUDIT.EXE hash || exit /b 50
echo WITNESS OK
exit /b 0
