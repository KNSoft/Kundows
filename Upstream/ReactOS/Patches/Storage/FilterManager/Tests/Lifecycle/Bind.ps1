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

function Slice([string]$src, [string]$first, [string]$end) {
    $a = $src.IndexOf($first, [StringComparison]::Ordinal)
    if ($a -lt 0) { throw "No start: $first" }
    if (!$end) { return $src.Substring($a) }
    $b = $src.IndexOf($end, $a + $first.Length, [StringComparison]::Ordinal)
    if ($b -lt 0) { throw "No end: $end" }
    return $src.Substring($a, $b - $a)
}
$dir = 'drivers/filters/fltmgr'
$h = Read-Unit "$dir/fltmgrint.h"
Write-Include 'types.inc' @(
    (Slice $h 'typedef enum _FLT_OBJECT_FLAGS' 'typedef struct _FLT_TYPE')
    (Slice $h 'typedef struct _FLT_FILTER   //' 'typedef enum _FLT_INSTANCE_FLAGS')
)
$registry = Read-Unit "$dir/Registry.c"
$object = Read-Unit "$dir/Object.c"
$filter = Read-Unit "$dir/Filter.c"
$unload = Read-Unit "$dir/Unload.c"
$context = Read-Unit "$dir/Context.c"
$io = Read-Unit 'ntoskrnl/io/iomgr/driver.c'
$key = [regex]::Match((Read-Unit 'sdk/include/ndk/iotypes.h'), '(?m)^#define IOP_FILTER_STOP_KEY\([^\n]+')
if (!$key.Success) { throw 'Missing service-stop protocol key' }
Write-Include 'stop-key.inc' $key.Value
$volume = Read-Unit 'ntoskrnl/io/iomgr/volume.c'
$interface = Read-Unit "$dir/Interface.c"
# The executive wait block and refcount algorithm are from ReactOS too.
Write-Include 'rundown.inc' (Functions (Read-Unit 'ntoskrnl/ex/rundown.c') @(
    'BOOLEAN ExfAcquireRundownProtection', 'VOID ExfInitializeRundownProtection',
    'VOID ExfRundownCompleted', 'VOID ExfReleaseRundownProtection', 'VOID ExfWaitForRundownProtectionRelease'))
Write-Include 'routines.inc' @(
    (Slice $registry '#define REG_SERVICES_KEY' '/* INTERNAL FUNCTIONS')
    (Functions $registry @('NTSTATUS FltpOpenFilterServicesKey', 'NTSTATUS FltpReadRegistryValue'))
    (Functions $object @('VOID FltpExInitializeRundownProtection', 'BOOLEAN FltpExAcquireRundownProtection',
        'BOOLEAN FltpExReleaseRundownProtection', 'VOID FLTAPI FltObjectDereference',
        'NTSTATUS FLTAPI FltObjectReference', 'ULONG FltpObjectPointerReference', 'VOID FltpObjectPointerDereference'))
    (Functions (Read-Unit "$dir/Lib.c") @('VOID FltpFreeUnicodeString'))
    (Functions $context @('NTSTATUS FltpRegisterContexts'))
    (Slice $filter 'LIST_ENTRY FilterList;' "static`nNTSTATUS")
    (Functions $filter @('static BOOLEAN SplitAltitude', 'static LONG CompareAltitudeDigits', 'static LONG CompareAltitude',
        'static NTSTATUS ReadRegistryString', 'static NTSTATUS GetFilterAltitude'))
    # Only the fake reader thread handle is closed here; normal registry handles keep their own accounting.
    ((Read-Unit "$dir/RegistrationConfig.inc").Replace('ZwClose(Reader->Thread)', 'CloseReaderHandle(Reader->Thread)'))
    (Functions $filter @(
        'NTSTATUS FltpInitializeFilterList', 'VOID FltpEnableRegistration', 'BOOLEAN FltpRegistrationReady',
        'VOID FltpDeleteFilterList', 'NTSTATUS FLTAPI FltRegisterFilter', 'VOID FLTAPI FltUnregisterFilter',
        'NTSTATUS FLTAPI FltStartFiltering'))
    (Slice $unload 'typedef NTSTATUS (NTAPI *PFLTP_NOTIFY_UNLOAD)' '')
    ([regex]::Match($io, '(?m)^enum \{ IopFsNotEligible[^;]+;').Value)
    (Functions $io @('static PIOP_FS_UNLOAD IopGetFilterStop', 'static BOOLEAN NTAPI IopMarkUnloadPending',
        'static NTSTATUS IopReadServiceDword', 'NTSTATUS IopGetDriverNames', 'NTSTATUS NTAPI IopUnloadDemandFsDriver',
        'static VOID IopFinishServiceLoad', 'static BOOLEAN IopSuffixUnicodeString', 'static BOOLEAN IopTryUnloadFsService',
        'NTSTATUS NTAPI IopUnloadDriver', 'static VOID NTAPI IopLoadUnloadDriverWorker'))
    (Functions $interface @('static VOID FltpDetachControlDevice', 'static NTSTATUS FltpAttachDeviceObject',
        'static BOOLEAN FltpIsAttachedToDevice', 'static NTSTATUS FltpAttachToFileSystemDevice',
        'static VOID FltpDetachFromFileSystemDevice'))
)
# Actual boot caller cleanup (there is no demand-worker handoff in this path).
$init = Functions $io @('NTSTATUS IopInitializeDriverModule')
Write-Include 'load-names.inc' (Slice $init "    if (DemandFs)" '    /* Obtain the registry path')
Write-Include 'load.inc' (Functions $io @('NTSTATUS IopLoadDriver'))
Write-Include 'dispatch-work.inc' (Functions $io @('static NTSTATUS IopDoLoadUnloadDriver'))
Write-Include 'scm.inc' (Functions (Read-Unit 'base/system/services/driver.c') @(
    'static DWORD ScmLoadDriver', 'static DWORD ScmUnloadDriver', 'static DWORD ScmGetDriverStatus',
    'DWORD ScmStartDriver', 'DWORD ScmControlDriver'))
Write-Include 'rpc.inc' (Functions (Read-Unit 'base/system/services/rpcserver.c') @('DWORD WINAPI RControlService'))
Write-Include 'api.inc' (Functions (Read-Unit 'dll/win32/advapi32/service/scm.c') @('BOOL WINAPI ControlService'))
Write-Include 'by-handle.inc' (Slice $init '/* Now reference it */' '    if (!NT_SUCCESS(Status))')
$boot = Functions $io @('static BOOLEAN IopInitializeBuiltinDriver')
Write-Include 'boot-release.inc' (Slice $boot '/* Remove extra reference from IopInitializeDriverModule */' '    return deviceAdded;')
if (Test-Path (Join-Path $Source "$dir/Query.c")) {
    $Options += '/DLIFE_COMBINED'
    $query = Read-Unit "$dir/Query.c"
    $parts = @(Functions $query @(
        'static NTSTATUS FltpReferenceListedFilter', 'static BOOLEAN FltpEqualFilterNames',
        'static PFLT_FILTER FltpFindFilterByName', 'NTSTATUS FLTAPI FltGetFilterFromName',
        'NTSTATUS FLTAPI FltEnumerateFilters', 'static NTSTATUS FltpGetFilterInformation',
        'NTSTATUS FLTAPI FltGetFilterInformation'))
    if ($h.Contains('#define FLTMGR_AGGREGATE_INDEX')) {
        $query = Read-Unit "$dir/AggregateIndex.inc"
    }
    if ($query.Contains('FltpQueryMiniIndex(')) {
        $Options += '/DLIFE_AGGREGATE'
        $parts += Functions $volume @('NTSTATUS NTAPI IoRegisterFsRegistrationChange',
            'VOID NTAPI IoUnregisterFsRegistrationChange', 'NTSTATUS NTAPI IoEnumerateRegisteredFiltersList')
        $parts += Functions $query @('NTSTATUS FltpQueryMiniIndex')
        $parts += Functions (Read-Unit "$dir/Aggregate.c") @('static NTSTATUS FltpWriteLegacyBasic',
            'static NTSTATUS FltpQueryBasicRow', 'NTSTATUS FltpQueryAggregateBasic')
    }
    $parts += Functions $query @('NTSTATUS FLTAPI FltEnumerateFilterInformation')
    Write-Include 'lookup.inc' $parts
}
