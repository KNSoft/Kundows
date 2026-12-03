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
if "%~1"=="" (echo Usage: BuildMini.cmd private-output-directory [--query] & exit /b 2)
set "arch=%VSCMD_ARG_TGT_ARCH%"
set "entry=GsDriverEntry"
if /i "%arch%"=="x86" set "entry=GsDriverEntry@8"
if /i "%arch%"=="x64" (set "cpu=/D_AMD64_ /DAMD64") else if /i "%arch%"=="x86" (set "cpu=/D_X86_ /Di386 /Gz") else (echo Use an x64 or x86 VS/WDK developer prompt & exit /b 2)
set "base=LifeMini"
set "query="
if /i "%~2"=="--query" (set "base=LifeQuery"&set "query=/DLIFE_QUERY")
set "inc=%WindowsSdkDir%Include\%WindowsSDKVersion%km"
set "libdir=%WindowsSdkDir%Lib\%WindowsSDKVersion%km\%arch%"
if not exist "%inc%\fltKernel.h" exit /b 2
if not exist "%libdir%\fltmgr.lib" (echo Select a WDK with %arch% kernel import libraries & exit /b 2)
if not exist "%~1\." mkdir "%~1" || exit /b 2
cl /nologo /TC /c /W3 /Z7 /Od /GS /kernel %cpu% /D_WIN32_WINNT=0x0502 /DNTDDI_VERSION=0x05020100 %query% /I"%inc%" /Fo"%~1\%base%.obj" "%~dp0LifeMini.c" || exit /b 1
link /nologo /driver /subsystem:native /debug /nodefaultlib /entry:%entry% /out:"%~1\%base%.sys" "%~1\%base%.obj" /libpath:"%libdir%" fltmgr.lib ntoskrnl.lib BufferOverflowK.lib
exit /b %errorlevel%
