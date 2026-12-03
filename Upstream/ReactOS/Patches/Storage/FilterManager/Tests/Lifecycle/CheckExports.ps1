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
param([Parameter(Mandatory)][string]$Source, [Parameter(Mandatory)][string]$Build)
$ErrorActionPreference = 'Stop'
$pin = '4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6'
$spec = git -C $Source show "${pin}:drivers/filters/fltmgr/fltmgr.spec"
if ($LASTEXITCODE) { throw "Cannot read pinned spec" }
$names = @($spec | ForEach-Object { if ($_ -match '^\s*@\s+stdcall\s+(\w+)\(') { $Matches[1] } })
if ($names.Count -ne 23) { throw "Unexpected baseline" }
$expected = $names + @('FltLoadFilter', 'FltUnloadFilter', 'FltObjectReference')
function ExportMap($path) {
    $rows = @{}
    $dump = dumpbin /nologo /exports $path
    if ($LASTEXITCODE) { throw "Cannot read PE exports: $path" }
    foreach ($line in $dump) {
        if ($line -match '^\s*(\d+)\s+[0-9A-Fa-f]+\s+[0-9A-Fa-f]+\s+(\w+)') { $rows[[int]$Matches[1]] = $Matches[2] }
    }
    return $rows
}
$mgr = ExportMap (Join-Path $Build 'drivers/filters/fltmgr/fltmgr.sys')
for ($i = 0; $i -lt $expected.Count; ++$i) {
    if ($mgr[$i + 1] -cne $expected[$i]) { throw "Ordinal $($i + 1): expected $($expected[$i]), found $($mgr[$i + 1])" }
}
$nt = ExportMap (Join-Path $Build 'ntoskrnl/ntoskrnl.exe')
if ($nt.Values -cnotcontains 'IopUnloadDemandFsDriver') { throw 'Missing kernel commit worker' }
"PASS: 23/23 pin ordinal/name pairs; 24-26 and the private kernel export present."
