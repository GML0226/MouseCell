param(
    [switch]$Test,
    [switch]$PaintBench,
    [string]$Output = 'build\MouseCell.exe'
)

$ErrorActionPreference = 'Stop'
Push-Location -LiteralPath $PSScriptRoot
$object = "build/mousecell-$PID.res.o"
try {
    $target = gcc -dumpmachine
    if ($LASTEXITCODE -ne 0 -or $target -notlike 'x86_64-w64-mingw32*') {
        throw 'Add the x64 MinGW-w64 tools (gcc and windres) to PATH.'
    }
    New-Item -ItemType Directory -Path build -Force | Out-Null
    $flags = @('-std=c11','-O2','-Wall','-Wextra','-Werror','-Isrc')
    $libs = @('-lhid','-lcfgmgr32','-lgdi32','-lshell32','-ladvapi32','-ldwmapi','-limm32','-lole32','-luuid')
    windres -c 65001 -I assets -i assets/app.rc -O coff -o $object
    if ($LASTEXITCODE -ne 0) { throw 'Resource build failed.' }

    gcc @flags -s -municode -mwindows "-Wl,--dynamicbase,--nxcompat" src/mousecell.c $object -o $Output @libs
    if ($LASTEXITCODE -ne 0) { throw "Cannot build $Output. Check the path and close any running copy of the target." }

    if ($Test) {
        foreach ($name in 'startup_tests', 'transport_tests', 'tests', 'charge_replay') {
            $exe = ".\build\$name.exe"
            gcc @flags "tests/$name.c" $object -o $exe @libs
            if ($LASTEXITCODE -ne 0) { throw "Cannot build $name." }
            if ($name -eq 'charge_replay') {
                & $exe tests/fixtures/charge.csv
            } else {
                & $exe
            }
            if ($LASTEXITCODE -ne 0) { throw "$name failed with exit code $LASTEXITCODE." }
        }
    }

    if ($PaintBench) {
        gcc @flags tools/paint_bench.c $object -o build/paint_bench.exe @libs
        if ($LASTEXITCODE -ne 0) { throw 'Cannot build paint_bench.' }
        .\build\paint_bench.exe
        if ($LASTEXITCODE -ne 0) { throw 'Paint benchmark failed.' }
    }
} finally {
    if (Test-Path -LiteralPath $object) { Remove-Item -LiteralPath $object }
    Pop-Location
}
