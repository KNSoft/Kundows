@echo off
rem Copyright (c) 2026 Kundows contributors. SPDX-License-Identifier: MIT
rem Host only: rebuild both guest inputs; never install or open them here.
setlocal
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" (echo Use an x64 VS/WDK prompt. & exit /b 2)
for %%d in ("%~dp0..\..\..\..\..\..\..\OutDir\FilterManager-Fixture-QA") do set "root=%%~fd"
if not "%~1"=="" set "root=%~f1"
set "out=%root%\x64"
call "%~dp0..\Aggregate\Guest\Build.cmd" "%out%" || exit /b 1
set "TEMP=%out%\tmp"
set "TMP=%TEMP%"
set "km=%WindowsSdkDir%Include\%WindowsSDKVersion%km"
set "kl=%WindowsSdkDir%Lib\%WindowsSDKVersion%km\x64"
pushd "%out%" || exit /b 1
cl /nologo /TC /c /W4 /WX /O1 /Oi /Zl /GS /kernel /D_AMD64_ /DAMD64 /D_WIN32_WINNT=0x0502 /DNTDDI_VERSION=0x05020100 /external:I"%km%" /external:W0 /FoVetoMini.obj "%~dp0VetoMini.c" || goto failed
link /nologo /driver /subsystem:native,5.02 /nodefaultlib /incremental:no /Brepro /entry:GsDriverEntry /out:QAUNMINI.sys VetoMini.obj /libpath:"%kl%" fltmgr.lib ntoskrnl.lib BufferOverflowK.lib || goto failed
dumpbin /nologo /headers /imports QAUNMINI.sys > QAUNMINI.sys.pe.txt || goto failed
popd
exit /b 0
:failed
popd
exit /b 1
