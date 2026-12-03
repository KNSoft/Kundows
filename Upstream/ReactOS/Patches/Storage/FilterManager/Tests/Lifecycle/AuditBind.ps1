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
. (Join-Path $PSScriptRoot 'Bind.ps1')

# Execute the named load's real flag fixup, real ready call and routine, and
# normal reinit bit writers. The host still models DriverEntry and the I/O DB.
Write-Include 'ready.inc' (Functions (Read-Unit 'ntoskrnl/io/iomgr/device.c') @(
    'VOID NTAPI IopReadyDeviceObjects'))
$initialization = Functions $io @('NTSTATUS IopInitializeDriverModule')
Write-Include 'legacy-fixup.inc' (Slice $initialization '    /* HACK: We''re going to say' '    /* Windows does this fixup')
Write-Include 'load-ready.inc' (Slice $initialization '    /* Set the driver as initialized */' '    return STATUS_SUCCESS;')
Write-Include 'reinit.inc' (Functions $io @(
    'VOID NTAPI IoRegisterDriverReinitialization', 'VOID NTAPI IopReinitializeDrivers'))
$driverFlags = Read-Unit 'sdk/include/xdk/iotypes.h'
Write-Include 'driver-flags.inc' @(
    [regex]::Matches($driverFlags, '(?m)^#define DRVO_(INITIALIZED|REINIT_REGISTERED|BOOTREINIT_REGISTERED)\s+0x[0-9A-Fa-f]+') |
    ForEach-Object { $_.Value }
)
