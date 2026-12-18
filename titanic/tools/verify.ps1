# Release smoke checks. Requires a working OpenGL 4.6 context.
param([string]$Exe = "build/titanic.exe", [string]$OutDir = "build/titanic-checks")
$ErrorActionPreference = "Stop"
$Exe = (Resolve-Path -LiteralPath $Exe).Path
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

function Invoke-TitanicCheck([string]$Name, [string[]]$Options, [string]$Expected, [int]$Code = 0) {
    $log = Join-Path $OutDir "$Name.log"
    $lines = & $Exe @Options
    $status = $LASTEXITCODE
    $lines | Set-Content -LiteralPath $log
    if ($status -ne $Code -or ($lines -match '\[ERROR\]') -or !($lines -match $Expected)) {
        throw "$Name failed (exit $status). See $log"
    }
    Write-Host "PASS $Name"
}

Invoke-TitanicCheck "path-mode" @("--benchmark-path") "requires --benchmark" 2
Invoke-TitanicCheck "scale" @("--scale", "nan") "argument error" 2
Invoke-TitanicCheck "survey-mode" @("--guided-demo", "--view", "27") "cannot be combined" 2
foreach ($mode in "fixed", "path", "remote") {
    $csv = Join-Path $OutDir "$mode.csv"
    $options = @("--benchmark", $csv, "--frames", "24", "--warmup", "0", "--width", "961", "--height", "541")
    $view = "1"
    if ($mode -eq "path") {
        $options += "--benchmark-path"
        $view = "path"
    }
    if ($mode -eq "remote") {
        $options += @("--view", "27", "--benchmark-path")
        $view = "path"
    }
    Invoke-TitanicCheck $mode $options "average FPS"
    $lines = Get-Content -LiteralPath $csv
    if (!($lines -match "resolution=961x541 frames=24 warmup=0 view=$view$") -or
        ($lines -match '^\d+,').Count -ne 24 -or !($lines -match '^# p95_ms=')) {
        throw "Invalid benchmark output in $csv"
    }
}

$previous = $env:TITANIC_AUTOPLAY
try {
    $env:TITANIC_AUTOPLAY = "1"
    $png = Join-Path $OutDir "recovery.png"
    Invoke-TitanicCheck "recovery" @("--capture", $png, "--width", "960", "--height", "540") "autoplay: 4/4 artifacts, .*basket hooked=1"
    if (!(Test-Path -LiteralPath $png)) { throw "Missing capture $png" }
} finally {
    if ($null -eq $previous) {
        Remove-Item -LiteralPath Env:TITANIC_AUTOPLAY -ErrorAction SilentlyContinue
    } else {
        $env:TITANIC_AUTOPLAY = $previous
    }
}
