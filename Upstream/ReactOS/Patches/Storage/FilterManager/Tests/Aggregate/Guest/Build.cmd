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
setlocal
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" (echo Use an x64 VS/WDK Native Tools prompt. & exit /b 2)
set "km=%WindowsSdkDir%Include\%WindowsSDKVersion%km"
set "kl=%WindowsSdkDir%Lib\%WindowsSDKVersion%km\x64"
if not exist "%km%\ntifs.h" (echo No matching x64 WDK. & exit /b 2)
for %%d in ("%~dp0..\..\..\..\..\..\..\..\OutDir\FilterManager-Aggregate-QA\x64") do set "out=%%~fd"
if not "%~1"=="" set "out=%~f1"
if not exist "%out%\tmp\." mkdir "%out%\tmp" || exit /b 1
set "TEMP=%out%\tmp"
set "TMP=%TEMP%"
pushd "%out%" || exit /b 1
echo VC=%VCToolsVersion% Kit=%WindowsSDKVersion% Arch=%VSCMD_ARG_TGT_ARCH%
call "%~dp0..\..\UserMode\Build.cmd" "%out%" || goto failed
rem Apply the downlevel native subsystem to both unchanged BuildMini links.
set "_LINK_=/subsystem:native,5.02 /incremental:no /Brepro"
call "%~dp0..\..\Lifecycle\BuildMini.cmd" "%out%" || goto failed
call "%~dp0..\..\Lifecycle\BuildMini.cmd" "%out%" --query || goto failed
cl /nologo /TC /c /W4 /WX /O1 /Oi /Zl /GS /kernel /D_AMD64_ /DAMD64 /D_WIN32_WINNT=0x0502 /DNTDDI_VERSION=0x05020100 /external:I"%km%" /external:W0 /FoPeer.obj "%~dp0Peer.c" || goto failed
link /nologo /driver /subsystem:native,5.02 /nodefaultlib /entry:GsDriverEntry /out:QAAGPEER.sys Peer.obj /libpath:"%kl%" ntoskrnl.lib BufferOverflowK.lib || goto failed
for %%f in (QAAGPEER.sys LifeMini.sys LifeQuery.sys FltUserProbe.exe) do (
    dumpbin /nologo /headers /imports "%%f" > "%%f.pe.txt" || goto failed
)
popd
exit /b 0
:failed
popd
exit /b 1
