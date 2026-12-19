# Wrecklight · 深海沉船寻宝与 B-64

以已有 C++17 / OpenGL 4.6 工程 `cec53b0` 为基础，重建艏楼甲板、前井甲板、桥楼和两舷近景。游戏坐标按米计，Y 向上，艏柱 z = −6，s = z + 6。用新建的几何和免费材质试验近距离观感。未使用泰坦尼克号实测网格。五个舱室和寻物任务属于创作性布置。

## B-64 寻宝

本版从断口分支 `4262a1e` 继续。船体、客舱归属、布置、保险柜与情节均为课程场景设计。正式游玩和演示使用相同的交互条件。演示入口允许跳转且冻结消耗，进度留在本次运行。

| 入口 | 用途 | 开始后 |
| --- | --- | --- |
| 01_Survey.cmd | 船艏巡航 | 按 Y 重启巡航 |
| 02_Explore.cmd | 潜水服，从船艏开始 | 跟随四件寻物主线，F 换到 B-64 |
| 03_Cabins.cmd | 货舱、楼梯、锅炉舱、无线电室、B-64 | 按 J 逐个查看固定机位，U 恢复自动巡航 |
| 04_Fracture.cmd | 靠近断口三台锅炉 | 按 F10 重启断口巡航 |
| 05_Manifest.cmd | 完整支线，从锅炉断口开始 | 对准铜牌按 E |
| 06_Demo.cmd | 课堂演示 | 按 E 调查，F3 前往当前目标附近。F3 不发放物品 |
| 07_StandOff.cmd | 45 米船艏远景 | F4 开关，P 暂停，WASD 接管。仅限 ROV |
| 08_Promenade.cmd | 右舷窗列至 B-64 客舱 | Home 开关，P 暂停，WASD 接管。仅限 ROV |
| 09_Rift.cmd | 断窗、右舷缺口和艇甲板 | End 开关，P 暂停，WASD 接管。仅限 ROV |
| 10_Relic.cmd | 右舷到钥匙，1920×1080 | Page Down 开关，P 暂停，WASD 接管。仅限 ROV |
| 11_Relic_Balanced.cmd | 同一条镜头，1600×900 均衡画质，60 FPS 上限 | 操作同 10 |
| 12_Keel_Balanced.cmd | 绞车、倒桅、桥楼与前货舱，1600×900 均衡画质，60 FPS 上限 | Page Up 开关，P 暂停，WASD 接管。仅限 ROV |
| 13_Keel.cmd | 同一条 44 秒镜头，1920×1080 完整采样 | 操作同 12 |
| 14_Keel_720p.cmd | 课堂巡航，1280×720 均衡画质，关闭垂直同步，上限 60 FPS | 操作同 12 |

### 第一次下潜

按 Q 显示目标标记。箭头表示目标在标记区外，菱形对准当前要通过的入口或要调查的物件。转动鼠标让左右角度接近 0，W 前进，Shift 加速。上浮用空格，下潜用左 Ctrl。游泳松开升降键会保持深度。看到 EXIT、BACK OUT、BELOW HATCH 时先按指示退出房间。日志用 J 打开或关闭。F 只换导航，物品保留。颜色偏金的任务栏表示 B-64，浅青色表示四件打捞任务。

1. 在断口锅炉正面读铜牌，沿右舷前往 B 层。认准破口旁的 B-64 小牌，从船外水平进入。
2. 梳妆台镜子下面有一枚铜钥匙。近距离对准它，看到操作提示后按 E。怀表只作场景细节。
3. 从原破口退出并上浮，沿上层甲板到无线电室舱口。下潜后在电报机旁抄录纸带。J 随时查看已取得的线索。
4. 返回艏部货舱，从二号或三号舱口下降，沿汽车右侧通过。对准柜门中央，按住鼠标右键至进度条满，松手按 E 使用钥匙。输入三位数字后回车，J 可查看纸带，退格修改，Esc 退出。门轮和铰链先后动作，等门完全打开再取吊坠。
5. 从任一货舱口上浮，接近黄白色 ARGONAUT 至 6 米内。吊坠有独立交付提示。B-64 的 5 格进度统计钥匙、纸带、开锁、取宝和交付。铜牌是可选线索。F 切回主线，SALVAGE 统计四件打捞物，吊坠单独结算。

可先见保险柜或先抄纸带。没有钥匙不能开外锁，未抄纸带不能输入内锁。铜牌提供方向提示，可以直接找到客舱。遇到提示反复变化时先停稳，退出狭窄的舱口再按 Q。自动指引使用关键位置和区域，不能从所有碎片死角自动规划路径。

### 续航与返航

普通潜水服模式起始生命支持为 48 分钟，电量为 100%。推进器耗电随推力变化，按 L 关闭工作灯可以节省电量。电量低于 20% 时工作灯逐渐变暗、变暖。生命支持低于八分钟时面罩边缘会闪红。

按 I 请求补给。接应艇会悬停等待，HUD 先引导你离开舱室，再指向接应艇。进入 6 米范围后自动更换洗涤罐和电池，保留已收集的物品，恢复原路线。再次按 I 可取消请求。生命支持或电量耗尽会进入十秒应急倒计时，仍可在 6 米内获救。超时后按回车重新开始本次下潜，按 Esc 退出。身处舱内时建议提前返航。演示入口没有消耗和补给请求。

### 课堂演示

启动 06，依次按 E、F3、E、F3、E，再按 J 展示日志，按 J 关闭。按 F3 到保险柜，按住右键清沙并松开，按 E、J，输入纸带数字并回车。等门开后按 E。按 F3 到接应艇附近，再按 W 游近。若误转视角，可在调查前再次按 F3。开锁面板内屏蔽跳转。按 F 后可演示原主线，前 3 件需要清沙。普通游玩入口不提供 F3 跳点。

可配合演示的图形学内容

- 在舱外观察侧面破口和窗框，穿过破口比较视差。破口由分段生成的几何形成。相机可见性使用房间包围盒和入口，潜水员用分层船体碰撞及局部有向包围盒，互动另外检查距离、方向和遮挡。
- 观察梳妆台的黄铜、镜面腐蚀和布料褶皱。F6 看反照率，F7 看法线，F9 看直接光和阴影，F5 复原。M 切换扫描材质层，不会关闭全部着色。镜子采用破损银层材质，没有实时镜像反射。
- 用 E 拾取钥匙、吊坠和四件打捞物时，停留约两秒。右臂的三段伸缩杆、腕部和三根指爪各有独立模型矩阵。渲染沿用被拾取的网格，夹紧后才随爪尖移动，镜头对焦也随之调整。按键被接受时立即记录物品，快速转身或切换视角会结束演出。手臂由关键姿态和关节矩阵驱动，没有模拟抓力和重量。
- 保险柜上的沉积物使用可压缩网格和颗粒，表面法线按模型矩阵的逆转置变换。海床另用可变形高度场。解锁时，钥匙和锁盘先围绕自己的轴旋转，再随柜门绕铰链变换，局部划痕随门运动。
- 在断口按 V、N、H 分别比较水体体积散射、悬浮物和阴影。B 比较灯臂收放。接应艇保持稳定姿态，高处照明独立跟踪目标。

### 复核

从仓库根目录运行。按需将第二条命令加上 -Rate 60 或 -Route manifest。每次检查启动一个隐藏 OpenGL 窗口。结果写入 build/route-checks，含各次日志与 results.csv。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\titanic\tools\verify.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File .\titanic\tools\verify_dive.ps1
```

manifest、salvage、safe、both 和 joint 分别检查断口支线、原主线、先到保险柜、先交主线再交支线和一次交回两组物品。guide、guide-main、bow-side、break-main 依次从断口跟随支线、从船艏跟随主线，以及换起点后的导航。脚本使用控制器的移动、转向、冲沙和交互，导航检查使用与 HUD 相同的目标计算。refit 检查带线索返航、取消请求、换罐后继续消耗。reserve 将首罐余量缩短至半秒，检查应急、超时、重开和成功获救。上述 11 种路线各运行 30、60、120 Hz 三档仿真时间步。demo 在 60 Hz 下向 GLFW 回调送入按键和鼠标操作，包括错误密码、取消和两种数字键。共 34 项程序驱动的检查。人工试玩和渲染性能另行评估。

导出断口路线的实际画面可在空目录中设置环境变量 WL_VERIFY_ROUTE=manifest、WL_SIM_HZ=60、TITANIC_GEAR=1、TITANIC_FREECAM=0、TITANIC_NOHUD=0、TITANIC_LASER=0，然后设置 WL_DIVE_PREVIEW=1 生成关键帧或 WL_DIVE_FILM=1 生成每秒 30 张的动作片段。运行 titanic.exe --capture frames --view 26 --width 1920 --height 1080。只导出关键动作，过场仍按正常移动规则模拟。不要同时设置两种导出方式。完成后关闭该终端，或清除这些临时变量。视频会显示谜底。

## 沿倒桅下潜到前货舱

先开 `12_Keel_Balanced.cmd`。课堂投影或掉帧时可以换 `14_Keel_720p.cmd`。它保留了双舱口、桥楼、汽车的全部几何和均衡采样，降低分辨率并关闭垂直同步。屏幕出现撕裂时切回 12。44 秒的自动巡航可以中途接管。**Page Up** 开关这条路线，**P** 暂停，**WASD** 切至手动，**O** 切换界面，**F12** 截图。桌面工作区较小时窗口会等比例缩小。ROV 负责观察，要开保险柜请用 05 或 06。

![工作灯下的桥楼、断梁和前桅](docs/keel/bridge.jpg)

| 时间 | 观察位置 | 可以看什么 |
| --- | --- | --- |
| 0–11 秒 | 艏楼后方向下 | 前甲板上的绞车、卷筒、传动和抱闸，倒下的吊杆 |
| 11–21 秒 | 沿倒桅抬头 | 桅杆弯过被压低的舱口围板，尽头支在桥楼边缘。各层甲板下陷程度不同，弯折处后面有肋骨、隔板和管线 |
| 21–32 秒 | 沿桅杆右侧俯冲 | 经过瞭望台，从三号舱口进入前货舱。探照灯留在舱口上方 |
| 32–44 秒 | 绕到汽车右前方 | 注意挡泥板撕口的厚度、撞弯的格栅、脱落的车轮与淤泥接触处 |

| 倒桅与两道舱口 | 货舱内的汽车 |
| --- | --- |
| ![前甲板](docs/keel/well.jpg) | ![破损挡泥板与货舱](docs/keel/car.jpg) |

在 ROV 模式按 **I**，依次到达二号舱口、三号舱口、大楼梯、锅炉房、B-64 破口和无线电室入口。**Q** 下潜，**E** 上浮。前两个入口通往同一个货舱。二号舱口靠近船艏，桅杆偏左，沿中线或稍靠右通过。三号舱口更靠近桥楼，在车顶上方先横移，沿汽车右侧接近保险柜。两个舱口之间留有实心钢板。潜水服模式下按 **Q** 查看指引，**I** 用于补给，升降改用空格和左 Ctrl。

去大楼梯请用 03，按 **J** 切换舱内机位。看右舷窗内的折板和断框用 08，按 **P** 暂停后再按 **A** 或 **D** 观察窗框、内衬和后壁的视差。只有 B-64 的破口可通行。

![钟面下的断裂花铁与残存立柱](docs/keel/stairs.jpg)

### 实现与验证

- `scene/well_layout.hpp` 定义舱口、甲板起拱和前桅的受力点。`bridge_layout.hpp` 定义坍塌的桥楼前缘。绘制、测距和碰撞使用同一组主要位置。锈挂、细索与小型附件只用于视觉表现。
- `scene/interior_cargo.cpp` 将二、三号入口都注册到前货舱。房间可见性遍历每个入口，天花板、甲板和舱口围板均留出实际通道。`app/guidance.cpp` 按所在舱口引导，不会取两个中心的平均位置。
- `shaders/survey.glsl` 让氧化层、边缘积泥和裸露金属分开受光。扫描层开启时，已有高频细节的甲板与铁件跳过重复计算。按 **M** 关闭扫描层可以观察程序材质，按 **F5 / F6 / F7 / F9** 对比成图、反照率、法线和直接光照。
- `tests/bow_survey.cpp` 检查三处围板承压点、桥楼边缘、两舱口净空、测距、碰撞和 440 段镜头路径。使用 `tools/verify_dive.ps1` 复核寻宝、交付、返航和按键操作。

下列命令在仓库根目录执行。视频需要带 libx264 的 FFmpeg。性能命令按每秒 60 个采样位置走完整条路线，不限制实际渲染帧率。

```powershell
.\build\titanic.exe --windowed --view 29 --width 1600 --height 900 --balanced --limit-fps 60
.\build\titanic.exe --record build\keel-video --view 29 --video-only --seconds 44 --fps 30 --width 1920 --height 1080
.\build\titanic.exe --benchmark build\keel.csv --view 29 --benchmark-path --warmup 120 --frames 2640 --width 1600 --height 900 --balanced
```

桥楼轮廓、前桅受压和沉积物分布参考了 [The Bow of the Titanic 的公开预览](https://www.cgtrader.com/3d-models/watercraft/historic-watercraft/the-bow-of-the-titanic-4ee89baa-bbaa-4724-8dba-06c2a278fbcb)。工程用程序几何自行搭建，未收录商家的图片、模型或贴图。舱口、内部布局、汽车与残损程度均为游戏设计，不代表实测复原。

## 从右舷到钥匙的连续巡航

选 `10_Relic.cmd` 看 36 秒的完整镜头，或选 `11_Relic_Balanced.cmd` 以 1600×900 目标尺寸、60 FPS 上限观看。桌面工作区较小时，窗口会等比例缩小。开始移动前，程序在起点预渲染 4 帧，避免把着色器首次使用的时间算进镜头运动。**Page Down** 在 ROV 模式启动或终止这条路线，**P** 暂停，**WASD** 接管，**O** 切换界面，**F12** 截图。要拾取钥匙、开箱和交付，请用 05 或 06。ROV 用于观察，潜水服负责交互。

| 大致时间 | 观察位置 | 可验证的变化 |
| --- | --- | --- |
| 0–11 秒 | 右舷塌陷处 | 卷边与锈挂相交，移动时前后轮廓会错开。暂停后按 **H** 检查阴影，**V** 检查光束中的散射 |
| 11–21 秒 | 窗柱与破口 | 按 **M** 观察扫描材质层，按 **F7** 看法线，按 **F5** 恢复。材质开关保留实体锈挂 |
| 21–29 秒 | B-64 内 | 地上的抽屉、砂砾、垂布和电线帮助判断空间深度。床头、桌面、水罐与碎瓷有独立轮廓 |
| 29–36 秒 | 梳妆台近景 | 看钥匙、怀表和瓷器的光泽差异。相机靠近时灯臂回收，降低两盏灯之间的暗区 |

![船板卷边和下悬锈挂](docs/relic/gallery.jpg)

切换 **U** 查看五个舱室。货舱汽车有仪表、破灯和座椅。楼梯钟面缺口能看到齿轮。锅炉舱六个敞开的炉口能看到内衬、炉排和煤块。无线电室、电报纸带和保险柜用于寻宝。B-64 的钥匙在桌上、手中和锁孔使用同一套造型。舱室、机关、锈蚀和残骸分布为课程创作，局部装饰物沿用简化碰撞。

### 制作方法和性能检查

- `scene/oxide.cpp` 在甲板变形后确定附着点，再沿重力方向生成成片剥落和分叉锈挂。艏部导缆孔保留贯通空间，栏杆转角穿过中心立柱。视线检测覆盖中央和四个偏移位置。
- 海床从实际钢构件位置生成接触纹理，叠加泥沙暗痕和锈色。局部碎片和沉积物随冲沙变形。网格按距离变换精度，后台生成数据，绘制线程上传。快速换位时先保留覆盖，再补齐细节。
- ROV 的 HUD 读中心深度，灯臂取 3×3 深度中值。0.45–1.86 米平滑过渡，回收快于展开。**F1** 取消 Auto dimmer 可以关掉自动收臂和调光。**B** 切换手动灯位，**N** 切换悬浮颗粒。
- 渲染器按光束范围剔除投影物，预先计算可见区间，深度预处理和着色共享结果。六盏灯中四盏使用 2048² 深度图，深度数组从六层降到四层。这一项节省 32 MiB，新增网格和纹理另有开销。
- 11 号入口启用 60 FPS 上限。可用 --limit-fps N 单独设置交互帧率上限（20 至 240，0 为关闭）。该选项在处理输入之前使用 Windows 可等待计时器，不会修改系统电源或计时器设置。垂直同步照常生效。帧率上限无法保证最低帧率。录制请用 --fps，基准测试无需限帧。
- `--balanced` 只调整软阴影、环境遮蔽、体积雾的采样数。若要单独比较画质档，保持宽高和渲染比例一致。11 号入口还同时降低了窗口分辨率，不能用它直接估算采样优化的收益。
- 启动阶段可以设置 `TITANIC_LOAD_THREADS=0` 检查串行加载，海床可设置 `TITANIC_STREAM_THREADS=0` 关闭后台生成。排查投影范围可用 `TITANIC_BEAM_CULL=0`。默认配置适合正常游玩。

从工程根目录运行下列命令。开新终端，避免继承之前的调试开关。录制需要 PATH 中的 FFmpeg 支持 libx264。使用偶数宽高，输出为静音 MP4。直接导出省去 PNG 序列，保留默认的 `--record` 可以逐帧检查。

```powershell
.\build\titanic.exe --windowed --view 28 --width 1920 --height 1080
.\build\titanic.exe --windowed --view 28 --width 1600 --height 900 --balanced --limit-fps 60
.\build\titanic.exe --record build\relic-video --video-only --view 28 --seconds 36 --fps 30 --width 1920 --height 1080
.\build\titanic.exe --benchmark build\full.csv --view 28 --benchmark-path --warmup 120 --frames 2160 --width 1920 --height 1080
.\build\titanic.exe --benchmark build\balanced.csv --view 28 --benchmark-path --warmup 120 --frames 2160 --width 1920 --height 1080 --balanced
.\build\titanic.exe --benchmark build\gpu.csv --view 28 --benchmark-path --warmup 120 --frames 2160 --width 1920 --height 1080 --gpu-timings
```

每趟计时都让相机和灯光通过完整轨迹。记录关闭垂直同步、每帧执行 glFinish 的墙钟时间，关注平均 FPS、p95 和 p99 毫秒。GPU 分段计时会增加开销，用于定位瓶颈。镜头 28 从 Relic 版开始提供，镜头 29 从 Keel 版开始提供。与 Rift 旧版比较时，用相同的 10 号长廊或 11 号上浮路径，分别设定 TITANIC_TOUR 和 --view 为 10 或 11，打开 TITANIC_FREECAM=1。长廊按 1440 帧、上浮按 2160 帧测量，统一预热 120 帧。

寻宝路线还可设置 `WL_DIVE_VIDEO=1` 直接导出 MP4，按上文步骤使用 `WL_VERIFY_ROUTE=manifest` 和 `WL_SIM_HZ=60`。与 WL_DIVE_PREVIEW、WL_DIVE_FILM 只能选其一。此模式由程序控制角色输入并摘录关键动作，含谜底。

## 从海床断窗上浮到艇甲板

双击 `09_Rift.cmd` 进入 36 秒的 ROV 巡航。**End** 开始或停止，**P** 暂停，**WASD** 接管，**O** 切换界面，**F12** 截图。只运行 `--view 11` 时仍是原有的固定甲板视角。

- **0–10 秒**。先看断管口的螺栓和向外延伸的沟痕。右舷五扇断窗部分埋入泥坡，窗距沿用长廊的 2.20 米。框内是贯通的洞，窗楣和边框能挡住探测射线。
- **10–22 秒**。沿外板上浮，两排舷窗上方可以看到外板和横梁扭折的方向。右舷缺口长 11 米，左舷另一处长 6.6 米。两处都封闭在内壁，B-64 的入口仍在右舷原来的位置。
- **22–36 秒**。越过折断的栏杆和裸露的甲板，查看倾斜的百叶围壁与残存的烟道口。约第 27 秒，左侧电报室的变形窗格、外翻窗台和下垂线缆会从灯光下经过。侧窗有封闭的背板，电报室要从顶上的破口进入。第三处烟道内保留检修梯、横撑和管口。去锅炉房请从第二处下潜。要找钥匙、开箱和返航，请用 `05_Manifest.cmd` 或课堂演示 `06_Demo.cmd`。

### 课堂上可以验证什么

1. `scene/rift.cpp` 让上层建筑和支架共享随位置变化的沉降量。顶点高度按 `y' = y - w(y)·d(x,z)` 更新，法线由形变雅可比矩阵的逆转置得到。切除的外板有真实断面，梁、折边与封闭内壁各自投影。保留船体中线，避免挤占楼梯间、锅炉房和电报室。
2. `engine/noise.cpp` 将泥坡、滑移沟和淤泥趾写入海床高度场。`scene/slide.cpp` 用相同窗距建立倾斜的断窗，较大的构件有定向包围盒。碰撞是近似值，细小缆线、锈垂和散落碎片只参与渲染。
3. `shaders/survey.glsl` 对长段钢板在三角网格上选取三组偏移，颜色、粗糙度、法线与遮蔽共用权重。用世界坐标采样，视点移动时锈斑留在钢板上。按 **M** 可比较扫描材质开启与关闭的效果。原有的四套 CC0 材质和十二张贴图不变。
4. `app/views.cpp` 用两条 Catmull–Rom 曲线分别控制镜头和视线目标。`tests/bow_survey.cpp` 检查顶点与法线、沉降单调性、甲板与碰撞高度、断窗射线、三个下潜口和 288 段镜头路径及接管。另以半径 0.60 米、高 2.10 米的潜水服碰撞体检查中线和横向偏移 0.28 米的两条航线。完整寻宝和交付另由 `tools/verify_dive.ps1` 验证。

**性能处理**。将船体按 4 米、舱室按 2.5 米的网格分组，使用每组的实际包围盒剔除视锥外的三角形。双面钢板仍然参与深度和阴影计算。表面着色提前求导，用 `textureGrad` 采样，跳过权重小于 0.00001 的基础纹理投影。距离达到 9 米时不再读取已淡出的第二层基础细纹。独立的锈蚀、沉积和光照层仍然保留。封闭舱内跳过两盏贡献固定为零的补光灯。

这是课程项目中的程序化场景。破损、碎片位置和任务均为创作。构图参考了 [WHOI 的沉船影像说明](https://www.whoi.edu/ocean-learning-hub/multimedia/titanic-in-a-new-light/) 和 [NOAA 的遗址调查](https://sanctuaries.noaa.gov/maritime/titanic/expedition_results.html)。没有使用遗址扫描网格或电影画面。

在仓库根目录录制这条路线需要 FFmpeg。命令会创建录制文件夹并保留逐帧 PNG。

```powershell
powershell -NoProfile -Command {
    $env:TITANIC_TOUR='11'
    $env:TITANIC_FREECAM='1'
    $env:TITANIC_NOHUD='1'
    $env:TITANIC_LASER='0'
    $env:TITANIC_MAPS='1'
    $env:TITANIC_GEAR='1'
    $env:TITANIC_SURVEY='1'
    .\build\titanic.exe --record build\rift --view 11 --seconds 36 --fps 30 --width 1920 --height 1080
    exit $LASTEXITCODE
}
```

## 右舷走廊与 B-64 破口

打开 `08_Promenade.cmd`。ROV 用 24 秒从右舷长窗绕到 B-64，穿过破口，停在梳妆台前，随后从头播放。沿途能看见下陷的甲板边缘、凹入的窗框、断开的窗棂、垂缆、锈垂和窗台积泥。ROV 中 **Home** 开关这条路线，**P** 暂停或继续，**WASD** 接管。要找钥匙、开箱和交付，请从 `05_Manifest.cmd` 进入潜水服模式。

- 甲板、立柱和窗框共用沿船长变化的局部形变，法线随形变一起调整。固定种子让两舷的损坏分布可复现。表面着色与实物窗框分别负责材料和视差。
- 普通舷窗有进深和遮挡层，背后没有可进入的房间。破口两侧的窗洞做浅，避开客舱内壁。几何测试检查两舷凹窗、客舱边界，并用 240 段射线检查整条镜头路径与上层建筑、舱内模型的相交情况。正常潜水另有独立通关测试。
- 单独用 `--view 10` 仍是原始侧面固定机位。下面从仓库根目录录制巡航，使用 FFmpeg 输出视频。环境设置只在新开的 PowerShell 进程内生效。

```powershell
powershell -NoProfile -Command {
    $env:TITANIC_TOUR='10'
    $env:TITANIC_FLYBY='1'
    $env:TITANIC_FREECAM='1'
    $env:TITANIC_NOHUD='1'
    $env:TITANIC_LASER='0'
    $env:TITANIC_MAPS='1'
    $env:TITANIC_GEAR='1'
    $env:TITANIC_SURVEY='1'
    .\build\titanic.exe --record build\promenade --view 10 --seconds 24 --fps 30 --width 1920 --height 1080
    exit $LASTEXITCODE
}
```

## ROV 远景观察

打开 `07_StandOff.cmd`，或在 ROV 模式按 F4。相机沿一条闭合弧线运行 20 秒，距艏柱顶 (0, 12, −6) 的直线距离始终为 45 米。垂直视场角 24°，同 ROV 的右键变焦。接应艇悬停在船艏附近并斜向下照明。水体、船体、灯的功率与材质沿用原设置。可以按 G 暂时关闭顶灯，比较水中回散和船体细节。

P 暂停或继续，F4 或 WASD 接管后恢复手动变焦与跟随灯，Y 切到船艏近景。返航、补给或交付后短暂悬停期间保留接应点，完成停留后再启用远景。这个镜头只展示艏柱和艏楼附近的结构，不能据此推断整艘船的可见度。0 号机位保留原始入水路径的位置，离艏柱顶约 20.2 米。

从仓库根目录可导出同一条轨迹。静帧固定在起点，路径基准在给定帧数内走完一圈。录像需要 FFmpeg 生成 MP4，可在独立输出目录保留逐帧 PNG。

```powershell
$env:TITANIC_NOHUD='1'
$env:TITANIC_LASER='0'
.\build\titanic.exe --capture build\bow45.png --view 27 --width 1920 --height 1080
.\build\titanic.exe --record build\bow45 --view 27 --seconds 20 --fps 30 --width 1920 --height 1080
.\build\titanic.exe --benchmark build\bow45.csv --view 27 --benchmark-path --frames 600 --warmup 120 --width 2560 --height 1440
Remove-Item Env:TITANIC_NOHUD, Env:TITANIC_LASER
```

## 运行

工作目录设在工程根。需要支持 OpenGL 4.6 的 Windows 显卡驱动、CMake、Ninja 和 C++17 工具链。本机使用 MinGW-w64。建议选择纯英文路径编译。试玩包有十四个编号入口。`01_Survey.cmd` 巡航船艏，`02_Explore.cmd` 进入寻物，`03_Cabins.cmd` 巡航五舱，`04_Fracture.cmd` 靠近断口。`05_Manifest.cmd` 正常游玩，`06_Demo.cmd` 课堂演示，`07_StandOff.cmd` 观察 45 米远景，`08_Promenade.cmd` 从右舷进入 B-64，`09_Rift.cmd` 从海床升到艇甲板。`10_Relic.cmd` 和 `11_Relic_Balanced.cmd` 进入 B-64，分别使用完整画质和均衡画质。`12_Keel_Balanced.cmd` 和 `13_Keel.cmd` 沿倒桅进入前货舱，分别使用均衡画质和完整画质。`14_Keel_720p.cmd` 可以用较小的窗口播放同一条巡航。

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

按 WASD 接管，鼠标转向，E 上升，Q 下潜，Y 开关船艏巡航，U 开关五舱巡航，F10 开关断口巡航。主键盘 9 调回断口远景。P 暂停与继续，K 开关双激光标尺。0 循环船艏 6 个机位，I 依次抵达 6 个入口，J 依次切换 5 个舱内机位。O 切换界面，F8 切换潜水服与 ROV。M 开关扫描材质层，F5、F6、F7、F9 分别查看成图、反照率、法线、直接光与阴影。B 比较贴近镜头及展开的灯臂。

潜水服模式按 Q 扫描，鼠标右键冲沙，靠近目标按 E 拾取，空格上浮，左 Ctrl 下降。楼梯间船钟、锅炉铭牌和无线电室线圈需冲沙，甲板罗经柜可直接拾取。取得四件后靠近 ARGONAUT，6 米内触发回收。货舱保险柜属于独立的 B-64 调查线。

## 船艏断口实验

断口原型在团队版 `e9945ab` 上增设一段 12 秒、约 17.86 米的 ROV 巡航。从左舷外侧下潜，观察失去支撑的栈桥、扭曲的蒸汽管线和三台外露锅炉，最后贴近敞开的炉门。设计参考 [Titanic Archive Project 整理的 2003 年调查影像记录](https://www.titanicarchiveproject.com/the-archive/noaa-2003/bow) 中的断口、栈桥与锅炉描述。设备的数量、位置、磨损和灯位均为项目创作。断口是外部观察区，锅炉舱铭牌仍在原来的可进入舱室。

- `scene/break_plant.cpp` 用同一条变形曲线生成栈桥踏板和扶手，以分段胶囊近似碰撞。炉体、蒸汽主管和堆积泥沙也共用可视模型的参数。细缆、薄钢片、锈挂与炉膛内部没有逐三角形碰撞。
- `scene/interior_boiler.cpp` 复用舱内炉体，沿偏心开口向外划分环带，在炉门后增加内衬、弯折炉排与暗端盖。局部压弯时用变形雅可比矩阵的逆转置校正法线。每台锅炉有一扇打开的炉门。
- `shaders/survey.glsl` 使用炉面局部坐标确定门圈、积垢和边缘粗糙度。世界坐标控制重力方向的流锈。观察断口时，ROV 自动补光并让灯艇留在悬挑甲板外侧。切换 M 可单独比较材质层。
- 距下层断口中心小于 20 米时显示细锈挂，退出 23 米后隐藏。全程保留设备轮廓和炉门。巡航经过 144 段相机轨迹、前景残片相交和主要设备净空测试。本版在中部锅炉上增加了可调查的 B-64 铜牌。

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

以下为 PowerShell 命令。命令行直接输出渲染结果，无人工修图。固定机位、无 HUD、原生分辨率，图片用 28 个时间采样。船艏三段无声巡航各 8 秒，舱内五段各 6 秒。MP4 使用 FFmpeg，录像将保存逐帧 PNG，建议保证数 GB 可用空间。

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
foreach ($id in 21,22,23,24,25) {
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
- 舱内。seabed_chunks.cpp 处理货舱与地形重叠。货舱用连续沉积层覆盖车轮与箱体底部。楼梯间保留吊灯、破损栏杆和天窗拱饰。锅炉舱细化了炉门、风门与平台，无线电室增加仪表、线圈、接线和绝缘子。右舷 B-64 可经破口进入。五舱各有材质和局部补光，铜件和锈钢分开着色。五段镜头由 app/views.cpp 中的样条插值生成。app/rov.cpp 与 scene/collision.cpp 允许经过入口。B-64、无线电室、货舱的主要家具参与碰撞，装饰物未逐件建碰撞体。
- 检查。bow_survey 对开孔和邻接钢板做几何射线测试，复查网格有限性、五处入口往返和三条船艏轨迹相对船壳、海床的净空，以及五条舱内轨迹的 450 段线段与各舱模型的相交情况。collision 自测覆盖 25 项。TITANIC_AUTOPLAY 会将测试相机移到物品及回收点附近，验证交互与返航判定。它的“4 revealed”包含原本露在外面的罗经柜。未完整人工通关。上一轮断口对照以团队版 `e9945ab` 为基准，保留各自的自动曝光和照明策略。

## 资源

新增资产采购为 0 元。外壳以工程原有几何为起点，未打包第三方整船。四套 [Poly Haven CC0 材质](https://polyhaven.com/license) 的来源、作者、文件哈希在 [maps.json](assets/salvage/maps.json)。

- [Rust Coarse 01](https://polyhaven.com/a/rust_coarse_01) · Dimitrios Savva 和 Rico Cilliers
- [Metal Plate 02](https://polyhaven.com/a/metal_plate_02) · Rob Tuytel
- [Gravelly Sand](https://polyhaven.com/a/gravelly_sand) · Dario Barresi
- [Rusty Metal Sheet](https://polyhaven.com/a/rusty_metal_sheet) · Amal Kumar
- JPEG 解码使用 [stb_image.h](https://github.com/nothings/stb/blob/master/stb_image.h)，许可证保留在源文件内。

参考资料包括 [WHOI 的历史照片](https://www.whoi.edu/ocean-learning-hub/multimedia/first-photos-from-the-discovery-of-the-titanic/)、[Magellan 的调查展示](https://www.magellan.gg/magellan-titanic-tt24/) 和 [船上设备布置资料](https://www.encyclopedia-titanica.org/working-arrangements-of-the-ships.html)。这些仅用于理解构图和结构。项目不声称考古级精度。
