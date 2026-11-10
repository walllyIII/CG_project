# Stage C oxygen challenge

The table below records the first version. The current return and spare-tank rules are documented in the [play guide](../../README.md#optional-oxygen-challenge). The updated regression checks cover interrupted holds, the one-use spare, oxygen depletion across frame rates, and the ordering of refill and failure deadlines.

**Balance.** A scripted swim on the normal collision route took 42 seconds of active simulation time from entry to a successful return. The run found the key first, opened the chest, collected all four artifacts and crossed the return boundary. The measurement stops at the gameplay transition to Completed. The initial tank holds 180 units and consumes one unit per active second, leaving 138 seconds beyond that direct route for searching and inspection. The amber reserve begins at 45 units.

| Check | Result |
| --- | --- |
| Optional mode | Fresh exploration starts without a tank display or consumption. O suspends or resumes the same tank without changing inventory or chest state. |
| Timing | CTest compared 12, 30, 60 and 120 updates per second. Each consumed ten units in ten active seconds. Paused intervals and disabled intervals consumed zero. |
| Pause and focus | P freezes the dive clock, camera input and interaction. The interactive loop skips unfocused and zero-size framebuffers and discards the transition interval on resume. |
| Return with air | A scripted swim departed with 50 seconds left and completed with roughly eight seconds remaining. The complete state stops consumption. |
| Exhaustion | The OpenGL run reached Failed at zero, displayed the cause and offered Enter to retry. The restart restored full air, empty inventory and a locked chest. CTest also checked zero on the completion frame and subsequent updates after failure. |
| Rendering | Review frames and the initial capture rendered successfully without the gameplay HUD. The visible challenge HUD uses text and color for the reserve and shows minutes and seconds. |

On the development Intel Arc GPU, consecutive 1920 x 1080 runs sampled 180 route poses after ten warm-up frames with GPU synchronization, excluding readback and encoding. Stage B averaged 32.38 FPS with a maximum of 54.05 ms. Stage C with the oxygen HUD averaged 34.16 FPS with a maximum of 54.88 ms. These single runs do not establish a speed improvement or verify presentation hardware.

[Low reserve and exhaustion](oxygen-hud.png) | [Successful low-air return](safe-return.png)
