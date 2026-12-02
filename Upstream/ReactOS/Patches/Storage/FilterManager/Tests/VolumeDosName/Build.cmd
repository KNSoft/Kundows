@echo off
rem Copyright (c) 2026 Kundows contributors. SPDX-License-Identifier: MIT. See LICENSE.txt.
setlocal
if "%~2"=="" goto usage
if not exist "%~1\dll\win32\fltlib\volume.c" goto usage
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" if /i not "%VSCMD_ARG_TGT_ARCH%"=="x86" goto usage
if not exist "%~2\" mkdir "%~2" || exit /b 1
set "common=/nologo /TC /W4 /WX /O1 /Oi /D_WIN32_WINNT=0x0502 /DNTDDI_VERSION=0x05020100"
cl %common% /GS- /Zl /Fo"%~2\Probe.obj" /Fe"%~2\VDN.exe" "%~dp0Probe.c" /link /nodefaultlib /entry:entry /subsystem:console,5.02 /incremental:no /Brepro kernel32.lib user32.lib fltLib.lib || exit /b 1
cl %common% /MT /I"%~1\dll\win32\fltlib" /Fo"%~2\Fixture.obj" /Fe"%~2\Fixture.exe" "%~dp0Fixture.c" /link /incremental:no /Brepro || exit /b 1
"%~2\Fixture.exe"
exit /b %errorlevel%
:usage
echo In an x64 or x86 VS prompt: Build.cmd private-patched-source output-directory 1>&2
exit /b 2
