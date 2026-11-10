# Stage B lockbox dive

| State | Player action and outcome |
| --- | --- |
| Locked | Inspect the chest with E for a clue to the key near the anchor chain. The chest stays closed. |
| Unlockable | Pick up the brass key. Its model disappears and the objective points to the chest. |
| Opening | Press E on the chest. Unlocking consumes the key. The lid rotates about its rear hinge and pauses if the diver occupies its path. |
| Opened | Aim through the top and press E on the black pearl. The pearl disappears and counts once toward the four artifacts. |
| Complete | Recover all four artifacts, visit the wreck and swim back to the start. Enter restores the key, closed chest and treasure for the next dive. |

Two scripted dives exercised the normal swimming collision and E input callback without camera bookmarks. Both reached 4/4 and completed at the entry point. In the recorded chest-first run the diver inspected the lock at 0:12, took the key at 0:18, unlocked the chest at 0:25 and took the pearl at 0:29. The key-first run unlocked the chest on its first visit.

CTest covers both orders, blocked interaction, repeated presses during opening, pearl occlusion by the front wall, the old and new lid collision locations, one-time reward and fresh runs. The renderer uses the same board poses for the lit view, torch shadows and collision. The original render review completed with the gameplay layer disabled.

Local Intel Arc comparison at 1920 x 1080 used the same 180 route samples, ten warm-up frames and GPU synchronization as Stage A. In consecutive runs Stage A averaged 41.56 FPS with a 42.79 ms worst frame. Stage B averaged 34.22 FPS with a 57.74 ms worst frame. These figures describe the development PC and vary between runs.

[Watch the complete dive](lockbox-dive.mp4) | [Inspect the open chest](open-chest.png)
