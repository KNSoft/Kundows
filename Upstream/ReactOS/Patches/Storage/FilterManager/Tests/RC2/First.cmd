@echo off
setlocal enableextensions
if /i not "%SystemRoot%"=="C:\ReactOS" goto guard
if /i not "%PROCESSOR_ARCHITECTURE%"=="AMD64" goto guard
if /i "%~d0"=="C:" goto guard
if exist C:\FLTQA goto guard
if exist "%~dp0fltlib.dll" goto guard
if not exist "%~dp0RC2HASH.TXT" goto guard
if not exist "%~dp0PROBE.EXE" goto guard
if not exist "%~dp0CURSOR.EXE" goto guard
set "rid=%~1"
if not "%~2"=="" goto guard
if not "%rid:~0,18%"=="Kundows-FltQA-ROS-" goto guard
set "suffix=%rid:~18%"
if "%suffix:~11,1%"=="" goto guard
if not "%suffix:~12%"=="" goto guard
for /f "delims=0123456789abcdef" %%c in ("%suffix%") do goto guard
for /f "usebackq delims=" %%h in ("%~dp0RC2HASH.TXT") do set "h=%%h"
if "%h:~63,1%"=="" goto guard
if not "%h:~64%"=="" goto guard
reg query "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion" /v ProductName | find "ReactOS" >nul
if errorlevel 1 goto guard
md C:\FLTQA || goto guard
cd /d C:\FLTQA || goto guard
>RUNID.TXT echo %rid%
>>RUNID.TXT echo %h%
copy /b "%~dp0PROBE.EXE" PROBE.EXE >nul || exit /b 1
copy /b "%~dp0CURSOR.EXE" CURSOR.EXE >nul || exit /b 1
ver >fixture.txt
echo %SystemRoot% %USERNAME% %COMPUTERNAME% %PROCESSOR_ARCHITECTURE% >>fixture.txt
reg query "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion" /v BuildLab >>fixture.txt
reg query HKLM\SYSTEM\Setup /v SystemSetupInProgress >>fixture.txt
reg query HKLM\SYSTEM\CurrentControlSet\Services\fltmgr >service.txt 2>&1
sc qc fltmgr >config.txt 2>&1
sc query fltmgr >scm.txt 2>&1
dir /a /s /b C:\fltmgr.sys >sysfind.txt 2>&1
dir /a /s /b C:\fltlib.dll >dllfind.txt 2>&1
dir /a /s /b C:\fltmc.exe >clifind.txt 2>&1
whoami >token.txt 2>&1
echo First desktop inventory; no provider, CLI or kmtest ran.> FIRST.TXT
echo Captured. Shut down normally. Verify pulled installed.json before second-stage QA.
exit /b 0
:guard
echo Usage: FIRST.CMD Kundows-FltQA-ROS-12lowerhex from RC2 FIRST CD on a fresh C:\ReactOS desktop.
exit /b 2
