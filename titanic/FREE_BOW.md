# Wrecklight · 船艏、四舱和断口巡航

以已有 C++17 / OpenGL 4.6 工程 `cec53b0` 为基础，集中重建 s = 0–34 m 的艏楼甲板和两舷近景。游戏坐标按米计，Y 向上，艏柱 z = −6，s = z + 6。用新建的几何和免费材质试验近距离观感。未使用泰坦尼克号实测网格。四个舱室和寻物任务属于创作性布置。

## 运行

工作目录设在工程根。需要支持 OpenGL 4.6 的 Windows 显卡驱动、CMake、Ninja 和 C++17 工具链。本机使用 MinGW-w64。建议选择纯英文路径编译。试玩包有四个入口。`01_Survey.cmd` 巡航船艏，`02_Explore.cmd` 进入寻物，`03_Cabins.cmd` 巡航四舱，`04_Fracture.cmd` 靠近断口。

```powershell
# Git 版按需取得固定版本的 GLM 和 ImGui。整套离线源码已经包含它们。
git submodule update --init --recursive
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --target titanic bow_survey combat_rules recovery_rules -j 6
ctest --test-dir build --output-on-failure
```

离线源码包可直接运行根目录中的 `Build_Offline.cmd`，跳过子模块下载。手动构建时将 `-DFETCHCONTENT_SOURCE_DIR_GLFW=<绝对路径>/offline/glfw` 加到配置命令。Git 版若未找到 GLFW，CMake 会下载 3.4。目标为 `titanic`。构建结束会复制 shaders 和 assets/salvage。自己的显卡着色器缓存、背景负载、电源模式都会影响性能。

```powershell
$env:TITANIC_FREECAM='1'
$env:TITANIC_NOHUD='1'
$env:TITANIC_FLYBY='1'
.\build\titanic.exe --windowed --view 19 --width 1600 --height 900
```

按 WASD 接管，鼠标转向，E 上升，Q 下潜，Y 开关船艏巡航，U 开关四舱巡航，F10 开关断口巡航。主键盘 9 调回断口远景。P 暂停与继续，K 开关双激光标尺。0 循环船艏 6 个机位，I 依次抵达 4 个入口，J 依次切换 4 个舱内机位。O 切换界面，F8 切换潜水服与 ROV。M 开关扫描材质层，F5、F6、F7、F9 分别查看成图、反照率、法线、直接光与阴影。B 比较贴近镜头及展开的灯臂。

潜水服模式按 Q 扫描，鼠标右键冲沙，靠近目标按 E 拾取，空格上浮，左 Ctrl 下降。楼梯间船钟、锅炉铭牌和无线电室线圈需冲沙，甲板罗经柜可直接拾取。取得四件后靠近 ARGONAUT，6 米内触发回收。货舱保险柜为场景道具，暂未接入主线。

## 船艏断口实验

本轮在团队版 `e9945ab` 上增设一段 12 秒、约 17.86 米的 ROV 巡航。从左舷外侧下潜，观察失去支撑的栈桥、扭曲的蒸汽管线和三台外露锅炉，最后贴近敞开的炉门。设计参考 [Titanic Archive Project 整理的 2003 年调查影像记录](https://www.titanicarchiveproject.com/the-archive/noaa-2003/bow) 中的断口、栈桥与锅炉描述。设备的数量、位置、磨损和灯位均为项目创作。断口是外部观察区，锅炉舱铭牌仍在原来的可进入舱室。

- `scene/break_plant.cpp` 用同一条变形曲线生成栈桥踏板和扶手，以分段胶囊近似碰撞。炉体、蒸汽主管和堆积泥沙也共用可视模型的参数。细缆、薄钢片、锈挂与炉膛内部没有逐三角形碰撞。
- `scene/interior_boiler.cpp` 复用舱内炉体，沿偏心开口向外划分环带，在炉门后增加内衬、弯折炉排与暗端盖。局部压弯时用变形雅可比矩阵的逆转置校正法线。每台锅炉有一扇打开的炉门。
- `shaders/survey.glsl` 使用炉面局部坐标确定门圈、积垢和边缘粗糙度。世界坐标控制重力方向的流锈。观察断口时，ROV 自动补光并让灯艇留在悬挑甲板外侧。切换 M 可单独比较材质层。
- 距下层断口中心小于 20 米时显示细锈挂，退出 23 米后隐藏。全程保留设备轮廓和炉门。巡航经过 144 段相机轨迹、前景残片相交和主要设备净空测试。断口没有新增任务或可收集品。

在仓库根目录用 PowerShell 复现断口录像。安装 FFmpeg 后可直接得到 MP4。

```powershell
$env:TITANIC_FREECAM='1'
$env:TITANIC_NOHUD='1'
$env:TITANIC_SURVEY='1'
$env:TITANIC_LASER='0'
$env:TITANIC_TOUR='8'
.\build\titanic.exe --record fracture --seconds 12 --fps 30 --width 1920 --height 1080 --view 8
.\build\titanic.exe --benchmark fracture.csv --benchmark-path --warmup 60 --frames 240 --width 1920 --height 1080 --view 8
```

## 可复现的对照

以下为 PowerShell 命令。命令行直接输出渲染结果，无人工修图。固定机位、无 HUD、原生分辨率，图片用 28 个时间采样。船艏三段无声巡航各 8 秒，舱内四段各 6 秒。MP4 使用 FFmpeg，录像将保存逐帧 PNG，建议保证数 GB 可用空间。

```powershell
$env:TITANIC_FREECAM='1'
$env:TITANIC_NOHUD='1'
$env:TITANIC_SAMPLES='28'
.\build\titanic.exe --capture deck.png --width 1920 --height 1080 --view 15
.\build\titanic.exe --benchmark deck.csv --width 1920 --height 1080 --view 4 --warmup 90 --frames 300
foreach ($id in 1,2,3) {
    $env:TITANIC_TOUR="$id"
    .\build\titanic.exe --record "t$id" --seconds 8 --fps 30 --width 1920 --height 1080
}
$env:TITANIC_LASER='0'
foreach ($id in 21,22,23,24) {
    $env:TITANIC_TOUR="$id"
    .\build\titanic.exe --record "t$id" --seconds 6 --fps 30 --width 1920 --height 1080
}
Remove-Item Env:TITANIC_LASER
```

锁定材质对照的相机与灯光。机位 1、3、4、5、6、8、15、19 在对比页中均可用。切换材质保留新版的几何、时序采样、深度预处理、灯光和水体。关闭的内容包含着色器中的分层、颜色和堆积逻辑，不能把差异全归给 JPEG。

```powershell
$env:TITANIC_LOCK_EV='3.9'
$env:TITANIC_EV='0'
$env:TITANIC_WB='1.75'
$env:TITANIC_LAMPAUTO='0'
$env:TITANIC_LIGHTI='1.7'
$env:TITANIC_GRAIN='0'
foreach ($mode in 0,1) {
    $env:TITANIC_SURVEY="$mode"
    .\build\titanic.exe --capture "maps$mode.png" --width 1920 --height 1080 --view 15
}
```

想回到默认显示，请在新终端运行。用 `TITANIC_MAPS=0` 可完全跳过贴图加载，`TITANIC_CULL=0` 可关闭网格分块剔除，`TITANIC_PREPASS=0` 可关闭深度预处理。手工复制程序时保持 exe、shaders、assets 三者同级。可用环境变量 TITANIC_SHADERS 和 TITANIC_ASSETS 指向相应目录，后者应直接包含 12 张 JPEG。

## 代码与技术

- 船体与孔洞。scene/bow_openings.cpp、hull.cpp、hulltrim.cpp、anchors.cpp 中的侧锚孔、甲板链孔和 38 个前部舷窗切入网格。邻接钢板、锚爪与边缘结构保留。碰撞仍用简化船壳，舷窗不充当舱口。
- 甲板机械。bow_gear.cpp 中的交替有档链环沿链轮改变方向，配有止链器、制动轮、滑轮和基座。bow_weather.cpp 增加断木、钢缆、沉积脊和附着物。railings.cpp 与 rusticles.cpp 产生损伤和成簇的锈蚀悬垂物。
- 表面。scene/survey_maps.cpp 解码 12 张 2K 图，颜色走 sRGB，法线、AO、粗糙度与金属度走线性通道。shaders/survey.glsl 用世界坐标三向投影，按材质、朝向、接缝位置与磨损混合。没有贴图时仍能运行。保留历史项目的水体散射、阴影及后处理，调整水体、灯光、白平衡和色调映射，并修正 GTAO 的深度方向。
- 性能。engine/mesh.cpp 将静态网格按空间分组，分别在相机和光源视锥下剔除。engine/renderer.cpp 在重着色前用同一顶点着色器做深度预处理。深度偏移保留近共面零件的顺序。细边缘少量像素可能不同。
- 舱内。seabed_chunks.cpp 处理货舱与地形重叠。货舱用连续沉积层覆盖车轮与箱体底部。楼梯间保留吊灯、破损栏杆和天窗拱饰。锅炉舱细化了炉门、风门与平台，无线电室增加仪表、线圈、接线和绝缘子。四舱各有材质和局部补光，铜件和锈钢分开着色。四段镜头由 app/views.cpp 中的样条插值生成。app/rov.cpp 与 scene/collision.cpp 允许经过入口。房间采用包围盒，舱内家具仍可能穿过。
- 检查。bow_survey 对开孔和邻接钢板做几何射线测试，复查网格有限性、四处入口往返和三条船艏轨迹相对船壳、海床的净空，以及四条舱内轨迹的 360 段线段与各舱模型的相交情况。collision 自测覆盖 25 项。TITANIC_AUTOPLAY 会将测试相机移到物品及回收点附近，验证交互与返航判定。它的“4 revealed”包含原本露在外面的罗经柜。未完整人工通关。本轮断口对照以团队版 `e9945ab` 为基准，保留各自的自动曝光和照明策略。

## 资源

新增资产采购为 0 元。外壳以工程原有几何为起点，未打包第三方整船。四套 [Poly Haven CC0 材质](https://polyhaven.com/license) 的来源、作者、文件哈希在 [maps.json](assets/salvage/maps.json)。

- [Rust Coarse 01](https://polyhaven.com/a/rust_coarse_01) · Dimitrios Savva 和 Rico Cilliers
- [Metal Plate 02](https://polyhaven.com/a/metal_plate_02) · Rob Tuytel
- [Gravelly Sand](https://polyhaven.com/a/gravelly_sand) · Dario Barresi
- [Rusty Metal Sheet](https://polyhaven.com/a/rusty_metal_sheet) · Amal Kumar
- JPEG 解码使用 [stb_image.h](https://github.com/nothings/stb/blob/master/stb_image.h)，许可证保留在源文件内。

参考资料包括 [WHOI 的历史照片](https://www.whoi.edu/ocean-learning-hub/multimedia/first-photos-from-the-discovery-of-the-titanic/)、[Magellan 的调查展示](https://www.magellan.gg/magellan-titanic-tt24/) 和 [船上设备布置资料](https://www.encyclopedia-titanica.org/working-arrangements-of-the-ships.html)。这些仅用于理解构图和结构。项目不声称考古级精度。
