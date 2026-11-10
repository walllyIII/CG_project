# Stage A recovery dive

Tested on 2026-11-10 with MinGW C++17 and Intel Arc Graphics (OpenGL 4.6, driver 32.0.101.8974). The reference scene was commit 511defb.

| Check | Result |
| --- | --- |
| Complete dive | A scripted free swim used the regular collision step, camera transforms, E press callback, target selection, world rendering and HUD. It recovered the compass before entering the wreck zone, then the seal and cup. Swimming home produced the completion screen with 3/3. The route used no camera bookmarks. |
| Selection | A center ray selects the nearest uncollected hit sphere within 1.5 scene units. Indexed solid triangles and the sand height field block the ray. A direct world-space check crossed a cargo crate face. |
| State rules | CTest covers a forward hit, facing away, excess distance, a blocked ray, repeat presses, early collection, bookmark jumps, entry by swimming, completion and two successive fresh runs. Run with `ctest --test-dir build --output-on-failure`. |
| Geometry and shadows | The three relics are independent, nonblocking meshes. Visible and torch shadow passes use the same collection flags. The cached sunlight depth pass omits these small movable objects. |
| Presentation | The normal executable shows the recovery HUD. Render review and route capture use the original scene. The pickup prompt names the artifact and the return screen shows the final count. |

[Pickup frame](collect.png) | [Start-to-completion recording](recovery-dive.mp4)

## Local frame timing

A hidden 1920 x 1080 framebuffer rendered 180 equally spaced poses on the same two-minute route after ten warm-up frames. The torch and water effects were enabled. Each wall-clock sample included camera and fish updates, scene draws and a GPU finish. The extension run also included selection, visible relics and HUD. Vsync, readback and encoding were excluded.

| Build | Average FPS | Slowest frame |
| --- | ---: | ---: |
| Reference, 511defb | 30.53 | 56.45 ms |
| Stage A | 32.82 | 54.18 ms |

These single runs characterize the development machine. Run-to-run variation can exceed the gameplay cost. The presentation computer still needs its own timed run.
