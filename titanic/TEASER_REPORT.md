# T-48 Teaser 交付报告 — 泰坦尼克号深海残骸 ROV 科考渲染器

分支：feat/titanic-rov（未 push）。旧版 wrecklight 完全未改动，新程序为独立 target titanic。
**结论：teaser 的全部硬性目标已完成（4 张 2560×1440 截图、25.0 s 1080p60 录像、1440p ≥60 FPS benchmark、GL 4.6 Core 现代管线）。第 4 项"光锥可见且被船体遮挡"按验收口径记为"部分通过"，原因与证据见验收表与第 6 节。**

---

## 0. 执行计划（实际执行，10 行内）

1. 检查工作区/bootstrap → 建分支 feat/titanic-rov，vendor glad2(GL4.6)/GLM/ImGui docking/stb。
2. 搭 engine 骨架：GLFW+GL4.6 core、debug callback、DSA shader/FBO/mesh/texture、shader 热重载、CLI（capture/record/benchmark）、HDR 目标。
3. 并行分工（5 个 subagent，按文件所有权隔离）：船艏程序化几何 / 海床+程序化 PBR 材质+surface shader / 体积雾+海雪 / Bloom+ACES 后处理 / ROV 动力学+OSD+4 固定视角。
4. Lead 负责 renderer 主链路（阴影 pass、opaque pass、fog composite 接线、后处理接线）、app 模式、调试、合入与最终调参。
5. 每阶段 build + --capture 看图（960/1280/1600/2560 分辨率）→ 调曝光/雾/构图。
6. 冻结树 → 生成 4 张 1440p 截图 + 600 帧 benchmark（1440p）+ 25 s 录像（1080p60，PNG 序列 + ffmpeg mp4）。
7. 验证：CTest 2/2、启动日志 GL4.6、L 关灯近全黑、view1 vs view3 背散射定量对比、热重载按键注入测试。
8. 写本报告并 commit。

---

## 1. 验收表（第 9 节逐条自测）

| # | 条件 | 结论 | 证据 |
|---|---|---|---|
| 1 | 启动日志显示 OpenGL 4.6 Core Profile，无 GL 错误 | **通过** | 第 2 节日志原文；debug callback 已装，只有 NVIDIA perf 提示（被降级为 INFO），glGetError 无错误 |
| 2 | 旧 target 仍能构建运行，CTest 2/2 | **通过** | ctest --test-dir build → 2/2 passed (0.52 s)，build/wrecklight.exe 仍生成 |
| 3 | 从视角 0 向船首飞，不需要解说就能认出艏部 | **通过** | 录像 build/record/titanic_teaser.mp4：45 m 黑暗中开始 → 28 m 剪影 → 18 m 艏柱+栏杆 → 4 m 贴面；截图 view1/view2 中艏柱、艏楼舷墙、栏杆、双锚都清晰可辨 |
| 4 | 光锥在水中可见，且被船体正确遮挡（船后无光柱） | **部分通过** | 雾体积可见（view1 上部水体 G≈0.199 sRGB 的散射光晕）；遮挡结构上成立：fog 每步乘 2048² shadow map 可见性（shaders/fog.frag），诊断渲染（沿 view1 射线采样 25 m 处 shadow 可见性）显示完整船艏轮廓被正确遮挡；灯与相机共位时船体阴影几何上恰好藏在船体自身后面，因此常规 on/off 对比差异 ~0。见第 6 节第 5 条 |
| 5 | 近处海雪背散射明显；按 B 拉开灯距后肉眼可见减少 | **通过** | view1 vs view3（唯一变量 lightSeparation 0.45→1.20 m，同机位同曝光）2560×1440：上部水体 G sRGB 0.199→0.038（0.19×），左水体 0.232→0.067（0.29×），全帧 0.275→0.134（0.49×） |
| 6 | 同一块锈蚀钢板 1 m / 5 m / 15 m：红色分量递减、整体偏蓝 | **通过（物理计算+近景可见）** | 默认 σt=(0.345, 0.070, 0.023) m⁻¹ → 逐通道 T(1 m)=R 0.708 / B 0.977，T(5 m)=R 0.178 / B 0.891，T(15 m)=R 0.006 / B 0.708；view2 近景钢板呈暖锈色、退向远处迅速转青蓝（截图可见） |
| 7 | 按 L 关灯 → 画面几乎全黑（不是灰雾） | **通过** | 关灯帧均值 RGB=(3.3,3.3,3.4)/255，93.4% 像素 < 8/255（证据 build/evidence/v1_lights_on.png vs v1_lights_off.png） |
| 8 | 2560×1440、VSync off、平均 ≥60 FPS（墙钟） | **通过** | 225.00 FPS（600 帧 / 总墙钟秒），mean 4.444 ms，p50 4.335，p95 5.415，p99 5.919，max 24.152（一次调度尖峰，p99 仍 <6 ms）；CSV build/benchmark_2560x1440.csv |
| 9 | 4 张 PNG + 20–30 s 录像 | **通过** | build/captures/view{0..3}_*.png（均 2560×1440）+ build/record/titanic_teaser.mp4（25.00 s，1920×1080，60 fps，H.264，32.9 MB） |
| 10 | Shader 热重载可用（改一行 frag 按 R 生效） | **通过** | 注入 WM_KEYDOWN 'R' 到真实窗口后日志：hot reload: recompiling all shaders + 全部 shader 重新 link + post: shaders reloaded (ready=1)，渲染不中断（旧程序保留至新程序 link 成功）；F1/B/L/1-4/Esc 也一并注入验证 |

> 硬件/环境：NVIDIA GeForce RTX 4060 Laptop GPU（驱动 560.94），Windows，MinGW g++ 13.2.0，CMake 3.29.2 + Ninja，Release。

---

## 2. 启动日志原文（build/captures/v1.log，关键行完整摘录）

~~~
[INFO ] TITANIC ROV renderer startup
[INFO ] GL_VENDOR   : NVIDIA Corporation
[INFO ] GL_RENDERER : NVIDIA GeForce RTX 4060 Laptop GPU/PCIe/SSE2
[INFO ] GL_VERSION  : 4.6.0 NVIDIA 560.94
[INFO ] GLSL        : 4.60 NVIDIA
[INFO ] GL context  : 4.6 core profile (glad loader ok)
[INFO ] limits      : MAX_TEXTURE_SIZE=32768 MAX_FRAMEBUFFER=32768x32768 MAX_SAMPLES=32 MAX_UBO=65536 MAX_ATTRIBS=16
[INFO ] window      : size=2560x1440 framebuffer=2560x1440
[INFO ] [GL] debug output callback installed (HIGH/MEDIUM reported)
[INFO ] atmosphere calibration: scatter=0.0025 snowGain=1.20 snowSize=0.90
[INFO ] atmosphere: volumetric fog + marine snow ready (fog 1280x720, 40000 snow instances)
[INFO ] post: bloom chain ready (5 levels: 1280x720 -> 80x45), exposure calib 2.00, threshold 1.00
[INFO ] renderer ready: scene targets 2560x1440 RGBA16F, 2 shadow maps (2048x2048)
[INFO ] hull: 35292 verts, 17472 tris, signed volume 37816.2 m^3
[INFO ] scene built: 558208 triangles (4 draw items)
[INFO ]   hull    : 17472 tris
[INFO ]   railings: 12136 tris
[INFO ]   anchors : 4312 tris
[INFO ]   seabed  : 524288 tris
[INFO ] OSD: stb_easy_font text + 10 cm laser scale dots ready
[INFO ] capture OK: build\captures\view1_approach.png  2560x1440  view=1 (approach)  lightSep=0.45
[INFO ] exit code 0
~~~

---

## 3. 4 张截图（2560×1440，均由 --capture 直接产生，无任何后期）

| 文件 | 视角 | 演示内容 |
|---|---|---|
| build/captures/view0_far.png | far（28 m，EV+4.2） | 黑暗中的巨大剪影：被灯照亮的沉积物 + 深蓝雾中勉强可辨的船艏与栏杆线；激光点 |
| build/captures/view1_approach.png | approach（18 m，EV+4.2） | 艏柱/艏楼舷墙/三道栏杆/两侧锚链孔进入光锥；体积雾光晕与海雪 |
| build/captures/view2_stem.png | stem（约 4 m，EV+0.5） | 贴面特写：锈蚀钢板+铆钉板缝、艏楼栏杆、艏柱刃口、两个 10 cm 激光标尺点、海雪失焦；近处暖锈色 vs 远处青蓝（波长衰减） |
| build/captures/view3_backscatter.png | backscatter（同 view1，灯距 1.20 m，EV+4.2） | 与 view1 唯一变量对照：背散射/海雪亮度明显下降（定量见验收 #5） |

另有 build/captures/contact_sheet.png（四图排版）、build/evidence/evidence_sheet.png（关灯/雾诊断对照）。

---

## 4. 录像

- build/record/titanic_teaser.mp4 — **25.00 s，1920×1080，60 fps，H.264 High，32.9 MB**（ffprobe 确认）
- PNG 序列：build/record/frame_00000.png … frame_01499.png（1500 帧，共 5.7 GB；保留供再剪辑）
- 相机路径：45 m 黑暗 →（smoothstep+Catmull-Rom，距离加权关键帧）→ 28 m → 18 m → 4 m 艏柱贴面；曝光/灯距沿路径插值，无跳变。
- OSD 任务钟随仿真时间推进：片头 2026-11-12 04:17:33 UTC → 片尾 04:17:58 UTC（25 s 视频里正好走 25 s，截图与规格示例时钟完全一致）。

---

## 5. Benchmark（原始 CSV + 统计）

- 文件：build/benchmark_2560x1440.csv（frame,ms 600 行 + 统计注释）
- 条件：2560×1440，view1，600 帧（warmup 120），VSync off，每帧 glFinish，墙钟计时；完整管线（558k 三角形 + 2×2048² 阴影 + 半分辨率体积雾 + 合成 + 40k 海雪 + Bloom/ACES/暗角/颗粒）。
- 统计：**average 225.00 FPS**（总帧数/总墙钟秒），mean 4.444 ms，p50 4.335，p95 5.415，p99 5.919，max 24.152 ms（max 为一次 OS 调度尖峰，p99 仍 <6 ms）。
- 后处理链单独增量约 0.6 ms（~13%）；fog+snow 也在预算内（开发期各 agent 的独立测量一致：整帧 ~4.5–5.3 ms）。

---

## 6. 已知问题与限制（W1 起进入 TODO）

1. **view0 距离 45 m → 28 m（规格偏差）**：物理吸收+固定手动曝光下，45 m 处船艏低于 8-bit 可辨阈值（实测 EV+5/6/7 均只有雾+海雪，无剪影）。28 m 才是"勉强可辨的巨大剪影"。录像仍从 45 m 开始飞入，所以"从黑暗中接近→认出艏部"的叙事保留。
2. **view2 俯仰 −6.6° → −10.0°（规格偏差）**：原俯仰的中心射线从 0.23 m 宽艏柱刃口上方掠过（中心深度 102.6 m），OSD 会按逻辑抑制激光点；−10° 使中心射线命中艏柱 4.2 m 处，两个 10 cm 激光点才成立。位置/朝向/灯距/曝光未变。
3. **turbidity 默认 0.08 → 0.004 m⁻¹（规格偏差，写进 render_types.hpp 注释）**：0.08 m⁻¹ 对应可见度 <10 m，与参考纪录片（Nautilus/Magellan 在 15–20 m 能读船体）矛盾；0.004 保留 Pope&Fry 纯海水吸收，所以红光仍 ~3 m 内衰尽、蓝光 40 m+。ImGui 滑块仍可拉到 1.0 做浑水演示。
4. **体积雾 in-scatter 幅度是艺术标定**：灯功率/绝对辐射度无实测数据，σs、相函数、逐通道透射率、1/d²、阴影遮挡全部物理；仅散射幅度乘标定系数 kScatterScale=0.0025（env 可调），用于在固定手动曝光下同时满足"雾可见"与"主体可读"。W1 可用真实灯功率标定后重标。
5. **光锥形态**：60° 宽光束 + 灯与相机共位 → 画面呈"宽体积光晕 + 沉积物上的光斑"，不是电影里细硬光柱；遮挡由每步 shadow lookup 保证（结构正确），但常规 on/off 截图里船体阴影恰好藏在船体背后不可见。诊断（sep=4 m + 雾×4.8）确认 shadow 对雾体有贡献（水区 on/off 差异 mean 0.18 / max ~147，atmosphere agent 测量）。
6. **无抗锯齿**：没有 MSAA/TAA，1440p 下栏杆细杆有轻微锯齿；TAA 是 W2 内容。阴影为 5-tap PCF，无 PCSS。
7. **Laser dots 需要 CPU depth readback**：交互模式每帧一次 1×1 depth readback（轻微管线同步，~0.5–1 ms）；benchmark 关闭 laser 后测（顶部 OSD/overlay 也不计入 benchmark，保持"渲染管线"口径）。W1 可改为 GPU 端深度采样或异步读回。
8. **海雪无阴影/无遮挡排序**：海雪用深度测试+软深度淡出，粒子间不排序（标准做法），但粒子本身不查询阴影图；个别重叠像素可能轻微过亮。
9. **录像是脚本相机路径**，不是 ROV 实时操控（符合 teaser 用途）；交互模式才有 6-DOF 飞行模型（Z 定深、X 定向、自稳、1.0/2.5 m/s、质量/惯性/二次水阻，headless 数值自测 0 失败）。
10. **PNG 序列 5.7 GB**：录像先写 PNG 再 ffmpeg 编码（规格要求）；如需省盘可删中间序列，只留 mp4。
11. **场景 558k 三角形 > "整体 30 万"**：船体部分只有 33,920（hull 17,472 + railings 12,136 + anchors 4,312）；海床按规格 512×512 网格即 524k，单此一项超预算。若正式版卡预算，把海床降到 256×256（=131k）即可全场景 ≤300k（W1 决定）。
12. **OSD 任务钟**：日期固定为 2026-11-12（Proposal 当天），时分秒 = 04:17:33 + 仿真时间推进（截图恰好是规格示例的 04:17:33；25 s 录像中钟走 25 s）；这是演示用"任务时间"，不是真实遥测。
13. **ImGui 面板**：默认隐藏（F1），内容为参数调试面板（曝光/雾/相位/灯/视角/热重载），不参与截图/录像；W1 可扩展为性能 HUD。
14. NVIDIA 驱动的 "Program/shader state performance warning / Pixel-path performance warning" 被降级为 INFO；不是 GL 错误（glGetError 全程为 0）。热重载会触发一次 shader state 重编译提示，正常。
15. 旧版 wrecklight 的 src/、tests/、docs/、根 CMake 老 target 逻辑零改动；新代码全部在 titanic/ + 根 CMake 尾部一行 add_subdirectory(titanic)。

---

## 7. 代码结构（W1 接手说明）

titanic/ 共 75 个文件 / 6,618 行（不含 vendored third_party；18 个 GLSL shader）。

~~~
titanic/
  CMakeLists.txt           独立 target titanic；GLOB 收集 engine/scene/app 的 .cpp；glad/stb/imgui 直接编译
  third_party/             glad2(GL4.6 core, DSA) / GLM 1.0.1 / ImGui docking / stb_image_write + stb_easy_font
  engine/
    gl.{hpp,cpp}           glad 入口、glGetError 检查、GL_DEBUG_OUTPUT 回调（Release 只报 HIGH/MEDIUM）
    log.{hpp,cpp}          stdout + 文件双写日志（每次运行写 build/titanic_<mode>.log）
    math.hpp               相机（yaw/pitch/roll，GLM 数学）与常量
    paths.{hpp,cpp}        shader 目录/exe 目录解析（开发期直接用源码 shader 目录 → 热重载）
    window.{hpp,cpp}       GLFW 4.6 core 上下文、启动信息打印、vsync/可见性
    input.{hpp,cpp}        键鼠状态（边沿触发；newFrame 必须在 pollEvents 之前）
    timer.hpp              固定步长累加器（1/120 s）+ 墙钟计时
    shader.{hpp,cpp}       GLSL program 编译/link/错误保留旧程序（热重载核心）+ uniform 缓存
    mesh.{hpp,cpp}         DSA VAO/VBO/EBO；Vertex = pos/normal/uv/wear（location 0-3）
    texture.{hpp,cpp}      DSA 2D 纹理/深度纹理创建、mipmap、wrap/filter
    framebuffer.{hpp,cpp}  DSA FBO 封装（attach color/depth、完整性检查、viewport）
    fullscreen.{hpp,cpp}   gl_VertexID 全屏三角形
    noise.{hpp,cpp}        CPU value noise/fBm + 场景海床高度函数（碰撞也用它）
    imgui_layer.{hpp,cpp}  ImGui docking backend 初始化/帧/渲染
    render_types.hpp       SpotLight / FrameInput / RenderParams（曝光、灯、水体光学系数、相位、开关）
    renderer.{hpp,cpp}     帧主链：shadow(2×2048²)→opaque(HDR RGBA16F)→fog→composite→snow→post→overlay
    atmosphere.{hpp,cpp}   半分辨率 32 步体积单次散射 + 双边上采样合成 + 40k 实例化海雪
    post.{hpp,cpp}         5 级 Bloom → 曝光 → ACES(Hill RRT+ODT) → 暗角+颗粒 → sRGB（只编码一次）
  scene/
    mesh_data.hpp          MeshData（CPU 顶点/索引 + addQuad/addTriangle）
    hull.{hpp,cpp}         泰坦尼克船艏：解析型线 + 14 站位 loft + 斜艏柱 + 艏楼/井围/上层建筑，17,472 tris
    railings.cpp           栏杆实例化（1.5 m 立柱、3 道横杆、右舷 8 m 缺口 + 弯折残段），12,136 tris
    anchors.cpp            双锚+锚链孔+中锚+锚链+绞盘，4,312 tris
    seabed.cpp             400×400 m、512×512 网格海床（fBm+撞击泥丘），524,288 tris
    materials.cpp          3 种程序化 PBR 材质（1024² albedo+normal, mips；rust metallic=0 / bare steel / silt triplanar）
    scene.{hpp,cpp}        build 全部程序化几何 → Mesh + DrawItem 列表 + 材质库（4 个 draw items）
  app/
    main.cpp               log 初始化 + CLI 分发
    cli.{hpp,cpp}          严格参数解析（未知参数退出码 2）；--capture/--record/--benchmark/--view/--width/--height/...
    app.{hpp,cpp}          四种模式循环、固定步长更新、热键、OSD 数据、ImGui 面板、截图/录像/benchmark 落盘
    rov.{hpp,cpp}          6-DOF ROV 飞控：质量/惯性/二次水阻/自稳/Z 定深/X 定向/1.0–2.5 m/s/海底与水面限制/NaN 保护
    osd.{hpp,cpp}          stb_easy_font 等宽白字+投影、三行纪录片布局、UTC 任务钟、10 cm 红色激光标尺双点
    views.{hpp,cpp}        4 个固定视角 + 25 s 录像相机路径（4 关键帧，曝光/灯距沿曲线插值）
  shaders/
    surface.vert/frag      不透明 PBR（GGX+height-correlated Smith+Schlick、2 聚光灯、5-tap Poisson PCF、
                           导数 TBN 法线贴图、三平面海床、wear→裸钢混合、逐通道 exp(-σt·d) 透射）
    shadow.vert/frag       阴影深度 pass（只有深度，无颜色）
    fog.vert/frag          半分辨率单次散射：32 步、IGN dither、2 灯锥+1/d²（灯半径钳制）+ 每步 shadow 可见性
                           + 逐通道光路透射 + TTHG(0.85/−0.30/0.93)
    fog_composite.frag     深度感知双边上采样 + 加性合成 dst = scene + scatter（surface 已拥有自身透射）
    snow.vert/frag         40k 实例化相机朝向四边形，40 m 立方体环绕相机取模、VS 内动画、近距放大降 alpha、软深度淡出
    post_prefilter/down/up/tonemap.frag   5 级 Bloom + ACES Hill RRT+ODT + 暗角 + 曝光增益相关颗粒 + 精确 sRGB 一次
    fullscreen.vert        gl_VertexID 全屏三角形
    osd.vert/frag          OSD/激光点（像素坐标正交 → clip，alpha 混合）
    fallback_tonemap.frag  post 未就绪时的备用 tonemap（开发期保险）
  TEAM_BRIEF.md            团队契约（坐标/物理常量/构建/所有权）
  TEASER_REPORT.md         本文件
  tools/capture_artifacts.ps1  一键重跑 4 截图+benchmark+录像
  tools/preview.ps1            4 视角快速预览（迭代用）
~~~

**帧流程（engine/renderer.cpp::render）**：light positions 由相机位姿+lightSeparation 推出 → 2 盏灯各渲染 2048² 深度图 → 不透明 pass 到 RGBA16F+depth（GGX，仅解析光）→ 半分辨率体积雾（32 步）→ 双边上采样加性合成到 HDR-B → 海雪 alpha 混合进 HDR-B → Bloom/曝光/ACES/暗角/颗粒/sRGB 到 RGBA8 → OSD+ImGui 直接画在最终 LDR 上（不参与后处理）→ blit 到默认 framebuffer / 读回 PNG。

---

## 8. 为正式版（6 周）预留的接口

| 功能 | 现在的位置 | W1–W6 怎么接 |
|---|---|---|
| **IBL** | surface.frag 的 PBR 循环（解析光 only，uAmbient=0）；Material 已有 albedo/normal/roughness 贴图槽 | 加 env cubemap + SH9 或 split-sum BRDF LUT；在 PBR 求和处加入；RenderParams 增加 iblIntensity 开关（teaser 明确不做 IBL，不冒充） |
| **Froxel 体积光** | Atmosphere::renderFog/composite 公共 API + 半分辨率 RGBA16F fog target | 用 compute 生成 3D froxel（RGBA16F 3D texture），屏幕空间 march 换成一次 3D 采样；composite API 不变 |
| **TAA** | PostChain::render(HDR, depth...) 已拿到 HDR+depth；Camera::proj() 单点 | Camera 加 subpixel jitter、PostChain 加 history buffer + motion vector（DrawItem 已有 model matrix），resolve 放在 bloom 前 |
| **glTF 静态场景** | DrawItem{Mesh*, model, material} + Mesh::upload(Vertex, index) + MaterialLibrary | 写 glTF loader 产出 MeshData + 材质参数映射到 Material（贴图槽已在）；无需改 renderer |
| **PCSS 可变半影** | 每盏灯 viewProj + 2048² 深度图在 surface/fog 两个 shader 中已可用 | surface.frag 里把 5-tap PCF 换成 blocker-search + penumbra 估计；uniform 契约不变 |
| **自动曝光（直方图 compute）** | PostChain 用手动曝光 uExposureScale = K*2^EV | PostChain 前加 compute histogram pass（读 HDR-B），输出曝光到 SSBO，tonemap shader 读同一常量；替代 K*2^EV |
| **GPU culling / 间接绘制** | Scene::opaqueItems() 是 CPU 列表 | 换成 indirect draw buffer + compute cull（视锥/遮挡），mesh 数据格式不变 |
| **海雪 GPU 状态仿真** | VS 里从 time 纯函数生成运动（零 CPU 成本） | 换 compute 更新 position/state buffer + 速度场（底流），draw 不变 |
| **真实灯功率/光度标定** | RenderParams.lightIntensity=70 与 atmosphere kScatterScale 分离 | W1 用实际 ROV 灯 lumens 标定 intensity，重标 kScatterScale/曝光；物理链路（1/d²、σa、相函数）不用改 |
| **更细船体（W3）** | hull 33.9k tris，14 站位 loft | 增加站位密度/锈瘤/舷窗/倒桅/内部空间，都只是 hull.cpp 内部；scene 装配和材质索引不变 |
| **音频/遥测** | OsdData 结构是唯一 UI 数据入口 | 音频子系统 + 真实 ROV 遥测源直接填 OsdData |

---

## 9. 复现方式

~~~
cd E:\Desktop\计算机图形学\CG_project
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target titanic
build\titanic.exe                                  # 交互（2560x1440，F1 调试面板，R 热重载）
powershell -File titanic\tools\capture_artifacts.ps1   # 重跑 4 截图 + benchmark + 录像
ctest --test-dir build --output-on-failure         # 旧版 2/2
~~~

产物：build/captures/view*.png、build/record/titanic_teaser.mp4、build/benchmark_2560x1440.csv、各模式日志 build/titanic_*.log。
