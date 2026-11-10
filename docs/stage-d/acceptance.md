# Recovery journal and local save

The recovery quest awards one manifest when a diver who has visited the wreck and collected the four artifacts swims back across the entry boundary. Early finds satisfy their later steps. Crossing the near seagrass survey area by swimming records an optional field note once. The journal derives its checklist from these persistent facts.

## Version 1

The header is `WRECKLIGHT 1`. Named records store the camera position and angles, four rendering toggles, three named loose relic flags, lockbox phase and lid angle, inspected lock, pearl, wreck arrival, manifest, seagrass note, challenge mode, remaining air, grace and spare. The chest phase captures ownership or consumption of the key. The end marker is required. Floating-point fields round-trip at double precision.

Manual and automatic saves replace the same per-user slot through a same-directory temporary file. The previous file survives a rejected write. The reader validates the entire candidate before applying it. An unknown version requires a compatible reader or a new dive. A damaged, incomplete or inconsistent file displays a load error. Opening the menu alone preserves the slot.

The simulation resumes paused at the stored pose. Time baselines, pending input and partial tank-exchange progress reset. Completed saves reopen at the completion screen with the manifest recorded. An oxygen failure leaves the last playable checkpoint. New dives replace the previous slot when they begin.

## Verification

- CTest exercised initial, mid-opening, opened, out-of-air and completed saves. It checked the key/chest state, pearl, optional note, manifest, camera and remaining air. Invalid coordinates on write preserved the previous slot. Unknown item tags, truncation, nonfinite coordinates and unsupported versions on read preserved the active state.
- Two separate launches of the OpenGL gameplay loop used a temporary profile. The first saved and exited with two finds, an open chest, approximately 57 seconds of air, a used spare and the torch off. The second continued via F9 and verified the position, view angles, air, spare, chest and artifact count before unpausing. [Restored journal](continued-dive.png)
- Fixed-camera render review completed. On the development Intel Arc GPU, 180 rendering samples of the same 1920 x 1080 route averaged 44.90 FPS before the journal and 44.20 FPS after it. Maximum frame times were 28.59 and 30.09 ms. This comparison covers rendering and gameplay updates, excluding save-file I/O.
