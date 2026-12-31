# Compare the same raw Windows counters for MouseCell and BatteryHub.
param([int]$Seconds = 130)
$ErrorActionPreference = 'Stop'
if ($Seconds -lt 1) { throw 'At least one second is required for a pair of samples.' }

$apps = Get-Process -Name BatteryHub, MouseCell
if ($apps.Count -ne 2) { throw 'Start exactly one instance of each app.' }
$filter = ($apps | ForEach-Object { "IDProcess=$($_.Id)" }) -join ' OR '
$logical = [Environment]::ProcessorCount
$rows = [Collections.Generic.List[object]]::new()
$timer = [Diagnostics.Stopwatch]::StartNew()

for ($i = 0; $i -le $Seconds; $i++) {
    $delay = [int](1000 * $i - $timer.Elapsed.TotalMilliseconds)
    if ($delay -gt 0) { Start-Sleep -Milliseconds $delay }
    $pair = Get-CimInstance Win32_PerfRawData_PerfProc_Process -Filter $filter
    if ($pair.Count -ne 2) { throw 'One process disappeared.' }

    foreach ($sample in $pair) {
        $rows.Add([pscustomobject]@{
            Sample     = $i
            Name       = $sample.Name
            Time100ns  = $sample.Timestamp_Sys100NS
            Cpu100ns   = $sample.PercentProcessorTime
            PrivateWS  = $sample.WorkingSetPrivate
            TotalWS    = $sample.WorkingSet
            Commit     = $sample.PrivateBytes
            Threads    = $sample.ThreadCount
            Handles    = $sample.HandleCount
            IOOther    = $sample.IOOtherOperationsPersec
            ReadBytes  = $sample.IOReadBytesPersec
            WriteBytes = $sample.IOWriteBytesPersec
            LogicalCPU = $logical
        })
    }
    if ($i % 30 -eq 0 -or $i -eq $Seconds) {
        Write-Output "Measured $i of $Seconds seconds."
    }
}

$dir = Join-Path (Split-Path -Parent $PSScriptRoot) 'build\measurements'
New-Item -ItemType Directory -Path $dir -Force | Out-Null
$file = Join-Path $dir "comparison-$(Get-Date -Format yyyyMMdd-HHmmss).csv"
$rows | Export-Csv -LiteralPath $file -Encoding utf8 -NoClobber
Write-Output "Samples: $file"

foreach ($group in ($rows | Group-Object Name)) {
    $set = $group.Group
    $first = $set[0]
    $last = $set[-1]
    $ticks = [long]$last.Time100ns - [long]$first.Time100ns
    $cpu = [long]$last.Cpu100ns - [long]$first.Cpu100ns
    if ($ticks -le 0) { throw 'No counter interval recorded.' }

    $peak = 0
    for ($j = 1; $j -lt $set.Count; $j++) {
        $prev = $set[$j - 1]
        $now = $set[$j]
        $duration = [long]$now.Time100ns - [long]$prev.Time100ns
        if ($duration -gt 0) {
            $pct = 100.0 * ([long]$now.Cpu100ns - [long]$prev.Cpu100ns) / $duration / $logical
            $peak = [Math]::Max($peak, [double]$pct)
        }
    }

    [pscustomobject]@{
        Name           = $group.Name
        ElapsedSeconds = [Math]::Round($ticks / 1e7, 2)
        CpuSeconds     = $cpu / 1e7
        AvgCPUPercent  = [Math]::Round(100.0 * $cpu / $ticks / $logical, 5)
        PeakCPUPercent = [Math]::Round($peak, 4)
        AvgPrivateMiB  = [Math]::Round(($set | Measure-Object PrivateWS -Average).Average / 1MB, 3)
        PeakPrivateMiB = [Math]::Round(($set | Measure-Object PrivateWS -Maximum).Maximum / 1MB, 3)
        AvgTotalMiB    = [Math]::Round(($set | Measure-Object TotalWS -Average).Average / 1MB, 3)
        AvgCommitMiB   = [Math]::Round(($set | Measure-Object Commit -Average).Average / 1MB, 3)
        AvgThreads     = [Math]::Round(($set | Measure-Object Threads -Average).Average, 2)
        AvgHandles     = [Math]::Round(($set | Measure-Object Handles -Average).Average, 2)
        ReadBytes      = [long]$last.ReadBytes - [long]$first.ReadBytes
        WriteBytes     = [long]$last.WriteBytes - [long]$first.WriteBytes
    }
}
