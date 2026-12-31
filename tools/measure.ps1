# Sample one running MouseCell process without opening the HID interface.
param([int]$Seconds = 60)
$ErrorActionPreference = 'Stop'
if ($Seconds -lt 2) { throw 'At least two seconds are required for a pair of samples.' }

$process = Get-Process -Name MouseCell
if ($process.Count -ne 1) { throw 'Expected a single MouseCell instance.' }

if (-not ('MouseCellCounter' -as [type])) {
    Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;

public static class MouseCellCounter {
    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool QueryProcessCycleTime(IntPtr handle, out ulong cycles);

    [DllImport("user32.dll")]
    public static extern int GetGuiResources(IntPtr handle, int flag);

    public static ulong Cycles(IntPtr handle) {
        ulong cycles;
        if (!QueryProcessCycleTime(handle, out cycles))
            throw new InvalidOperationException();
        return cycles;
    }
}
"@
}

$version = (Get-Item -LiteralPath $process.Path).VersionInfo.ProductVersion
$filter = "IDProcess=$($process.Id)"
$first = Get-CimInstance Win32_PerfRawData_PerfProc_Process -Filter $filter
$process.Refresh()
$start = $process.CPU
$initialCycles = [MouseCellCounter]::Cycles($process.Handle)
$timer = [Diagnostics.Stopwatch]::StartNew()

$rows = for ($i = 0; $i -le $Seconds; $i += 2) {
    $delay = [int](1000 * $i - $timer.Elapsed.TotalMilliseconds)
    if ($delay -gt 0) { Start-Sleep -Milliseconds $delay }
    $sample = Get-CimInstance Win32_PerfRawData_PerfProc_Process -Filter $filter
    if (!$sample) { throw 'MouseCell stopped during measurement.' }

    [pscustomobject]@{
        Version  = $version
        Seconds  = [Math]::Round($timer.Elapsed.TotalSeconds, 3)
        Private  = $sample.WorkingSetPrivate
        Resident = $sample.WorkingSet
        Commit   = $sample.PrivateBytes
        Threads  = $sample.ThreadCount
        Handles  = $sample.HandleCount
        Cycles   = [MouseCellCounter]::Cycles($process.Handle) - $initialCycles
        GDI      = [MouseCellCounter]::GetGuiResources($process.Handle, 0)
        USER     = [MouseCellCounter]::GetGuiResources($process.Handle, 1)
        CPU100ns = [long]$sample.PercentProcessorTime - [long]$first.PercentProcessorTime
    }
}

$process.Refresh()
$delta = $process.CPU - $start
$elapsed = $timer.Elapsed.TotalSeconds
$dir = Join-Path (Split-Path -Parent $PSScriptRoot) 'build\measurements'
New-Item -ItemType Directory -Path $dir -Force | Out-Null
$file = Join-Path $dir "idle-$version-$(Get-Date -Format yyyyMMdd-HHmmss).csv"
$rows | Export-Csv -LiteralPath $file -Encoding utf8 -NoClobber
Write-Output "Samples: $file"

[pscustomobject]@{
    Version       = $version
    Seconds       = $elapsed
    CPUPercent    = $delta * 100 / ([Environment]::ProcessorCount * $elapsed)
    CPUSeconds    = $delta
    Cycles        = $rows[-1].Cycles
    AvgPrivateMiB = ($rows | Measure-Object Private -Average).Average / 1MB
    MaxPrivateMiB = ($rows | Measure-Object Private -Maximum).Maximum / 1MB
    AvgTotalMiB   = ($rows | Measure-Object Resident -Average).Average / 1MB
    GDI           = $rows[-1].GDI
    USER          = $rows[-1].USER
    HandleDelta   = $rows[-1].Handles - $rows[0].Handles
} | Format-List
