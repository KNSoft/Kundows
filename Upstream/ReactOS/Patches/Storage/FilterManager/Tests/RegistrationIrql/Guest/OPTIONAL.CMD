@echo off
setlocal
if /i not "%SystemRoot%"=="C:\ReactOS" exit /b 2
cd /d C:\REGIRQL || exit /b 2
if exist optional.rc exit /b 2
find "IRQL WITNESS OK" witness.log >nul || exit /b 2
find "FilterUnload(QaRundP)=80070522" witness.log >nul || exit /b 2
call :main >optional.log 2>&1
set "rc=%errorlevel%"
>optional.rc echo %rc%
type optional.log
exit /b %rc%

:main
set "P=HKLM\SYSTEM\CurrentControlSet\Services\QaRundP\Parameters\Witness"
set "M=C:\ReactOS\system32\fltmc.exe"
RIGAUDIT.EXE hash || exit /b 61
RUNDPROBE.EXE p || exit /b 61
reg query "%P%" /s >optional-before.txt 2>&1
find "OptionalVeto" optional-before.txt >nul
if not errorlevel 1 exit /b 62
find "OptionalAllow" optional-before.txt >nul
if not errorlevel 1 exit /b 62
reg query "%P%" /v AllowOptional
echo [veto by own loaded mini via installed FltMC]
"%M%" unload QaRundP >optional-veto-cli.txt 2>&1
>optional-veto-cli.rc echo %errorlevel%
type optional-veto-cli.txt
find /i "801f0010" optional-veto-cli.txt >nul || exit /b 63
RUNDPROBE.EXE p || exit /b 63
reg query "%P%" /v OptionalVeto >optional-veto-record.txt 2>&1 || exit /b 63
type optional-veto-record.txt
sc query QaRundP >optional-running.txt 2>&1
type optional-running.txt
find "RUNNING" optional-running.txt >nul || exit /b 63
echo [same load: allow and issue ordinary optional unload again]
reg add "%P%" /v AllowOptional /t REG_DWORD /d 1 /f || exit /b 64
"%M%" unload QaRundP >optional-allow-cli.txt 2>&1
>optional-allow-cli.rc echo %errorlevel%
type optional-allow-cli.txt
reg query "%P%" /v OptionalAllow >optional-allow-record.txt 2>&1 || exit /b 64
type optional-allow-record.txt
sc interrogate QaRundP >optional-stopped.txt 2>&1
type optional-stopped.txt
find "STOPPED" optional-stopped.txt >nul || exit /b 64
RIGAUDIT.EXE after >optional-after.txt 2>&1 || exit /b 64
type optional-after.txt
sc delete QaRundA || exit /b 65
sc delete QaRundP || exit /b 65
sc qc QaRundA >optional-a-deleted.txt 2>&1
sc qc QaRundP >optional-p-deleted.txt 2>&1
find "1060" optional-a-deleted.txt >nul || exit /b 65
find "1060" optional-p-deleted.txt >nul || exit /b 65
RIGAUDIT.EXE hash || exit /b 65
echo OPTIONAL OK
exit /b 0
