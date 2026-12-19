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
$docs = Join-Path $stage 'docs'
New-Item -ItemType Directory -Path $docs | Out-Null
foreach ($chapter in 'relic','keel') {
    Copy-Item -LiteralPath (Join-Path $repo "titanic\docs\$chapter") -Destination $docs -Recurse
}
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
    $laser = [int](($Tour -notin 8,10,11,21,27,28,29) -and ($Options -notmatch '--view 26'))
    $demo = [int]($Options -match '--guided-demo')
    $cmd = @"
@echo off
setlocal
pushd "%~dp0" || exit /b 1
set "TITANIC_ASSETS=.\assets\salvage"
set "TITANIC_SHADERS=.\shaders"
set "TITANIC_MAPS=1"
set "TITANIC_SURVEY=1"
set "TITANIC_GEAR=1"
set "TITANIC_FREECAM=$free"
set "TITANIC_INFINITE=$demo"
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
Write-WrecklightLauncher '05_Manifest.cmd' '--windowed --width 1600 --height 900 --view 26'
Write-WrecklightLauncher '06_Demo.cmd' '--windowed --width 1600 --height 900 --view 26 --guided-demo'
Write-WrecklightLauncher '07_StandOff.cmd' '--windowed --width 1600 --height 900 --view 27' 27
Write-WrecklightLauncher '08_Promenade.cmd' '--windowed --width 1600 --height 900 --view 10' 10
Write-WrecklightLauncher '09_Rift.cmd' '--windowed --width 1600 --height 900 --view 11' 11
Write-WrecklightLauncher '10_Relic.cmd' '--windowed --width 1920 --height 1080 --view 28' 28
Write-WrecklightLauncher '11_Relic_Balanced.cmd' '--windowed --width 1600 --height 900 --view 28 --balanced --limit-fps 60' 28
Write-WrecklightLauncher '12_Keel_Balanced.cmd' '--windowed --width 1600 --height 900 --view 29 --balanced --limit-fps 60' 29
Write-WrecklightLauncher '13_Keel.cmd' '--windowed --width 1920 --height 1080 --view 29' 29
Write-WrecklightLauncher '14_Keel_720p.cmd' '--windowed --width 1280 --height 720 --view 29 --balanced --limit-fps 60 --vsync 0' 29

$readme = @"
WRECKLIGHT - TITANIC WRECK EXPLORATION
实时水下残骸探索 / real-time underwater wreck exploration (OpenGL 4.6)

运行 / HOW TO RUN
  1. 把整个文件夹解压出来，请保留 titanic.exe、shaders 和 assets 三项。
     Unzip the whole folder. Keep titanic.exe, shaders and assets together.
  2. 双击 01_Survey.cmd 自动巡航船艏，02_Explore.cmd 穿潜水服寻物，03_Cabins.cmd 自动巡航五舱。
     04_Fracture.cmd 从船艏段断口靠近外露锅炉，按 F10 重启或停止巡航。
     05_Manifest.cmd 从断口的 B-64 铜牌开始寻宝，有氧气和电量限制。
     06_Demo.cmd 适合课堂，F3 移到当前目标附近，保留实际交互，暂停消耗氧气和电量。
     07_StandOff.cmd 在距艏柱顶 45 米的弧线上巡航。F4 开关，P 暂停，WASD 接管。
     08_Promenade.cmd 沿右舷窗列进入 B-64。自由相机模式下按 Home 开关，P 暂停，WASD 接管。
     08 flies along the starboard windows and into B-64. Press Home in the ROV to toggle.
     09_Rift.cmd 从埋进泥里的断窗上浮，查看右舷缺口和坍塌的艇甲板。End 开关，P 暂停，WASD 接管。
     09 follows the fallen windows up to the torn gallery and the boat deck. Press End to toggle.
     10_Relic.cmd 从断裂的走廊靠近舱门，进入 B-64，最后停在钥匙旁。Page Down 开关，P 暂停，WASD 接管。
     11_Relic_Balanced.cmd 同一条 36 秒路线，1600×900 窗口，减少阴影、雾和环境遮蔽的采样，上限 60 FPS。
     12_Keel_Balanced.cmd 适合先看。44 秒巡航，经过绞车、倒桅和塌陷桥楼，从三号舱口进入货舱。
     13_Keel.cmd 同一路线，1920×1080 完整采样。12 使用 1600×900 均衡画质，上限 60 FPS。
     14_Keel_720p.cmd 用于课堂巡航。1280×720 均衡画质，上限 60 FPS，关闭垂直同步。如有画面撕裂，切回 12。
     10 至 14 先在原地预热，再开始巡航。可用桌面空间较小时，窗口会等比例缩小。
     12, 13 and 14 follow the fallen mast and descend into the hold in 44 s. Use Page Up to toggle.
     12 uses balanced sampling with a 60 FPS cap. 13 uses full sampling at 1920x1080.
     14 uses 1280x720, balanced sampling, VSync off and a 60 FPS cap. Try 12 if you see tearing.
     10 follows the gallery to the key in 36 s. Toggle with Page Down. 11 uses balanced sampling and caps the interactive loop at 60 FPS.
     07 follows a 20 s ROV arc, 45 m from the stem head. Press F4 in ROV mode to toggle.
     05 starts the full B-64 dive. For a short live demo use 06 and press F3 between stops.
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
  W / S           前后，游泳时保持深度，升降用空格和左 Ctrl
  A / D           左右平移
  Space / Ctrl    上浮 / 下潜
  Shift           加速
  Q / E           显示方向与距离 / 调查或拾取眼前的目标
  鼠标右键        按住吹开泥沙
  F / J           切换主线与 B-64 导航 / 查阅潜水日志
  I               潜水服模式呼叫或取消补给。接近 ARGONAUT 自动更换电池与洗涤罐。
                  耗尽后有十秒可返回。超时可按回车重新下潜。06 演示模式无需补给。
  B-64 支线       读断口铜牌，穿过右舷破口到梳妆台找钥匙，再到无线电室抄电码。
                  从二号或三号舱口下降，沿汽车右侧到保险柜。右键冲沙，E 用钥匙。
                  锁盘上按 J 查电码，键入三位数字，回车确认，退格修改，Esc 离开。
                  等柜门打开，E 取吊坠。接近黄白色 ARGONAUT 至 6 米内自动交付。
  课堂演示        06 中以 E 调查、F3 到下一站。抓取时稍停两秒，看清机械爪的动作。
                  取完吊坠按 F3 后再按 W 游近母艇。B-64 5/5 表示支线完成。
  原寻物主线      收齐船钟、铭牌、线圈、罗经柜后返回 ARGONAUT，吊坠单独结算。
  游玩提示        两条路线在同一次运行中都能完成。退出后本次进度不会保留。
  Suit controls   Q guide, F switch route, J log, E inspect. Hold RMB to clear silt.
                  J checks the tape at the dials. Type 3 digits and press Enter.
                  Take the pendant and swim to within 6 m of ARGONAUT.
                  I requests or cancels a refit in the normal suit. L switches the work lights.
  自由相机下用 Y / U / F10 开关船艏、舱内和断口巡航。Home 从右舷进 B-64，End 从海床升到甲板。
  Page Up 沿倒桅进入货舱。Page Down 从撕裂的窗列连续飞至钥匙。P 暂停，WASD 接管。按 F1 可关闭近景自动收臂与调光。
  自由相机下用 Q / E 下潜和上浮，0 / I / J 切换船艏、舱口和舱内机位。M 对照材质，K 切换测量激光。贴图来源见 assets\salvage\maps.json。
  L / G / B       工作灯 / Argus 顶灯 / 灯臂收放（看后向散射）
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
  titanic.exe --windowed --width 1920 --height 1080 --view 28 --balanced --limit-fps 60
  titanic.exe --windowed --width 1600 --height 900 --view 29 --balanced --limit-fps 60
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
