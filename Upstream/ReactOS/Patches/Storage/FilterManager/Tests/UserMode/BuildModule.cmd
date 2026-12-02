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
if "%~2"=="" goto usage
if not exist "%~1\toolchain-msvc.cmake" goto usage
if not defined VSINSTALLDIR goto usage
set "arch="
if /i "%VSCMD_ARG_TGT_ARCH%"=="x64" set "arch=amd64"
if /i "%VSCMD_ARG_TGT_ARCH%"=="x86" set "arch=i386"
if not defined arch goto usage
if not defined ROSBE_ROOT set "ROSBE_ROOT=%SystemDrive%\RosBE"
set "PATH=%VSINSTALLDIR%Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%VSINSTALLDIR%Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%ROSBE_ROOT%\bin;%PATH%"
set "M4=%ROSBE_ROOT%\bin\m4.exe"
set "BISON_PKGDATADIR=%ROSBE_ROOT%\share\bison"
set "rb=%ROSBE_ROOT:\=/%"
cmake -G Ninja -S "%~f1" -B "%~f2" -DCMAKE_TOOLCHAIN_FILE=toolchain-msvc.cmake -DARCH=%arch% -DCMAKE_BUILD_TYPE=Debug -DDLL_EXPORT_VERSION=0x600 "-DBISON_EXECUTABLE=%rb%/bin/bison.exe" "-DFLEX_EXECUTABLE=%rb%/bin/flex.exe" "-DCMAKE_HOST_TOOLS_EXTRA_ARGS:STRING=-DBISON_EXECUTABLE=%rb%/bin/bison.exe;-DFLEX_EXECUTABLE=%rb%/bin/flex.exe" || exit /b 1
cmake --build "%~f2" --target fltlib --parallel 4
exit /b %errorlevel%
:usage
echo From an x64/x86 MSVC developer prompt: BuildModule.cmd sandbox-source build-directory 1>&2
exit /b 1
