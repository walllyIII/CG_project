# Wrecklight

## Titanic wreck exploration

This branch adds a separate Windows executable, `titanic.exe`, alongside the original `wrecklight.exe`. Explore the bow, stern, debris field and five interior spaces in first person. Recover the ship's bell, boiler nameplate, radio coil and compass binnacle, then return to the ARGONAUT recovery point.

Use a Windows machine with an OpenGL 4.6 driver, Git, CMake, Ninja and a C++17 compiler. Run these commands in PowerShell from the repository root. Some MinGW and Ninja builds need an ASCII-only checkout path.

```powershell
git submodule update --init --recursive
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target titanic --parallel 4
.\build\titanic.exe --windowed --width 1280 --height 720
```

The submodules pin GLM and Dear ImGui. CMake fetches GLFW 3.4 if no installed GLFW package is available. When moving the build, keep both **shaders/** and **assets/salvage/** next to the executable. The [survey guide](titanic/FREE_BOW.md) lists the four CC0 material sets and capture settings.

The optional **B-64** investigation starts at the broken boiler. Recover the key from the starboard stateroom, copy the tape in the radio room, uncover the forward hold safe and return its pendant. Use **F** to switch routes, **J** to check your notes or review the tape at the dials, and **Q** to see the next waypoint. The normal dive starts at `--view 26`. Add `--guided-demo` to enable **F3** inspection stops. Both routes share the same session and are scored separately. The five B-64 milestones are the key, tape, opened lock, pendant and delivery. The boiler tag is optional. See the [Chinese guide](titanic/FREE_BOW.md) for a classroom walkthrough and verification commands.

For the bow and interior tours, run the commands below after building. Press **F4** for the 45 m survey, **U** for the five rooms, **F10** for the broken boiler, **Y** for the bow, **P** to pause, or **WASD** to take control. In free flight, **0** cycles deck details, **I** visits hatches, **J** visits rooms, and **M** toggles the layered materials. Press **F8** to switch back to the diving suit.

```powershell
$env:TITANIC_FREECAM='1'
$env:TITANIC_NOHUD='1'
$env:TITANIC_FLYBY='1'
.\build\titanic.exe --windowed --view 19 --width 1600 --height 900
Remove-Item Env:TITANIC_FREECAM, Env:TITANIC_NOHUD, Env:TITANIC_FLYBY
```

To distribute a Windows build with its textures, run **.\titanic\tools\package.ps1**. The ZIP in **build/dist/** has fourteen numbered launchers. Use `05_Manifest.cmd` to play B-64 or `06_Demo.cmd` to present it with unlimited resources and F3 stops.

### Keel • over the fallen foremast into the hold

![Buckled bridge lips with the foremast resting on the lower ledge, captured in OpenGL](titanic/docs/keel/bridge.jpg)

Open **12_Keel_Balanced.cmd** for a 44-second inspection at 1600×900 with a 60 FPS cap. **13_Keel.cmd** runs the same route at 1920×1080 with full sampling. For a lighter live presentation, **14_Keel_720p.cmd** uses a 1280×720 window, balanced sampling and a 60 FPS cap with VSync off. If you see tearing, switch back to 12. Press **Page Up** in the ROV to toggle the route, **P** to pause or **WASD** to take control.

| Two hatches under the mast | A torn fender in the cargo hold | Scrollwork by the clock |
| --- | --- | --- |
| ![Coamings and derricks](titanic/docs/keel/well.jpg) | ![Car in the forward hold](titanic/docs/keel/car.jpg) | ![Broken railing](titanic/docs/keel/stairs.jpg) |

The ROV descends past a steam winch, looks up at the folded bridge, then turns down through No. 3 to the car. No. 2 and No. 3 both open into the forward hold. Steel separates the two shafts. In free flight **I** visits six entrances serving five rooms. Use **Q / E** to descend or ascend. In the suit, use **Left Ctrl / Space** for vertical travel and **Q** for a bearing. Either opening works on the way back to ARGONAUT. Salvage progress and B-64 still use the same dive.

```powershell
.\build\titanic.exe --windowed --view 29 --width 1600 --height 900 --balanced --limit-fps 60
.\build\titanic.exe --record build\keel-video --view 29 --video-only --seconds 44 --fps 30 --width 1920 --height 1080
.\build\titanic.exe --benchmark build\keel.csv --view 29 --benchmark-path --frames 2640 --warmup 120 --width 1600 --height 900 --balanced
```

The deck profile, mast contact and sheltered sediment take visual cues from [public previews of The Bow of the Titanic](https://www.cgtrader.com/3d-models/watercraft/historic-watercraft/the-bow-of-the-titanic-4ee89baa-bbaa-4724-8dba-06c2a278fbcb). All new geometry is procedural. No vendor files or preview imagery are included. Damage, rooms and finds are creative interpretations for an exploration game.

### Relic • from the starboard breach into B-64

![The collapsed gallery with hanging rust and a fallen window frame, captured in OpenGL](titanic/docs/relic/gallery.jpg)

| 10_Relic.cmd | 11_Relic_Balanced.cmd | 05_Manifest.cmd |
| --- | --- | --- |
| 36 s close inspection at 1920 × 1080 | Same path at 1600 × 900 with fewer shadow, AO and fog samples | Play the timed investigation in the suit |

Use **Page Down** in the ROV to toggle the continuous flight. **P** pauses it. Use **WASD** to take over. **J** visits each room. The tour ends at the key. Item recovery, the safe and delivery require the diving suit. Press **F8** to switch modes.

| Rust and sediment around a detached pipe | The B-64 stateroom and washstand |
| --- | --- |
| ![Detached pipe and folded frame](titanic/docs/relic/seabed.jpg) | ![B-64 in the work lights](titanic/docs/relic/cabin.jpg) |

These in-engine captures use the four bundled CC0 material sets. The wreck, rooms and clues are artistic reconstructions for the game. The program builds chipped surfaces, gravity-aligned rusticles, the opened furnace doors, clockwork, radio controls and the car in the hold from geometry. The geometric details contribute to the depth and shadow passes. Moving close to an object retracts the ROV lamps using a 3 × 3 depth reading. Toggle this aid in **F1**. The [Chinese guide](titanic/FREE_BOW.md) includes the controls, implementation notes and reproducible measurements.

To start this shot, export a silent H.264 clip or time a full pass, run one of these commands from the repository root. Install FFmpeg with libx264 on PATH for video. Use even image dimensions for `--video-only`.

```powershell
.\build\titanic.exe --windowed --view 28 --width 1920 --height 1080
.\build\titanic.exe --record build\relic-video --view 28 --video-only --seconds 36 --fps 30 --width 1920 --height 1080
.\build\titanic.exe --benchmark build\relic.csv --view 28 --benchmark-path --width 1920 --height 1080 --warmup 120 --frames 2160
```

Compare at the same resolution by appending `--balanced` and changing the output filename. For a separate profiling run, add `--gpu-timings` to measure ten GPU stages. GPU queries add overhead. Use uninstrumented runs to compare frame rates. The new path has no direct counterpart before this branch. For a matched comparison, set `$env:TITANIC_TOUR='10'`, `$env:TITANIC_FREECAM='1'`, use `--view 10` and measure 1440 frames. Use 11 for both view and tour with 2160 frames for the ascent. Clear both environment variables afterward.

### More ROV routes

Open `09_Rift.cmd` for a 36-second ascent from a fallen five-window section to the torn starboard gallery, then over the deck to the third funnel casing. Press **End** to toggle it in free flight, **P** to pause or **WASD** to take over. The second funnel still leads to the boiler room. The invented damage, debris and clues are part of the game. The [survey guide](titanic/FREE_BOW.md) covers the geometry checks and recording commands.

Open `08_Promenade.cmd` for a 24-second ROV trip past the recessed starboard windows, through the B-64 breach and up to the vanity. Press **Home** to toggle the route in the ROV, **P** to pause or **WASD** to take control. Only the breach provides access to the cabin. The other bays have depth and closed backs. The fixed profile at `--view 10` remains available without the flyby flag.

Open `07_StandOff.cmd` or launch `titanic.exe --view 27` for the 20-second ROV loop. The camera stays 45 m from the stem head with a 24° vertical field of view. The floodlight carrier holds position near the bow. Press **G** to compare the lighting, **P** to pause, and **F4** to toggle the loop. The original view 0 remains on the descent path. See [capture and benchmark commands](titanic/FREE_BOW.md).

For Windows, extract the game to a writable directory. UTF-8 names are supported for assets, shaders, logs, F12 screenshots and command-line output. Press **F12** to save a PNG next to the executable in the screenshots folder. To test the packaged build in a fresh directory with non-ASCII characters, spaces and punctuation, run the following command in PowerShell. Add `-WithVideo` if FFmpeg and FFprobe are on PATH to check the PNG sequence and direct video paths in the same directory.

```powershell
.\titanic\tools\verify_paths.ps1 -Zip .\build\dist\TitanicROV.zip
```

In the diving suit, use **WASD** and the mouse to explore, **Space** to swim up and **Left Ctrl** to descend. Press **Q** to display a bearing, hold the **right mouse button** to clear silt and press **E** to recover an exposed item within reach. In the normal suit, **I** requests or cancels a refit at ARGONAUT. Swim within 6 m to replace the scrubber and battery. **L** switches the work lights. Either resource running out starts a ten-second emergency reserve. Press **Enter** after a failed dive to restart. **F1** opens the settings panel. **V** toggles volumetric scattering and **H** toggles shadows.

Collision uses simplified hull and furniture bounds. Some decorative objects are permeable. The Titanic prototype has no persistent save. The original game’s controls and save system below apply to `wrecklight.exe`.

**Titanic performance checks** use the same Release executable and shader directory as the game. The fixed view measures a stationary camera with reusable shadow maps. Add `--benchmark-path` to move the camera and lights along the recording route. The route spans the measured frames, so keep the frame count and warmup identical across runs.

```powershell
.\build\titanic.exe --benchmark build\fixed.csv --view 1 --width 1920 --height 1080 --frames 600 --warmup 120
.\build\titanic.exe --benchmark build\path.csv --benchmark-path --width 1920 --height 1080 --frames 600 --warmup 120
```

Both runs use offscreen rendering with VSync off and `glFinish` per frame. The CSV includes wall-clock FPS and frame-time percentiles. The scene count includes resident seabed chunks and dynamic objects before culling. For interactive play, use **F1** to change render scale, **F8** for free camera, **F9** for direct lighting and shadows, and **F5** to return to the final image.

Run `.\titanic\tools\verify.ps1` from the repository root for CLI validation, odd-resolution rendering, both benchmark modes and the scripted four-item recovery check. Pass `-Exe` and `-OutDir` to use a different build directory.

## Original night dive

A first-person night dive for CG 100433, Track 2, built with C++17, OpenGL, GLSL and GLFW. Follow a half-buried anchor chain to a pirate wreck, search the broken gun room with a hand torch and bring four artifacts back to the entry point. A separate combat prototype takes place on an open sand shelf.

## Choose a mode

Run these commands from the repository root on Windows after building.

| Mode | Launch | Demo video |
| --- | --- | --- |
| **Free exploration** | Run `.\build\wrecklight.exe`, then press **Enter** on the title screen. | [Recover the key, open the chest and return with all four artifacts](docs/stage-b/lockbox-dive.mp4) |
| **Oxygen challenge** | Run `.\build\wrecklight.exe`, then press **O** on the title screen. | [Return on low air and fit the spare cylinder](docs/stage-c/emergency-return.mp4) |
| **Combat prototype** | Run `.\build\wrecklight.exe --combat` or double-click [Start-Combat.cmd](Start-Combat.cmd). | [Watch a defeat, restart and three-hit victory](docs/stage-e/encounter.mp4) |

![Jellyfish and a shoal in the torch beam above the anchor chain](docs/night-dive-wildlife.png)

## Build on Windows

Install CMake 3.16 or later, a C++17 compiler and an OpenGL driver supporting a 2.1 compatibility context with framebuffer objects. CMake uses an installed GLFW package when available and otherwise fetches GLFW 3.4. For an offline build, pass `-DFETCHCONTENT_SOURCE_DIR_GLFW=<path-to-glfw-source>` when configuring.

```powershell
cmake -S . -B build -G "MinGW Makefiles"
cmake --build build -j
ctest --test-dir build --output-on-failure
```

## Dive controls

Free exploration and the oxygen challenge share the recovery quest.

| Action | Input |
| --- | --- |
| Swim, look, ascend, descend | **WASD**, **mouse**, **Space**, **Left Ctrl** |
| Switch the torch on or off | **F** |
| Pick up an item, inspect a lock or unlock the chest | Aim within reach and press **E** when prompted |
| Read the quest log | **J** |
| Pause or resume the dive | **P** |
| Save or load | **F5** to save, **F9** to load or continue from the title screen |
| Return to mode selection after success or failure | **Enter** |
| Exit | **Esc** |

### Free exploration

Swim along the chain and collect the brass compass, silver cup and captain's seal. Look for the brass key on the sand beside the exposed links. It opens the banded lockbox to the left of the spilled cargo. Let the lid swing clear, then aim down into the chest and collect the black pearl. Return to the entry point with all four artifacts for the recovery manifest. The log credits early finds and records an optional field note if you swim through the near seagrass bed.

Use **1 / 2 / 3** for the discovery, approach and gunport views, **4–6** for the gun room, **7–9** for weathered timber and cannon details, and **0** for seagrass. **R** restores the starting view. Swim across the objective boundaries to advance the quest. At the approach view, sweep the beam across the fish and jellyfish to see the shoal scatter and the edges of the bells catch the light.

### Oxygen challenge

Start facing the supply case with its green locator light. A full cylinder lasts **3 minutes**, with an amber warning at **45 seconds**. Follow the chain back to the case and **hold E for 2 seconds** while aiming at it to fit the single spare. Releasing E or looking away cancels the exchange. A successful swap keeps your finds and leaves the case empty.

At zero air you have **10 seconds** to finish a swap or return with all four artifacts. The challenge uses swimming for all travel. Pausing or switching away from the window stops the clock. The short video starts with one artifact and five seconds of air remaining so you can see the emergency exchange at normal speed.

### Saved dives

One local slot stores your position, viewing direction, light settings, quest progress, chest and key state, air, out-of-air countdown and spare cylinder. Loading an active dive pauses it. Press **P** to continue. Progress saves after discoveries, every 15 active seconds and on normal exit. Starting a new dive replaces the slot. A failed dive leaves the previous checkpoint available. On Windows the file is `%LOCALAPPDATA%\Wrecklight\dive.sav`. [Restored quest log](docs/stage-d/continued-dive.png)

## Combat controls

Move with **WASD**, change depth with **Space / Left Ctrl**, aim with the **mouse** and **left-click** to fire the speargun. Each shot has a **0.82-second reload**. Approach the patrolling barracuda or hit it to draw it into pursuit. When its gills change color and the bite warning appears, back away or swim behind the cargo block. Three hits defeat the fish. Three bites end the dive. Press **Enter** to retry after either outcome, or **Esc** to exit. Combat runs in its own arena and uses no recovery save.

## Rendering and development

The wreck uses distance-dependent RGB attenuation, projected caustics, shadow maps and a roughness/metalness shader. Toggle **V** for water attenuation, **C** for caustics and **H** for sun shadows while inspecting the recovery scene. The two-minute route recording predates the gameplay extensions. [Watch the night dive](docs/diver-motion/dive.mp4) · [Lighting comparisons](docs/week2/comparisons.png) · [Gun room detail](docs/gun-room/review.png)

To reproduce the render evidence, use `--capture build/discovery.ppm` for the starting frame, `--route build/route` for the three route views or `--review build/review` for fixed comparisons. The `--film` option writes the scripted route as a 24 fps PPM sequence to stdout.

| Stage | Implementation and checks |
| --- | --- |
| A | [Artifact selection, collection and return](docs/stage-a/acceptance.md) |
| B | [Key, hinged lockbox and pearl](docs/stage-b/acceptance.md) |
| C | [Oxygen timing](docs/stage-c/acceptance.md) and [single-use emergency supply](docs/stage-c/resupply.png) |
| D | [Quest journal, versioned saves and cross-session recovery](docs/stage-d/acceptance.md) |
| E | [Standalone predator encounter](docs/stage-e/acceptance.md) |

The project target is 1080p at an average of at least 30 FPS on the presentation computer. The stage reports record development-machine measurements. Presentation-machine verification is pending. [Development plan](DEVELOPMENT_PLAN.md) · [Gameplay extension plan](GAMEPLAY_EXTENSION_PLAN.md)

**Team** · 徐川 · 张开翔 · 韩赟晨 · 黄宇镐 · 李奕坤. All five members participate in integration reviews and the project report. Individual responsibilities await team confirmation.
