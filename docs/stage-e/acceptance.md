# Stage E encounter evaluation

Use the combat launcher or pass `--combat` to the executable. This entry point owns its GLFW session, input, fixed-function underwater lighting, encounter state and HUD. Starting or retrying it creates one barracuda and one speargun. It never opens the dive save slot.

| Encounter rule | Verified behavior |
| --- | --- |
| Detection and pursuit | The fish patrols the shelf until it sees a diver within 5.4 scene units or is hit. It alerts, turns toward the diver and pursues. Leaving the territory causes it to return home and resume patrolling. |
| Bite | Close pursuit triggers a gill display and an orange HUD warning. After 0.8 seconds, range and visibility are checked again. A bite costs one health point. Retreating during the windup avoids damage. Cover blocks the bite. |
| Speargun | A click fires one ray up to 8.5 scene units against the oriented body hit volume. The nearest solid cover intercepts the ray. A brief trail and hit, blocked or miss cue report the result. A second click during the 0.82-second reload deals no damage. |
| Outcomes | The third bite ends the dive. The third spear hit defeats the fish. Enter resets the fish, diver, timers, weapon and view. |
| Replay and regression | A scripted run of the interactive combat loop used the movement input path and actual mouse and restart callbacks. It took three bites, restarted, landed three hits and won. CTest exercised pursuit, dodge, return, cover, cooldown, range and terminal states at 24, 60 and 120 updates per second. The 32 exploration review frames matched the previous build byte for byte. |

The single cargo block and bounded open shelf make retreat and line of sight easy to test. A hidden 1920 x 1080 framebuffer on the development Intel Arc GPU averaged 425.87 FPS over 180 synchronized combat frames after ten warm-up frames, with a worst frame of 7.40 ms. The arena uses a simpler renderer than the wreck. This figure measures only the prototype.

The playable result supports a short separate encounter. Keep its launch option independent while evaluating player feedback. Fighting inside the wreck would require additional pursuit paths around hull geometry and a separate balance pass for combat with the oxygen challenge.

[Recorded encounter](encounter.mp4)
