# Copyright (c) 2026 Kundows contributors. SPDX-License-Identifier: MIT
# Only after guest shutdown. Bind the read-only mount to the disk of this run.
[CmdletBinding()]
param([Parameter(Mandatory)][string]$Manifest)
$ErrorActionPreference = 'Stop'
$m = Get-Content -Raw -LiteralPath $Manifest | ConvertFrom-Json
if ($m.Name -notmatch '^Kundows-FltQA-ROS-[a-f0-9]{12}$' -or
    (Split-Path -Leaf $m.Dir) -ne $m.Name -or $m.VHD -ne (Join-Path $m.Dir 'os.vhdx')) { throw 'Not a QA run.' }
$vm = Get-VM -Id ([guid]$m.Id)
$disks = @(Get-VMHardDiskDrive -VM $vm)
if ($vm.Name -ne $m.Name -or $vm.State -ne 'Off' -or $disks.Count -ne 1 -or
    $disks[0].Path -ne $m.VHD -or (Get-VHD -Path $m.VHD).Attached) { throw 'Need the stopped owner VM and its detached, private disk.' }
$dst = (New-Item -ItemType Directory -Path (Join-Path (Split-Path -Parent (Resolve-Path -LiteralPath $Manifest).Path) ('pull-' + [guid]::NewGuid().ToString('N').Substring(0,8)))).FullName
$disk = Mount-VHD -Path $m.VHD -ReadOnly -NoDriveLetter -PassThru
try {
    $part = Get-Partition -DiskNumber $disk.DiskNumber -PartitionNumber 1
    $root = ($part | Get-Volume).Path
    if (!$root -or !$root.StartsWith('\\?\Volume{')) { throw 'Guest volume has no filesystem path.' }
    $qa = [IO.Path]::Combine($root, 'FLTQA')
    $rid = [IO.File]::ReadAllLines([IO.Path]::Combine($qa, 'RUNID.TXT'))
    if ($rid[0] -ne $m.Name -or $rid[1] -ne $m.InstallerSHA256) { throw 'Guest/run mismatch.' }
    foreach ($f in [IO.Directory]::GetFiles($qa)) {
        $leaf = [IO.Path]::GetFileName($f)
        if ($leaf -match '\.(txt|rc)$') { [IO.File]::Copy($f, (Join-Path $dst $leaf)) }
    }
    $rc = [IO.Path]::Combine($root, 'FMRC1')
    if ([IO.Directory]::Exists($rc)) {
        $rcOut = (New-Item -ItemType Directory -Path (Join-Path $dst 'FMRC1')).FullName
        foreach ($f in [IO.Directory]::GetFiles($rc)) {
            $leaf = [IO.Path]::GetFileName($f)
            if ($leaf -match '\.(txt|rc|state|before|after|stop|end|own)$') {
                [IO.File]::Copy($f, (Join-Path $rcOut $leaf))
            }
        }
    }
    $files = @('FLTQA\PROBE.EXE', 'FLTQA\CURSOR.EXE', 'ReactOS\system32\ntoskrnl.exe', 'ReactOS\system32\fltlib.dll', 'ReactOS\system32\drivers\fltmgr.sys',
        'ReactOS\system32\fltmc.exe', 'ReactOS\bin\kmtest.exe', 'ReactOS\bin\kmtest_drv.sys',
        'ReactOS\bin\FltMgrLoad_drv.sys', 'ReactOS\bin\fltmgr_create.sys', 'ReactOS\bin\fltmgrreg_drv.sys',
        'ReactOS\system32\drivers\QAFLTA.sys', 'ReactOS\system32\drivers\QAFLTB.sys', 'ReactOS\system32\drivers\QAFLTC.sys',
        'ReactOS\system32\drivers\QAFLTPh.sys', 'FLTQA\KM\kmtest.exe', 'FLTQA\KM\kmtest_drv.sys')
    $rows = foreach ($rel in $files) {
        $file = [IO.Path]::Combine($root, $rel)
        if (![IO.File]::Exists($file)) { [pscustomobject]@{Path=$rel; Present=$false}; continue }
        $stream = [IO.File]::OpenRead($file)
        try {
            $reader = [IO.BinaryReader]::new($stream)
            $stream.Position = 0x3c
            $stream.Position = $reader.ReadUInt32() + 4
            $machine = $reader.ReadUInt16()
            $stream.Position = 0
            $sum = (Get-FileHash -InputStream $stream -Algorithm SHA256).Hash
        } finally { $stream.Dispose() }
        [pscustomobject]@{Path=$rel; Present=$true; Machine=('0x{0:X4}' -f $machine); SHA256=$sum
            FileVersion=[Diagnostics.FileVersionInfo]::GetVersionInfo($file).FileVersion}
    }
    $rows | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $dst 'installed.json') -Encoding utf8
    $dbg = [IO.FileInfo]::new([IO.Path]::Combine($root, 'ReactOS\debug.log'))
    if ($dbg.Exists -and $dbg.Length -le 32MB) {
        [IO.File]::Copy($dbg.FullName, (Join-Path $dst 'guest-debug.log'))
        Select-String -Path (Join-Path $dst 'guest-debug.log') -Pattern 'LifeMini:|FltQAEnum' |
            ForEach-Object Line | Set-Content -LiteralPath (Join-Path $dst 'lifecycle.txt') -Encoding utf8
    }
    $dst
} finally { Dismount-VHD -Path $m.VHD }
