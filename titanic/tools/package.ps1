# Assemble a folder that runs on a machine that has never seen this project:
#   titanic.exe + shaders\ + assets\salvage + launchers + a short readme, zipped for sharing.
#
#   powershell -ExecutionPolicy Bypass -File titanic\tools\package.ps1
#   powershell ... -File titanic\tools\package.ps1 -Build        # cmake --build first
#
# The exe is linked with a static C/C++ runtime. Package the GLSL and all CC0 textures too.
param(
    [string]$BuildDir = "",
    [string]$OutDir = "",
    [switch]$Build,
    [switch]$NoZip
)

$ErrorActionPreference = "Stop"
$repo = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
if (-not $BuildDir) { $BuildDir = Join-Path $repo "build" }
if (-not $OutDir)   { $OutDir   = Join-Path $BuildDir "dist" }

if ($Build) {
    Write-Host "building titanic ..." -ForegroundColor Cyan
    & cmake --build $BuildDir --target titanic
    if ($LASTEXITCODE -ne 0) { throw "build failed" }
}

$exe = Join-Path $BuildDir "titanic.exe"
$shaders = Join-Path $repo "titanic\shaders"
if (-not (Test-Path $exe)) { throw "titanic.exe not found: $exe  (run with -Build)" }
if (-not (Test-Path $shaders)) { throw "shaders not found: $shaders" }

$assets = Join-Path $repo "titanic\assets\salvage"
$sets = Get-Content -LiteralPath (Join-Path $assets 'maps.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$images = @(foreach ($set in $sets.PSObject.Properties) {
    foreach ($map in $set.Value.maps.PSObject.Properties) {
        $file = Join-Path $assets $map.Value.filename
        if ((Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash -ne $map.Value.sha256) {
            throw "Incorrect texture: $file"
        }
        $file
    }
})
if ($images.Count -ne 12) { throw 'Expected all twelve 2K maps.' }

# Preserve existing exports, including files a user may have put in the old directory.
$label = 'TitanicROV'
if ((Test-Path -LiteralPath (Join-Path $OutDir $label)) -or
    (Test-Path -LiteralPath (Join-Path $OutDir "$label.zip"))) {
    $label += '-' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff')
}
$stage = Join-Path $OutDir $label
New-Item -ItemType Directory -Path $stage | Out-Null
Copy-Item -LiteralPath $exe -Destination (Join-Path $stage 'titanic.exe')
Copy-Item -LiteralPath $shaders -Destination (Join-Path $stage 'shaders') -Recurse
$maps = Join-Path $stage 'assets\salvage'
New-Item -ItemType Directory -Path $maps -Force | Out-Null
Copy-Item -LiteralPath $images -Destination $maps
Copy-Item -LiteralPath (Join-Path $assets 'maps.json') -Destination $maps
Copy-Item -LiteralPath (Join-Path $repo 'titanic\FREE_BOW.md') -Destination $stage
$licenses = Join-Path $stage 'licenses'
New-Item -ItemType Directory -Path $licenses | Out-Null
$third = Join-Path $repo 'titanic\third_party'
foreach ($rel in 'stb\stb_image.h','stb\stb_easy_font.h','stb\stb_image_write.h','glad\include\glad\gl.h','glad\include\KHR\khrplatform.h','glm\copying.txt','imgui\LICENSE.txt','GLFW-LICENSE.md') {
    Copy-Item -LiteralPath (Join-Path $third $rel) -Destination $licenses
}

$utf8Bom = New-Object System.Text.UTF8Encoding($true)
$ascii = New-Object System.Text.ASCIIEncoding

# Use relative shader and map paths even when the extraction path contains Chinese.
function Write-WrecklightLauncher([string]$Name, [string]$Options, [int]$Tour = 0) {
    $free = [int]($Tour -gt 0)
    $laser = [int]($Tour -notin 8,21)
    $cmd = @"
@echo off
setlocal
pushd "%~dp0" || exit /b 1
set "TITANIC_ASSETS=.\assets\salvage"
set "TITANIC_SHADERS=.\shaders"
set "TITANIC_MAPS=1"
set "TITANIC_SURVEY=1"
set "TITANIC_FREECAM=$free"
set "TITANIC_NOHUD=$free"
set "TITANIC_FLYBY=$free"
set "TITANIC_LASER=$laser"
titanic.exe $Options
set "rc=%errorlevel%"
popd
if not "%rc%"=="0" pause
exit /b %rc%
"@
    [System.IO.File]::WriteAllText((Join-Path $stage $Name), ($cmd -replace "\r?\n", [Environment]::NewLine), $ascii)
}
Write-WrecklightLauncher 'START.bat' ''
Write-WrecklightLauncher 'START-smooth.bat' '--windowed --width 1600 --height 900 --scale 0.7'
Write-WrecklightLauncher 'START-potato.bat' '--windowed --width 1280 --height 720 --scale 0.5'
Write-WrecklightLauncher '01_Survey.cmd' '--windowed --width 1600 --height 900 --view 19' 19
Write-WrecklightLauncher '02_Explore.cmd' '--windowed --width 1600 --height 900 --view 1'
Write-WrecklightLauncher '03_Cabins.cmd' '--windowed --width 1600 --height 900 --view 21' 21
Write-WrecklightLauncher '04_Fracture.cmd' '--windowed --width 1600 --height 900 --view 8' 8

$readme = @"
WRECKLIGHT - TITANIC WRECK EXPLORATION
实时水下残骸探索 / real-time underwater wreck exploration (OpenGL 4.6)

运行 / HOW TO RUN
  1. 把整个文件夹解压出来，请保留 titanic.exe、shaders 和 assets 三项。
     Unzip the whole folder. Keep titanic.exe, shaders and assets together.
  2. 双击 01_Survey.cmd 自动巡航船艏，02_Explore.cmd 穿潜水服寻物，03_Cabins.cmd 自动巡航四舱。
     04_Fracture.cmd 从船艏段断口靠近外露锅炉，按 F10 重启或停止巡航。
  3. 双击 START.bat              - 全屏，最高画质
     双击 START-smooth.bat       - 1600x900 窗口，70% 渲染分辨率（核显/轻薄本用这个）
     双击 START-potato.bat       - 1280x720 窗口，50% 渲染分辨率（最低负载）
  * 只拷贝 titanic.exe 是跑不起来的：着色器是运行时从 shaders\ 读取的。
    Copying only titanic.exe will NOT work: the GLSL shaders are read at run time.

需要 / REQUIREMENTS
  Windows 10/11 64-bit，支持 OpenGL 4.6 的显卡驱动（NVIDIA / AMD / Intel 均可）。
  如遇卡顿，请尝试 START-smooth.bat 或 START-potato.bat。
  如果笔记本有双显卡，右键 titanic.exe -> 用独立显卡运行 效果最好。

操作 / CONTROLS
  鼠标            转动镜头（窗口点一下进入操控，Esc 释放鼠标）
  W / S           前后（沿视线方向）
  A / D           左右平移
  Space / Ctrl    上浮 / 下潜
  Shift           加速
  Q / E           扫描附近目标 / 拾取已显露的物品
  鼠标右键        按住吹开泥沙
  收齐四件物品后，返回 ARGONAUT 回收点。
  自由相机下用 Y / U / F10 开关船艏、舱内和断口巡航，P 暂停，WASD 接管，0 / I / J 切换船艏、舱口和舱内机位。
  自由相机下用 Q / E 下潜和上浮。M 对照材质，K 切换测量激光。贴图来源见 assets\salvage\maps.json。
  L / G / B       ROV 灯 / Argus 顶灯 / 灯臂收放（看后向散射）
  V / N / H       体积散射 / 海雪 / 阴影 开关
  F1              调试面板（画质、灯光、后期参数）
  F2              控制说明卡片
  F5-F7           调试视图：成片 / 反照率 / 法线
  F8              切换自由相机
  F9              直接光和阴影视图，按 F5 恢复正常画面
  F11 / F12       全屏切换 / 截图（存到 screenshots\）
  Esc             释放鼠标，再按一次退出

命令行 / COMMAND LINE
  titanic.exe --windowed --width 1600 --height 900 --scale 0.7 --vsync 1
  titanic.exe --help

出问题了 / IF IT FAILS
  程序会在自己的目录写 titanic_interactive.log，把它发回来就能定位问题。
  The app writes titanic_interactive.log next to the exe - send that file.
"@
[System.IO.File]::WriteAllText((Join-Path $stage "使用说明.txt"), ($readme -replace "\r?\n", [Environment]::NewLine), $utf8Bom)

$files = Get-ChildItem $stage -Recurse -File
$bytes = ($files | Measure-Object Length -Sum).Sum
Write-Host ("staged {0} files, {1:N1} MB -> {2}" -f $files.Count, ($bytes / 1MB), $stage) -ForegroundColor Green

if (-not $NoZip) {
    $zip = Join-Path $OutDir "$label.zip"
    Compress-Archive -LiteralPath $stage -DestinationPath $zip -CompressionLevel Optimal
    Write-Host ("zipped {0:N1} MB -> {1}" -f ((Get-Item $zip).Length / 1MB), $zip) -ForegroundColor Green
}
