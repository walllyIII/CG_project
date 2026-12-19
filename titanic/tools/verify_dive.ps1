# Exercise the regular pressure suit and rendering context on Windows.
# Use -Rate 60 for a quicker pass or choose a single -Route.
# The additional -Route streaming checks GPU grid uploads after rapid position changes.
[CmdletBinding()]
param(
    [string]$Exe = 'build/titanic.exe',
    [string]$OutDir = 'build/route-checks',
    [ValidateSet(30,60,120)][int[]]$Rate = @(30,60,120),
    [ValidateSet('manifest','salvage','safe','both','joint','guide','guide-main','bow-side','break-main','refit','reserve','demo','streaming')]
    [string[]]$Route = @('manifest','salvage','safe','both','joint','guide','guide-main','bow-side','break-main','refit','reserve','demo')
)
$ErrorActionPreference='Stop'
$exePath=(Resolve-Path -LiteralPath $Exe).Path
$bin=Split-Path -Parent $exePath
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$report=(Resolve-Path -LiteralPath $OutDir).Path
$prior=@{}
$settings=@{
    TITANIC_SHADERS='.\shaders'; TITANIC_ASSETS='.\assets\salvage'
    TITANIC_MAPS='1'; TITANIC_SURVEY='1'; TITANIC_FREECAM='0'; TITANIC_HIDDEN='1'
    TITANIC_LASER='0'; TITANIC_NOHUD='0'; TITANIC_GEAR='1'; TITANIC_INFINITE='0'
    TITANIC_CAM=$null; TITANIC_O2=$null; TITANIC_BAT=$null; TITANIC_AUTOPLAY=$null
    TITANIC_UI='0'; TITANIC_FLYBY='0'; TITANIC_DIG=$null
    WL_DIVE_PREVIEW=$null; WL_DIVE_FILM=$null; WL_DIVE_VIDEO=$null
    WL_VERIFY_ROUTE=$null; WL_SIM_HZ=$null
}
# A null argument to the .NET string overload can become an empty variable
# in PowerShell. API callers using getenv would still see that variable.
function Set-WrecklightProcessSetting([string]$Name, $Value) {
    if ($null -eq $Value) {
        if (Test-Path -LiteralPath "Env:$Name") { Remove-Item -LiteralPath "Env:$Name" }
    } else {
        [Environment]::SetEnvironmentVariable($Name, [string]$Value, 'Process')
    }
}
$results=@()
$failures=0
Push-Location -LiteralPath $bin
try {
    foreach($k in $settings.Keys){
        $prior[$k]=[Environment]::GetEnvironmentVariable($k,'Process')
        Set-WrecklightProcessSetting $k $settings[$k]
    }
    foreach($mode in $Route) {
        $env:WL_VERIFY_ROUTE=$mode
        $rates=$Rate
        if($mode -in 'demo','streaming') { $rates=@(60) }
        $view=1
        if($mode -in 'manifest','guide','break-main','refit','demo') { $view=26 }
        if($mode -eq 'reserve') { $env:TITANIC_O2='0.5' } else { $env:TITANIC_O2=$null }
        foreach($hz in $rates) {
            $env:WL_SIM_HZ="$hz"
            $env:TITANIC_INFINITE=[string][int]($mode -eq 'demo')
            $options=@('--capture','route-scratch','--view',"$view",'--width','960','--height','540')
            if($mode -eq 'demo') { $options+='--guided-demo' }
            $file="$mode-$hz.log"
            $lines=& $exePath @options
            $rc=$LASTEXITCODE
            $lines | Set-Content -LiteralPath (Join-Path $report $file) -Encoding UTF8
            $summary=($lines -match '\[route\] SUCCESS ') -join ' '
            $ok=($rc -eq 0 -and $summary -and ($lines -match 'survey: 4 CC0 materials, 12 maps') -and
                 !($lines -match '\[ERROR\]|\[route\] FAIL|GL_INVALID'))
            $results += [pscustomobject]@{route=$mode;hz=$hz;view=$view;success=$ok;exit=$rc;log=$file;result=$summary}
            if($ok) { Write-Host $summary }
            else { Write-Warning "$file failed ($rc)"; $failures++ }
        }
    }
    $results | Export-Csv -LiteralPath (Join-Path $report 'results.csv') -NoTypeInformation -Encoding UTF8
} finally {
    foreach($k in $prior.Keys){ Set-WrecklightProcessSetting $k $prior[$k] }
    Pop-Location
}
if($failures) { throw "$failures failed checks. See $report" }
Write-Host "PASS $($results.Count) dive checks."
