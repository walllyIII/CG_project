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

Invoke-TitanicCheck "limit-low" @("--limit-fps", "19") "must be 0 or 20..240" 2
Invoke-TitanicCheck "limit-high" @("--limit-fps", "241") "must be 0 or 20..240" 2
Invoke-TitanicCheck "limit-offline" @("--limit-fps", "60", "--benchmark", "unused") "only applies to interactive" 2
Invoke-TitanicCheck "limit-video" @("--record", "unused", "--limit-fps", "60") "only applies to interactive" 2
Invoke-TitanicCheck "path-mode" @("--benchmark-path") "requires --benchmark" 2
Invoke-TitanicCheck "scale" @("--scale", "nan") "argument error" 2
Invoke-TitanicCheck "survey-mode" @("--guided-demo", "--view", "27") "cannot be combined" 2
Invoke-TitanicCheck "keel-mode" @("--guided-demo", "--view", "29") "cannot be combined" 2
Invoke-TitanicCheck "view-range" @("--view", "30") "must be 0\.\.29" 2
Invoke-TitanicCheck "timings-mode" @("--gpu-timings") "requires --benchmark" 2
Invoke-TitanicCheck "video-mode" @("--video-only") "requires --record" 2
Invoke-TitanicCheck "odd-video" @("--record", "unused", "--width", "961", "--video-only") "even dimensions" 2
foreach ($mode in "fixed", "path", "remote", "relic", "keel") {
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
    if ($mode -in "relic","keel") {
        $shot = if ($mode -eq "keel") { "29" } else { "28" }
        $options += @("--view", $shot, "--benchmark-path", "--balanced", "--gpu-timings")
        $view = "path"
    }
    Invoke-TitanicCheck $mode $options "average FPS"
    $lines = Get-Content -LiteralPath $csv
    if (!($lines -match "resolution=961x541 frames=24 warmup=0 view=$view$") -or
        ($lines -match '^\d+,').Count -ne 24 -or !($lines -match '^# p95_ms=')) {
        throw "Invalid benchmark output in $csv"
    }
    if ($mode -in "relic","keel") {
        if (!($lines -match "^# sampling=balanced preset=$shot tour=$shot$") -or
            !($lines -match '^frame,ms,shadow_ms,prepass_ms,surface_ms,range_decals_ms,ao_ms,ssr_ms,water_ms,taa_ms,particles_ms,post_ms$')) {
            throw "Missing $mode path, balanced preset or GPU columns in $csv"
        }
        $samples = @($lines | Where-Object { $_ -notmatch '^#' } | ConvertFrom-Csv)
        foreach ($sample in $samples) {
            foreach ($field in $sample.PSObject.Properties) {
                $value = [double]::Parse($field.Value, [System.Globalization.CultureInfo]::InvariantCulture)
                if ([double]::IsNaN($value) -or [double]::IsInfinity($value) -or $value -lt 0) {
                    throw "Invalid $($field.Name) in $csv"
                }
            }
        }
    } elseif (!($lines -match '^frame,ms$')) {
        throw "GPU timings should be opt-in in $csv"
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
