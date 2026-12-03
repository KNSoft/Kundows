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
rem Run from an x64 or x86 MSVC developer prompt with the Windows SDK.
if /i "%VSCMD_ARG_TGT_ARCH%"=="x64" goto build
if /i "%VSCMD_ARG_TGT_ARCH%"=="x86" goto build
echo Open an x64 or x86 Native Tools Command Prompt. 1>&2
exit /b 1
:build
set "out=%~1"
if not defined out set "out=%~dp0..\..\..\..\..\..\..\OutDir\FltUserProbe\%VSCMD_ARG_TGT_ARCH%"
if not exist "%out%" mkdir "%out%" || exit /b 1
cl /nologo /TC /W4 /WX /O1 /Oi /GS- /Zl /D_WIN32_WINNT=0x0600 /DNTDDI_VERSION=0x06000000 /Fo"%out%\FltUserProbe.obj" /Fe"%out%\FltUserProbe.exe" "%~dp0FltUserProbe.c" /link /nodefaultlib /entry:entry /subsystem:console,5.02 /incremental:no /Brepro kernel32.lib user32.lib fltLib.lib
exit /b %errorlevel%
