# Wrecklight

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
