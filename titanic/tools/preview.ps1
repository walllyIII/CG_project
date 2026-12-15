# Fast 4-view preview capture for iteration (not the final deliverable run).
param([string]$Exe = "build/titanic.exe", [string]$OutDir = "build/preview", [int]$Width = 960, [int]$Height = 540)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Set-Location $root
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$names = @("far", "approach", "stem", "backscatter")
for ($v = 0; $v -lt 4; $v++) {
    $path = Join-Path $OutDir ("v{0}_{1}.png" -f $v, $names[$v])
    $p = Start-Process -FilePath $Exe -ArgumentList '--capture', $path, '--view', "$v", '--width', "$Width", '--height', "$Height" -NoNewWindow -PassThru -RedirectStandardOutput (Join-Path $OutDir "v$v.log") -RedirectStandardError (Join-Path $OutDir "v$v.err")
    if (-not $p.WaitForExit(180000)) { $p.Kill(); throw "capture view $v timed out" }
    if ($p.ExitCode -ne 0) { throw "capture view $v failed (exit $($p.ExitCode)); see $OutDir/v$v.log" }
    Write-Host "view $v -> $path"
}
