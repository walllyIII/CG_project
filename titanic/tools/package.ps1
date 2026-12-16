# Assemble a folder that runs on a machine that has never seen this project:
#   titanic.exe + shaders\ + launchers + a short readme, zipped for sharing.
#
#   powershell -ExecutionPolicy Bypass -File titanic\tools\package.ps1
#   powershell ... -File titanic\tools\package.ps1 -Build        # cmake --build first
#
# The exe is linked with a static C/C++ runtime, so nothing else has to be copied.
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

$stage = Join-Path $OutDir "TitanicROV"
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
New-Item -ItemType Directory -Path $stage -Force | Out-Null

Copy-Item $exe (Join-Path $stage "titanic.exe")
Copy-Item $shaders (Join-Path $stage "shaders") -Recurse

$utf8Bom = New-Object System.Text.UTF8Encoding($true)
$ascii = New-Object System.Text.ASCIIEncoding

# Launchers: ASCII-only content so they survive any console code page.
[System.IO.File]::WriteAllText((Join-Path $stage "START.bat"), @"
@echo off
cd /d "%~dp0"
start "" "%~dp0titanic.exe"
"@.Replace("`n", "`r`n"), $ascii)

[System.IO.File]::WriteAllText((Join-Path $stage "START-smooth.bat"), @"
@echo off
rem Lower load: 1600x900 window, 70%% render scale. Use this on laptops with
rem integrated graphics (Intel Iris / Arc, AMD Radeon Graphics).
cd /d "%~dp0"
start "" "%~dp0titanic.exe" --windowed --width 1600 --height 900 --scale 0.7
"@.Replace("`n", "`r`n"), $ascii)

[System.IO.File]::WriteAllText((Join-Path $stage "START-potato.bat"), @"
@echo off
rem Last resort for weak GPUs: 1280x720 window at half render resolution.
cd /d "%~dp0"
start "" "%~dp0titanic.exe" --windowed --width 1280 --height 720 --scale 0.5
"@.Replace("`n", "`r`n"), $ascii)

$readme = @"
WRECKLIGHT - TITANIC WRECK EXPLORATION
实时水下残骸探索 / real-time underwater wreck exploration (OpenGL 4.6)

运行 / HOW TO RUN
  1. 把整个文件夹解压出来，保持 titanic.exe 和 shaders 文件夹在一起。
     Unzip the whole folder. titanic.exe and the shaders folder must stay together.
  2. 双击 START.bat              - 全屏，最高画质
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
[System.IO.File]::WriteAllText((Join-Path $stage "使用说明.txt"), $readme.Replace("`n", "`r`n"), $utf8Bom)

$files = Get-ChildItem $stage -Recurse -File
$bytes = ($files | Measure-Object Length -Sum).Sum
Write-Host ("staged {0} files, {1:N1} MB -> {2}" -f $files.Count, ($bytes / 1MB), $stage) -ForegroundColor Green

if (-not $NoZip) {
    $zip = Join-Path $OutDir "TitanicROV.zip"
    if (Test-Path $zip) { Remove-Item $zip -Force }
    Compress-Archive -Path $stage -DestinationPath $zip -CompressionLevel Optimal
    Write-Host ("zipped {0:N1} MB -> {1}" -f ((Get-Item $zip).Length / 1MB), $zip) -ForegroundColor Green
}
