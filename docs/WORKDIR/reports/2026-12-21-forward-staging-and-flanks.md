# 1.6.12: forward air staging, Battle Bus crewing, Tournament Island flanks

## Candidate

- Current rules 196 preserve the previous rules for replay compatibility. Rule 197 enables experimental early Technical flank detours, separately from the default strategy.
- The Stealth Fighter and two Raptor escorts first assemble in a common airborne patrol area. Prefer an allied/own completed structure closer to the target if the area and approach have acceptable known anti-air and local combat risk. Require nearby airborne aircraft before dispatching the lead and then the escorts 60 logic frames later. Recheck target and route; cancel unavailable or unsafe strikes. Ordinary nonurgent Raptor volleys can also patrol from a forward ally rally; home-defense emergencies retain priority. A nearby unfinished tunnel does not need a dedicated Buster strike.
- When multiple buses are planned, recruit for their unmet eight-seat capacity (including queued buses), subtract available nearby infantry and queued rockets, and request a second barracks when at least four crew are missing and the treasury can afford it. Use distinct available barracks to train concurrently rather than repeatedly queuing one building.
- Experimental flank candidate search uses multiple side/offset waypoints, passability for both legs, and known risk compared with the direct approach. Both loaded-transport dispatch paths now evaluate the route. Eligibility and rejections are logged separately from actual selections/unloads.
- Windows Zero Hour local stage: `build/preview-1.6.12/GeneralsXZH.exe`, SHA-256 `d767898a13644bb45323ffe9b9ec721d86a81be357076e0a55d729298553ee8f`. No official release or change to installed retail/preview, no base Generals build or source backport.

## Preliminary full-length Hostile Dawn comparison

Same AI-only fixture from Hostile Dawn game 3, 60,000 simulated frames (33:20). Earlier rule 194 (`logs/hostile-dawn-final-194/`) versus intermediate rule 196 (`logs/hostile-dawn-forward-staging-gx196/`), hash `56945747aa4100d76ba9ac79b1e16fa79539ffd2f1cc944b1674f94882befe5b`. Both completed; rule 196 had 139,039 GX events, zero malformed. These are observed changes across a match, not an isolated multi-seed causal experiment.

| Metric | GX194 | GX196 preliminary |
|---|---:|---:|
| Buster ejection to linked first positive Raptor damage, mean | 5.47 s | 0.71 s |
| Linked positive Raptor damage observations | 12 | 12 |
| Raptor hits more than 3 s after ejection | 12 | 0 |
| Stealth Fighter first weapon damage to linked Raptor damage, mean | not measured | 2.50 s |
| Lead-to-escort dispatch delay | not measured | 2.00 s |
| Forward air rally assignments | not implemented | 30 |
| Distinct observed buses ever reaching ≥4 passengers | 9/36 | 16/18 |
| Empty bus occupancy samples | 409/1,077 | 114/855 |
| Mean bus passengers (P2 / P5) | 1.70 / 2.24 | 4.26 / 6.32 |

P7 averaged 6.74 passengers in GX196 (no observed buses in GX194); all three GLA bus users reached two barracks and issued 61 crew recruitment orders. At 10:54 P2 had two rocket infantry queued with two completed barracks. The first positive weapon-hit gap and the subsequent ejection gap are different metrics: four linked hits occurred 1–3 s after ejection, one before, the rest less than one second after. The chosen aim is ~2 seconds between weapon damage, not a guarantee of a fixed impact gap. Positive damage occurred in only a subset of attack orders; do not count all dispatches as successful hits. Numerous stalled plans motivated the final stage timeout/target checks and immediate reservation release after dispatch.

## Exact final candidate: 20-minute Hostile Dawn validation

`logs/hostile-dawn-forward-staging-gx196-final/summary.md` confirms the exact staged binary reached 36,000 requested frames (20:00), 82,033 GX events, zero malformed known events. Both Air Force players staged 28 groups, dispatched and released 22, aborted six, and issued 44 Raptor follow-up orders at a mean delay of exactly 2.00 seconds for each player. Ten linked positive Raptor-damage observations had mean first weapon damage gaps of 2.82 s (P3, four observations) and 2.59 s (P6, six). None preceded ejection or were more than three seconds after it. There were 22 forward air rallies. This supports the timing design but leaves a considerable gap between dispatches and linked positive hits.

Barracks recruitment was exercised by P2/P5/P7 (peak completed barracks 2/3/2; 37 total crew orders). Eight of ten distinct buses reached at least four passengers, against seven of 15 in the first 20 minutes of the same GX194 fixture. However P2/P5 average occupancy was 1.82/1.92, below the previous 2.67/3.09; P7 averaged 6.61 but did not have buses in the historical baseline. Improved recruitment availability is verified; full-bus utilization is mixed in this shorter final run. Future full-length comparison should investigate why boarding takes time even when infantry production is available.

Local static checks: all 21 Python QA tests passed, 184 references checked against 2,117 objects and 82 upgrades with no unexempted unknown identifiers, `git diff --check` clean. Exact final binary also passed the first original Hostile Dawn 1.6.11 recording (22:38:54 file, 239 matching CRC comparisons, 13:16), `logs/forward-staging-crc/summary.md`. The other two original recordings previously passed the earlier GX194 candidate, but were not rerun on this exact binary. All tests were sequential on the local PC.

## Tournament Island early flank trial

Four synthetic 10-minute 1v1 fixtures, stored in `scripts/qa/bench/tournament-island/`, use licensed map metadata only (actual map comes from the installation). Adjacent and opposite start positions, GLA versus China and USA, two deterministic seeds. Eight paired 196/197 runs first revealed that the experimental route never evaluated full Technicals; their raw GX sequences were identical. After fixing both paths, reran the four 197 cases on the exact final binary; each completed its requested horizon with zero malformed known events. The preceding 196 baselines remain applicable because the correction is exclusive to 197.

| Matchup/start | Eligible flank checks | Selected waypoints | Distinct flanked transports unloading |
|---|---:|---:|---:|
| China adjacent | 0 | 0 | 0 |
| China opposite | 3 | 0 | 0 |
| USA adjacent | 0 | 0 | 0 |
| USA opposite | 2 | 1 | 0 |
| Total | 5 | 1 | 0 |

Evidence: `logs/tournament-island-flank-196-197/summary.md` and `logs/tournament-island-flank-197-both-dispatches/summary.md`. The one selected route (P2 Technical 607 in USA opposite start, 5:27, log `GX_RAID_FLANK_CHECK 9814 2 607 1504 1 2000.0 3000.0 1`) had lower estimated route threat, but a subsequent check found no feasible path and the vehicle died at 5:54 without unloading. Its same-ID baseline counterpart survived longer and continued targeting the USA Supply Center; the experiment did not improve this case. Other eligible checks could not find passable side routes. This is one selected transport, not a reliable estimate of strategy success rate. Keep rule 197 opt-in. Next test: more seeds, earlier launch, path-based route selection through connected terrain instead of arbitrary off-axis points; measure distinct surviving raiders, unload success and economic/building damage versus direct baseline, not number of repeated attack orders.

## Reuse

See `docs/WORKDIR/support/AI_PLAYTEST_WORKFLOW.md`. New compact report rows distinguish staging, release order gap, actual weapon damage gap, ejection gap, barracks/crew demand, flank rejection reasons and distinct unloading transports. Run only the relevant focus and bounded object/time queries to reduce the model's context load; raw trace evidence stays local. Fixtures and tests are reusable by subsequent assistants.
