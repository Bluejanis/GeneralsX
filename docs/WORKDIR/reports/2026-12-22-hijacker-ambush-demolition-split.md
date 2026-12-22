# Hijacker ambushes and split demolition raids (rules 220–228)

## Intent and scope

Janis requested valuable captures rather than supply trucks, earlier walking Hijackers with a useful fallback when no target is available, a two-stage demolition delivery, and empty Technical harassment with salvage weapon upgrades. Zero Hour only. Rules 220–225 have already been included in the 1.6.12 release by the subsequent session; 226 is a separate follow-up in the current worktree. No changes to release tags or installed game files in this follow-up.

## Hijacker results

- 220 filters harvesters and immobile vehicles from the Hijacker capture policy. Dozers are the highest-priority target; useful reachable combat vehicles remain alternatives. Supply trucks are still valid **attack** targets for armed units.
- 221/223/225 add a path-validated approach to the intended enemy base, optional ambush near a vacant secondary supply, a bounded 35-second ambush deadline (not renewed for a different point at the same supply), and attempts at nearby safe onward/lateral routes. Only wait at a vacancy while it remains useful and no nearby detector is known; visible targets interrupt the wait. Safety still vetoes impossible or detector-covered routes.
- Earlier results counted any capture, including supply trucks; direct comparison of total captures is misleading. Measure actual dozer captures from GX_HIJACK_ACTUAL, matched to the opening Hijacker actor.
- Two paired seeds, four adjacent/compact 5-minute USA/China fixtures per seed; rule 220 and 225 had **2/8 actual dozer captures** each. For seed 76543220, 220 captured on Island USA at 3:13.5 and Island China at 3:53.8. 225 captured on Desert USA at 2:21.9 and Island USA at 2:40.7. Seed 10035 produced no successful captures for either rule. The route change improves specific opportunities and first movement, not overall capture rate. No evidence yet that expansion ambushes alone improve capture probability.
- Remaining failures: initial footprint blockage, visible dozer moves out of capture opportunity, and prolonged idle positions near terrain/detector-blocked approaches. Rule 225's lateral reposition fallback was not observed in these eight fixtures. Future test should instrument why each actual enter attempt ends (target out of sight, path lost, detector, death, cancelled command); a dedicated moving-dozer + construction-site fixture would isolate interception from economy variation. Don't blindly force movement into known detectors.

Evidence: logs/hijack-value-expansion220-221, logs/hijack-final223, logs/hijack-seed10035-224, logs/hijack-reposition225.

## Demolition and salvage

- Four Terrorists preferred for early transport if timing and budget permit. Compute group size from objective health; keep two aboard where the first two can finish the target, otherwise use enough to complete it. Normal containment departure commands and actual occupancy confirm initial delivery. Protect assigned crew and transport from autonomous targeting until the transport is physically clear. Continue searching for another reachable target with the surviving aboard crew. No force-through-defense policy.
- With the transport empty and healthy (65%+), pick reachable known salvage before isolated supply trucks, avoiding defenses and blast areas; return when it cannot find safe work. Budgeted to 60 seconds of the handoff. Crate outcomes are chosen by ordinary game logic; collecting one needn't produce a weapon upgrade.
- Rule 225 focused fixture: four actual passengers, delivered 2 + 2 to two actual power plants. Both plants killed by their assigned passengers and the same car alive at 3:00. Separate empty-Technical fixture: two actual supply trucks killed by the same car; crates changed weapon flags 0 -> 1 -> 2; car survived. No scripted kills or granted upgrades. These are distinct fixtures, not a claim of one full combined attack.
- Rule 224 four 10-minute natural matches: Desert USA/China withdrew instead of risking defended paths. Island USA performed first split, then a route to a subsequent point crossed first group's blast area: car (ID 466) killed by its own landed Terrorist (ID 450) at frame 4868. The assigned first group did destroy the first plant. Island China performed a full four-person delivery and destroyed the supply center; its car later died to an enemy unit. This shows that initial blast clearance alone is insufficient; maintain exclusion until the first group has detonated or died.

Evidence: logs/demo-focused225, logs/demo-salvage225, logs/demo-final224, logs/raid-final225-recorded-crc. Focused objectives passed in both 225 fixtures. Historical recorded 1.6.11 replay passed 239 CRC comparisons on exact 225 build.

## Rule 227 experiment

Prevent the active delivery transport from crossing the current or previous live crew/target blast radius on the actual traversable route. It can proceed immediately along an independent safe route; if none exists, temporarily wait for the previous crew rather than cross its blast area. Count GX_RAID_BLAST_HOLD samples separately from actual kills and transport losses.

Rule 227 blanket hazard check blocked the second controlled dismount's initial escape: first plant destroyed, second not, car later killed by an enemy. It correctly prevented the natural Island USA own-crew loss, but is not suitable as a default. Rule 228 applies the current-group check only after the current transport has actually cleared/released, retaining the previous-group restriction during continuation.

Rule 228 repeated both focused objectives on the actual staged executable: both succeeded. In the split scenario the first and second assigned Terrorist groups destroyed the power plants at frame 1000 (0:33.33) and 1897 (1:03.23); car alive and empty at 3:00. In the separate salvage fixture the same empty car killed both trucks and changed its weapon flags 0 -> 1 -> 2 at frames 611 and 1093, alive at 3:00.

Natural verification, seed 31415928, Tournament Island opposite starts, ten minutes each. Rule 226 USA transport was lost to its own landed Terrorist at 2:42.27; rule 228 waited eight one-second samples for the first blast, the first plant died at 2:43, and the same Technical destroyed a second power plant itself at 2:51.97 and two infantry before dying to an enemy Missile Defender at 2:57.8. It did not survive the full match; the intended fix is no self-detonation and useful follow-up work. Against China the rule 228 trace was numerically identical to 226 (four-person delivery, supply center kill at 2:46.8, later car loss at 4:26.87 from enemy fire). More varied match seeds and mobile enemy avoidance remain useful follow-up work.

Staged local candidate: `build/preview-1.6.13-blast228/GeneralsXZH.exe`; SHA-256 `2aa444c9f602740cc754d5dfba205384ecc4d7f2a39180ff25d4ce9f146c8aad`. Both strict focused tests completed, both ten-minute natural matches completed. 36 Python QA tests and 220 name references checked. No official deployment or replacement of the installed preview.

Evidence: `logs/demo-natural227` (paired 226/227), `logs/demo-focused227`, `logs/demo-focused228`, `logs/demo-salvage228`, `logs/demo-natural228`, `logs/raid-final228-recorded-crc`.

Historical compatibility: exact staged 228 executable passed the unchanged 13:16 Hostile Dawn 1.6.11 replay, all 239 recorded CRC comparisons, in 61.5 seconds. Synthetic comparisons only prove execution/outcomes at the selected cases, not network or cross-platform synchronization.
