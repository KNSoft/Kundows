# Copyright (c) 2026 Kundows contributors
# SPDX-License-Identifier: MIT
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in all
# copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.

[CmdletBinding()]
param(
    [string]$RosBE = 'C:\RosBE',
    [string]$BuildRoot = (Join-Path $env:TEMP ('kfd-' + [guid]::NewGuid().ToString('N')))
)
$ErrorActionPreference = 'Stop'
$source = Split-Path -Parent $PSScriptRoot
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products * -version '[17.0,18.0)' -property installationPath
if (!$vs) { throw 'Visual Studio 2022 with C++ desktop tools is required' }
$bin = Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin'
$cmake = Join-Path $bin 'cmake.exe'
$ctest = Join-Path $bin 'ctest.exe'
$envPath = $env:Path

function Run([string]$exe, [string[]]$arguments) {
    & $exe @arguments
    if ($LASTEXITCODE) { throw "$exe failed ($LASTEXITCODE): $arguments" }
}

foreach ($arch in 'Win32', 'x64') {
    $build = Join-Path $BuildRoot $arch
    Run $cmake @('-S', $source, '-B', $build, '-G', 'Visual Studio 17 2022', '-A', $arch)
    Run $cmake @('--build', $build, '--config', 'Release')
    Run $ctest @('--test-dir', $build, '-C', 'Release', '--output-on-failure')
}

try {
    foreach ($arch in 'i386', 'amd64') {
        $build = Join-Path $BuildRoot "free-$arch"
        $tools = Join-Path $RosBE "$arch\bin"
        $env:Path = "$tools;$RosBE\bin;$envPath"
        if ($arch -eq 'i386') {
            $cc = Join-Path $tools 'i686-w64-mingw32-gcc.exe'
            $nm = Join-Path $tools 'nm.exe'
            $objdump = Join-Path $tools 'objdump.exe'
            $machine = 'pe-i386'
        } else {
            $cc = Join-Path $tools 'x86_64-w64-mingw32-gcc.exe'
            $nm = Join-Path $tools 'x86_64-w64-mingw32-nm.exe'
            $objdump = Join-Path $tools 'x86_64-w64-mingw32-objdump.exe'
            $machine = 'pe-x86-64'
        }
        Run $cmake @('-S', $source, '-B', $build, '-G', 'Ninja', "-DCMAKE_C_COMPILER=$cc",
            '-DCMAKE_BUILD_TYPE=Release', '-DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY',
            '-DKFD_FREESTANDING=ON', '-DKFD_BUILD_TESTS=OFF')
        Run $cmake @('--build', $build, '--verbose')
        $obj = Join-Path $build 'CMakeFiles\kfd_dispatcher.dir\src\dispatcher.c.obj'
        $header = Run $objdump @('-f', $obj)
        if (!($header -match "file format $machine$")) { throw "Unexpected machine: $header" }
        $undefined = Run $nm @('-u', $obj)
        if ($undefined) { throw "Unresolved freestanding dependencies: $undefined" }
        Write-Output "$arch : $machine, no undefined symbols"
    }
} finally {
    $env:Path = $envPath
}
Write-Output "Verified. Build products: $BuildRoot"
