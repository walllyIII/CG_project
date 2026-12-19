# Run against a fresh extraction. The original ZIP and its neighbouring saves stay unchanged.
# This file is ASCII so that Windows PowerShell 5.1 can also read it without a code-page setting.
[CmdletBinding()]
param(
    [string]$Zip = 'build/dist/TitanicROV.zip',
    [string]$OutDir = 'build/path-checks',
    [switch]$WithVideo
)
$ErrorActionPreference = 'Stop'
$archive = (Resolve-Path -LiteralPath $Zip).Path
$sample = -join ([char[]]@(0x6DF1,0x6D77,0x63A2,0x7D22))
$root = Join-Path $OutDir ("$sample 45m " + [guid]::NewGuid().ToString('N').Substring(0,8))
New-Item -ItemType Directory -Path $root | Out-Null
$root = (Resolve-Path -LiteralPath $root).Path
Expand-Archive -LiteralPath $archive -DestinationPath $root
$all = @(Get-ChildItem -LiteralPath $root -Recurse -File -Filter titanic.exe)
if ($all.Count -ne 1) { throw 'Expected a single titanic.exe in the package' }
$exe = $all[0].FullName
$bin = $all[0].DirectoryName
$profiles = [ordered]@{
    '12_Keel_Balanced.cmd' = '--windowed --width 1600 --height 900 --view 29 --balanced --limit-fps 60'
    '13_Keel.cmd' = '--windowed --width 1920 --height 1080 --view 29'
    '14_Keel_720p.cmd' = '--windowed --width 1280 --height 720 --view 29 --balanced --limit-fps 60 --vsync 0'
}
foreach ($file in $profiles.Keys) {
    $launch = Get-Content -LiteralPath (Join-Path $bin $file) -Raw
    $expected = 'titanic.exe ' + $profiles[$file]
    if (($launch -split '\r?\n') -notcontains $expected -or $launch -notmatch 'TITANIC_LASER=0' -or
        $launch -notmatch 'TITANIC_FREECAM=1' -or $launch -notmatch 'TITANIC_FLYBY=1') {
        throw "Bad Keel launcher $file"
    }
}
foreach ($asset in 'bridge.jpg','well.jpg','car.jpg','stairs.jpg') {
    if (!(Test-Path -LiteralPath (Join-Path $bin "docs\keel\$asset"))) { throw "Missing $asset" }
}
$art = Join-Path $root "100% & $sample"
$old = @(Get-ChildItem Env: | Where-Object { $_.Name -match '^(TITANIC_|WL_)' } |
         Select-Object Name,Value)
function Clear-WrecklightTestSettings {
    Get-ChildItem Env: | Where-Object { $_.Name -match '^(TITANIC_|WL_)' } |
        ForEach-Object { Remove-Item -LiteralPath ("Env:" + $_.Name) }
}
function Invoke-WrecklightPathTest([string]$Mode, [string]$Expected, [string[]]$Arguments) {
    & $exe @Arguments | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "$Mode exited $LASTEXITCODE" }
    $text = Get-Content -LiteralPath (Join-Path $bin "titanic_$Mode.log") -Raw -Encoding UTF8
    if (!$text.Contains($Expected) -or !$text.Contains('survey: 4 CC0 materials, 12 maps') -or
        !$text.Contains((Join-Path $bin 'shaders')) -or $text.Contains('[ERROR]') -or
        !$text.Contains('exit code 0')) { throw "Unexpected $Mode output in $bin" }
    Write-Host "PASS $Mode"
}
function Test-WrecklightPng([string]$Path) {
    Add-Type -AssemblyName System.Drawing
    $image = [System.Drawing.Image]::FromFile($Path)
    try {
        if ($image.Width -ne 640 -or $image.Height -ne 360) { throw "Bad PNG dimensions in $Path" }
    } finally { $image.Dispose() }
}
Push-Location -LiteralPath $root
try {
    Clear-WrecklightTestSettings
    $env:TITANIC_MAPS='1'
    $env:TITANIC_HIDDEN='1'
    $env:TITANIC_NOHUD='1'
    $env:TITANIC_FREECAM='1'
    $env:TITANIC_SURVEY='1'
    $env:TITANIC_LASER='0'
    $env:TITANIC_SMOKE_FRAMES='8'
    $env:TITANIC_SMOKE_SCREENSHOT='1'
    $view=@('--view','27','--width','640','--height','360')
    Invoke-WrecklightPathTest 'interactive' 'screenshot saved:' (@('--windowed') + $view)
    $images=@(Get-ChildItem -LiteralPath (Join-Path $bin 'screenshots') -File -Filter *.png)
    if ($images.Count -ne 1) { throw 'Expected one screenshot' }
    Test-WrecklightPng $images[0].FullName
    $env:TITANIC_SHADERS=Join-Path $bin 'shaders'
    $env:TITANIC_ASSETS=Join-Path $bin 'assets\salvage'
    $still=Join-Path $art "$sample.png"
    Invoke-WrecklightPathTest 'capture' "capture OK: $still" (@('--capture',$still) + $view)
    Test-WrecklightPng $still
    $csv=Join-Path $art "$sample.csv"
    Invoke-WrecklightPathTest 'benchmark' 'average FPS' (@('--benchmark',$csv,'--frames','24','--warmup','6','--benchmark-path') + $view)
    if (((Get-Content -LiteralPath $csv) -match '^\d+,').Count -ne 24) { throw 'Missing CSV frame rows' }
    if ($WithVideo) {
        $movie=Join-Path $art "record $sample"
        foreach ($fps in 8,6,5,4) {
            $options=@('--record',$movie,'--seconds','1','--fps',"$fps")
            if ($fps -le 5) {
                $tour=if ($fps -eq 5) { '28' } else { '29' }
                $options+=@('--video-only','--balanced','--view',$tour,'--width','640','--height','360')
            } else {
                $options+=$view
            }
            Invoke-WrecklightPathTest 'record' 'record OK:' $options
            $count = & ffprobe.exe -v error -select_streams v:0 -show_entries stream=nb_frames -of csv=p=0 (Join-Path $movie 'titanic_teaser.mp4')
            if ($LASTEXITCODE -ne 0 -or [int]$count -ne $fps) { throw "Expected $fps frames, got $count" }
        }
    }
    Write-Host "Checked files in $root"
} finally {
    Pop-Location
    Clear-WrecklightTestSettings
    foreach ($entry in $old) {
        [Environment]::SetEnvironmentVariable($entry.Name,$entry.Value,'Process')
    }
}
