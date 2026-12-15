# T-48 Titanic teaser — shared team brief

You are one agent on a small team building a **vertical-slice teaser** for a Titanic deep-sea ROV
exploration renderer. It is a real starting point for a 6-week project, not a throwaway prototype.
Hard deadline: **Thursday 2026-11-12 morning** (a 5-minute English proposal presentation needs a
working exe, 4 fixed-view screenshots, and a 20-30 s video).

Read this file first, then your role message. Lead owns final integration.

## Repo

- Path: \`E:\\Desktop\\计算机图形学\\CG_project\`
- Branch: \`feat/titanic-rov\` (already created, do not run git commands — the Lead commits)
- Modern renderer lives in \`titanic/\`; the old OpenGL 2.1 prototype in \`src/graybox.cpp\` must not be touched.
- Toolchain: CMake 3.29 + Ninja + MinGW g++ 13.2.0, Release, OpenGL 4.6 core / GLSL 460, GLM 1.0.1,
  Dear ImGui docking, glad2 (GL 4.6 core), stb. All vendored in \`titanic/third_party\`.
- No new third-party dependencies. No network access needed.

## Build & run (use YOUR OWN build dir, never the shared \`build/\`)

Replace \`build-a\` with your own directory name (\`build-hull\`, \`build-atmo\`, ...).

\`\`\`powershell
cd 'E:\\Desktop\\计算机图形学\\CG_project'
cmake -S . -B build-a -G Ninja -DCMAKE_BUILD_TYPE=Release "-DFETCHCONTENT_SOURCE_DIR_GLFW=E:/Desktop/计算机图形学/CG_project/build/_deps/glfw-src"
cmake --build build-a --target titanic
\`\`\`

The exe appears at \`build-a/titanic.exe\`. Source files matching \`titanic/{engine,scene,app}/*.cpp\`
are picked up automatically by a CMake glob — do not edit CMakeLists.txt.

Run modes (strict CLI parser; unknown args exit 2):

\`\`\`powershell
build-a/titanic.exe --capture build-a/shots/test.png --view 2 --width 960 --height 540
build-a/titanic.exe --benchmark build-a/bench.csv --frames 120 --warmup 30 --view 1 --width 1280 --height 720
\`\`\`

- \`--capture\` renders a hidden window, writes one PNG. Inspect it with the \`read_image\` tool.
- Startup log is written to \`build-a/titanic_capture.log\` etc. (also console).
- Hotkeys in interactive mode: F1 debug panel, R shader reload, 1-4 fixed views, L/B/V/N/H/T/P toggles, Esc quit.

## Rules

1. Do not edit files you do not own. In particular: \`titanic/CMakeLists.txt\`, \`engine/renderer.*\`,
   \`engine/render_types.hpp\`, \`app/app.cpp\`, \`app/main.cpp\`, \`scene/scene.cpp\`, \`engine/{gl,math,mesh,shader,
   framebuffer,texture,noise,fullscreen,paths,window,input,timer,log}.*\` and the root CMakeLists are Lead-owned.
2. Do not run git. Do not kill other agents' processes.
3. Do not touch \`src/\`, \`tests/\`, \`docs/\`, or the legacy targets in root CMakeLists.
4. Your code must compile cleanly in Release. Prefer explicit GL state per pass; use DSA where sensible.
5. Ask before adding headers outside your ownership. Small helper additions to an owned file are fine.
6. Work visually: build, capture a PNG, look at it, iterate. Log-based debugging alone is not enough.
7. Report progress with \`send_message\` to \`lead\` at milestones: (a) started/plan, (b) first compiling
   version, (c) visual check done. Keep reports short: files, build status, what you see, risks, ETA.
8. If an unrelated file is broken and blocks your build, do not fix it — report it and retry later;
   the Lead is actively integrating.
9. Deadline discipline: a working, honest, good-looking teaser beats a perfect unfinished system.
   If you must cut something, say so explicitly in your report.

## Coordinate system (world = metres, Y up, right-handed)

- Sea surface is y = +3804.6, so a camera at y = 6 reads DEPTH 3798.6 m in the OSD.
- Seabed mean height y ~= 0 (fBm amplitude +/-1.5 m, feature scale 20-60 m), 400 x 400 m.
- The bow faces **-Z** (north). World origin is on the seabed below the stem head.
  Hull runs aft toward +Z. Starboard = +X (facing -Z), port = -X.
- Hull: 140 m long (stem to break), max beam 28.2 m, stem head top around (0, 12, -6),
  forefoot buried to y = -18 at z ~ 0. Bow trimmed slightly down by the head.
- Fixed camera views (app/views.cpp): 0 = 45 m out (silhouette), 1 = 18 m (approach),
  2 = 4 m stem close-up, 3 = same as 1 but light separation 1.2 m.

## Camera / lighting conventions

- Camera first-person, fovY 55 deg, near 0.05, far 500. \`Camera::forward()\` from yaw/pitch:
  yaw = 0 looks down -Z; yaw = pi looks down +Z.
- ROV has two LED spot lights at camera-plane +/- \`lightSeparation\` (default 0.45 m, up to 1.20 m),
  0.15 m behind the camera plane, pointing along camera forward.
  Outer cone 60 deg, inner 40 deg, inverse-square attenuation.
- Light calibration: intensity 70.0 (linear candela-ish units) makes an albedo-0.2 Lambertian
  surface at 5 m read mid grey. Colour 6500 K approx (1.0, 0.98, 0.95).
- No IBL and no constant ambient in the teaser. Darkness outside the cones is physical (do not fake it).

## Water optics (Pope & Fry 1997 / Smith & Baker 1981; m^-1; R=650nm G=550nm B=450nm)

\`\`\`
sigma_a  = (0.340, 0.0638, 0.0145)          pure seawater absorption
sigma_s_molecular = (0.0010, 0.0019, 0.0045)
sigma_s_particulate = turbidity * (1,1,1)   default turbidity 0.08
sigma_s = molecular + particulate
sigma_t = sigma_a + sigma_s                 extinction
T(d) = exp(-sigma_t * d)                    per channel, LINEAR space
\`\`\`

Two-term Henyey-Greenstein phase (Petzold mean g ~ 0.924; single HG loses the back-scatter lobe
that defines deep-sea footage):

\`\`\`
HG(cosT,g) = (1-g^2)/(4*PI*(1+g^2-2*g*cosT)^1.5)
phase(cosT) = w*HG(cosT,g1) + (1-w)*HG(cosT,g2), defaults g1=0.85, g2=-0.30, w=0.93
\`\`\`

Transmittance must always be evaluated per channel in linear space — that is why the image goes
blue with distance and why red dies within ~3 m. Never fake it with a screen-space blue tint.

## Frame flow (fixed, renderer implements it)

1. fixed-step update 1/120 s (ROV, time, particles)
2. shadow pass: 2 spot lights, 2048^2 depth each
3. opaque pass -> RGBA16F HDR + depth, GGX Cook-Torrance PBR, analytic lights only
4. volumetric fog pass (half res RGBA16F): screen-space ray march single scattering
5. depth-aware bilateral upsample + composite into HDR
6. marine snow (instanced, alpha blended into HDR, after fog)
7. post: bloom (5 levels) -> exposure -> ACES -> vignette + grain -> sRGB (encoded exactly once)
8. OSD + ImGui onto the final LDR target, not post-processed
