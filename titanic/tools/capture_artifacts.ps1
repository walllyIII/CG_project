# Generates all T-48 teaser deliverables from the built exe.
# Usage:  pwsh -File titanic/tools/capture_artifacts.ps1 -Exe build/titanic.exe
param(
    [string]$Exe = "build/titanic.exe",
    [string]$OutDir = "build/captures",
    [string]$RecordDir = "build/record",
    [string]$BenchCsv = "build/benchmark_2560x1440.csv",
    [int]$Width = 2560,
    [int]$Height = 1440
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Set-Location $root
if (-not (Test-Path $Exe)) { throw "exe not found: $Exe" }
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

$viewNames = @("far", "approach", "stem", "backscatter")
for ($v = 0; $v -lt 4; $v++) {
    $path = Join-Path $OutDir ("view{0}_{1}.png" -f $v, $viewNames[$v])
    & $Exe --capture $path --view $v --width $Width --height $Height
    if ($LASTEXITCODE -ne 0) { throw "capture view $v failed" }
    Write-Host "capture OK: $path"
}

& $Exe --benchmark $BenchCsv --frames 600 --warmup 120 --view 1 --width $Width --height $Height --vsync 0
if ($LASTEXITCODE -ne 0) { throw "benchmark failed" }
Write-Host "benchmark OK: $BenchCsv"

& $Exe --record $RecordDir --seconds 25 --fps 60 --width 1920 --height 1080
if ($LASTEXITCODE -ne 0) { throw "record failed" }
Write-Host "record OK: $RecordDir"

Get-ChildItem $OutDir -Filter "view*.png" | ForEach-Object {
    Add-Type -AssemblyName System.Drawing
    $img = [System.Drawing.Image]::FromFile($_.FullName)
    $size = "$($img.Width)x$($img.Height)"
    $img.Dispose()
    Write-Host ("{0}  {1}" -f $_.FullName, $size)
}
