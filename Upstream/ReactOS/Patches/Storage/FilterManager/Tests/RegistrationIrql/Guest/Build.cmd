@echo off
rem Copyright (c) 2026 Kundows contributors. SPDX-License-Identifier: MIT. See ../LICENSE.txt.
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
rem Build witnesses only; no driver load, service or VM operations.
setlocal
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" goto usage
if "%~2"=="" goto usage
set "fmlib=%~f1\drivers\filters\fltmgr\libfltmgr.lib"
if not exist "%fmlib%" goto usage
if exist "%~f2" goto usage
mkdir "%~f2" || exit /b 1
pushd "%~f2" || exit /b 1
set "src=%~dp0"
set "kl=%WindowsSdkDir%Lib\10.0.22621.0\km\x64"
set "inc=%WindowsSdkDir%Include\10.0.22621.0"
set "flags=/D_AMD64_ /DAMD64 /DNT_INLINE_GET_CURRENT_IRQL /D_WIN32_WINNT=0x0502 /DNTDDI_VERSION=0x05020100"
call :mini QaRundP || goto failed
call :mini QaRundA /DRUND_APC || goto failed
set "user=/nologo /W4 /WX /O1 /MT /D_WIN32_WINNT=0x0502 /DWINVER=0x0502 /DNTDDI_VERSION=0x05020100 /DPSAPI_VERSION=1"
set "opts=/Brepro /subsystem:console,5.02"
cl %user% "%src%Audit.c" advapi32.lib psapi.lib fltlib.lib /link %opts% /out:RIGAUDIT.EXE || goto failed
cl %user% "%src%Named.c" advapi32.lib fltlib.lib /link %opts% /out:RIGNAME.EXE || goto failed
cl %user% "%src%RundUser.c" advapi32.lib fltlib.lib psapi.lib /link %opts% /out:RUNDPROBE.EXE || goto failed
popd
exit /b 0
:mini
cl /nologo /c /TC /kernel /O1 /Oi /Zl /GS /W4 /WX %flags% %2 /external:I"%inc%\km" /external:I"%inc%\shared" /external:W0 /Fo%1.obj "%src%RundMini.c" || exit /b 1
link /nologo /driver /nodefaultlib /incremental:no /Brepro /subsystem:native,5.02 /entry:GsDriverEntry %1.obj "%fmlib%" /libpath:"%kl%" BufferOverflowK.lib ntoskrnl.lib hal.lib /out:%1.sys
exit /b %errorlevel%
:failed
popd
exit /b 1
:usage
echo In an x64 VS / WDK 22621 prompt: Build.cmd matching-amd64-Ninja-build new-output-directory 1>&2
exit /b 2
