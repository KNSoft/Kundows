@echo off
setlocal
if /i not "%SystemRoot%"=="C:\ReactOS" exit /b 2
if /i not "%PROCESSOR_ARCHITECTURE%"=="AMD64" exit /b 2
cd /d C:\REGIRQL || exit /b 2
if exist setup.rc exit /b 2
call :main >setup.log 2>&1
set "rc=%errorlevel%"
>setup.rc echo %rc%
type setup.log
exit /b %rc%

:main
echo [mounted components: SHA-256 readback]
RIGAUDIT.EXE hash || exit /b 10
echo [boot: MP/HAL and live SCM image]
RIGAUDIT.EXE boot || exit /b 11
echo [new service names only]
sc qc RegPassive >passive-unclaimed.txt 2>&1
sc qc RegApc >apc-unclaimed.txt 2>&1
type passive-unclaimed.txt
type apc-unclaimed.txt
find "1060" passive-unclaimed.txt >nul || exit /b 12
find "1060" apc-unclaimed.txt >nul || exit /b 12
sc query FltMgr >manager-initial.txt 2>&1 || exit /b 13
type manager-initial.txt
find "STOPPED" manager-initial.txt >nul || exit /b 13
sc start FltMgr || exit /b 14
sc query FltMgr >manager-running.txt 2>&1 || exit /b 14
type manager-running.txt
find "RUNNING" manager-running.txt >nul || exit /b 14
echo [before: public aggregate enumeration is empty]
RIGAUDIT.EXE before >before.txt 2>&1 || exit /b 15
type before.txt
sc create RegPassive type= filesys start= demand depend= FltMgr group= "FSFilter Activity Monitor" binPath= "system32\drivers\RegPassive.sys" || exit /b 16
sc create RegApc type= filesys start= demand depend= FltMgr group= "FSFilter Activity Monitor" binPath= "system32\drivers\RegApc.sys" || exit /b 16
set "P=HKLM\SYSTEM\CurrentControlSet\Services\RegPassive\Instances"
set "A=HKLM\SYSTEM\CurrentControlSet\Services\RegApc\Parameters\Instances"
reg add "%P%" /v DefaultInstance /t REG_SZ /d Selected /f || exit /b 17
reg add "%P%\Selected" /v Altitude /t REG_SZ /d 0123456.8110 /f || exit /b 17
reg add "%P%\Selected" /v Flags /t REG_DWORD /d 1 /f || exit /b 17
reg add "%A%" /v DefaultInstance /t REG_SZ /d Selected /f || exit /b 17
reg add "%A%\Selected" /v Altitude /t REG_SZ /d 0123456.8120 /f || exit /b 17
reg add "%A%\Selected" /v Flags /t REG_DWORD /d 1 /f || exit /b 17
sc qc RegPassive >passive-config.txt 2>&1 || exit /b 18
sc qc RegApc >apc-config.txt 2>&1 || exit /b 18
reg query "%P%" /s >passive-reg.txt 2>&1 || exit /b 19
reg query "%A%" /s >apc-reg.txt 2>&1 || exit /b 19
type passive-config.txt
type apc-config.txt
type passive-reg.txt
type apc-reg.txt
echo SETUP OK
exit /b 0
