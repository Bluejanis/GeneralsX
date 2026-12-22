# Walking Hijacker interception and construction (rules 229-230)

## Dedicated scenario

Janis asked why a walking Hijacker misses Dozers, including moving builders and active construction sites, and whether 2/8 natural-match captures can improve. Scope: Zero Hour only; no release, no installed-game replacement. Reuse the previous rule-228 baseline, including the separate demolition changes.

The new `hijack` focused scenario in `AIPlayerFocusedScenario.cpp` and `run_ai_focused.py` sets up actual Hijackers, Air Force/Tank Dozers, and real BuildAssistant power-plant projects. The 40-case matrix uses five movements, four starting distances (120/240/360/480 world units), and two mirrored lateral sides. Run it on the two existing Tournament Desert fixtures for 80 trials per variant. The normal opening Hijacker policy runs every 30 logic frames; QA does not force capture, grant ownership, or script damage. Each trial lasts 60 simulation seconds. Confirm `GX_HIJACK_ACTUAL` matches the actor and target AND the target ends owned by the Hijacker's player. All 16 construction cases had active construction samples; movement cases had actual motion. The initial 25-second prototype was too short for a 35-second ambush policy; its 46/80 results are not directly comparable to the final 60-second matrix.

## Results (same 80 trials per row)

| Policy | Stationary | Approaching | Crossing | Away | Construction | Total |
|---|---:|---:|---:|---:|---:|---:|
| 228 baseline | 14/16 | 16/16 | 11/16 | 3/16 | 8/16 | 52/80 (65%) |
| 229, last observed movement alone | 14/16 | 16/16 | 11/16 | 3/16 | 8/16 | 52/80 |
| 230a, shorter ambush wait | 14/16 | 16/16 | 13/16 | 3/16 | 6/16 | 52/80 |
| 230b, one ambush, deeper scouting and visible sites | 16/16 | 16/16 | 11/16 | 16/16 | 16/16 | 75/80 |
| **230c, explicit obsolete enter exit (selected)** | **16/16** | **16/16** | **13/16** | **16/16** | **16/16** | **77/80 (96.25%)** |
| 230d, extra lateral approaches | 16/16 | 16/16 | 13/16 | 16/16 | 16/16 | 77/80 |

`a/b/c/d` are local, pre-release revisions of experimental rule 230, distinguished by executable hashes and separate output folders. Only 230c is retained as the default. The matrix shares one map session per faction, including exploration history, and omits normal defenders/economy. It measures interception after the scout is deployed, not the chance of successful capture in a live match. Do not extrapolate its percentage to matchmaking.

## Diagnosis and changes

- Baseline failures: 20 no-order with only hidden evaluation samples; four no-order with visible path rejections; two policy replans during an existing enter; two chase timeouts. A route rejection is not proof the object is inherently unreachable; it means the tested approach failed. Trace samples separate visibility, legality, safe-route veto, actual enter and confirmed ownership. No terminal engine-enter rejection was observed in the baseline failures. Raw traces may contain hidden target positions for QA diagnosis; decisions never use them to pursue a hidden builder.
- The baseline could finish a 35-second ambush at a vacant expansion, select a different vacant supply, and wait another 35 seconds. In the away trial 13, the USA scout waited at two supplies instead of looking for the builder. Rule 230 limits the opening scout to a single expansion ambush; once at the site it waits at most 12 seconds. After expiry it scouts progressively closer to the intended base (200-world-unit inner ring added, recent goal penalized), and can scout a *currently visible* unfinished building through a checked ground route. The site-specific behavior was actually selected twice in the China focused matrix; most gains come from the broader search. Existing known-detector clearance and path checks remain. No tracking of hidden object positions or goals: rule 229 predicts using only the last two visible observations with a capped lead, for up to 10 seconds.
- **Engine interaction:** `AIUpdateInterface::privateMoveToPosition` deliberately uses a 20-second temporary state for a non-idle AI-originated move. Thus ordering a scout to walk away from an obsolete `AI_ENTER` did not necessarily drop the old enter target. In the 480-unit crossing trial 37 the Hijacker repeatedly reissued tracking/walk orders while stuck and still reported an active enter. 230c explicitly calls `aiIdle` before a new walk when no target is eligible; `GX_FOOT_HIJACK_EXIT` verifies the old state is really cleared. Both mirrored-faction trial-37 failures now capture. The remaining USA failures are crossing at 120 units (two rejected paths) and 240 units (never visible at decision time); none issued an enter. Lateral route experiment 230d did not increase capture count in either focused or natural cases. It moved one natural capture earlier by 23.4s but added repeated path probes and no additional successes; keep the smaller 230c policy until broader testing supports additional probes.
- Xfer version 17 preserves last observed target/position/lead state. All gameplay changes are AI-rule gated for old recordings; diagnostics are read-only, with real state-exit confirmation separately.

## Natural 1v1 comparison (five minutes)

Same eight match/seed combinations as previous 2/8 study: Tournament Desert USA/China and Tournament Island adjacent USA/China, seeds 76543220 and 10035. Count only actual Dozer ownership changes credited to the opening walking Hijacker. Each normal match completed. A capture is not necessarily a win.

| Rule | Captures | Opening Hijacker losses |
|---|---:|---:|
| 228 | 2/8 | 4/8 |
| 230b | 2/8 | 3/8 |
| **230c** | **3/8** | **2/8** |
| 230d | 3/8 | 2/8 |

230c retained both seed-76543220 USA successes (Desert 2:21.90, Island 2:38.83) and gained Tank China on Island seed 10035 (3:46.03). The extra success had explicit stale-enter exit at frame 3539, a new attempt against a different Dozer at 6269 and actual capture at 6781. This is +12.5 percentage points in this small paired sample, not a statistically established general capture rate. Several losing/noncapture natural cases still had repeated path or known-detector rejections; future work should focus on alternative traversable routes outside detector coverage and initial movement timing, not force capture or blindly ignore hazards.

## Local evidence and reproduction

- Selected preview: `build/preview-1.6.13-hijack230c/GeneralsXZH.exe` (SHA-256 `99e6a72c775000c0a7a91840f2bbd9ee1d4f80e1147ad8f535f2e06b566251ac`). Default rule 230. All previous local work preserved; no deployment.
- Controlled logs: `logs/hijack60-{228,229,230,230b,230c,230d}-{usa,china}`; final regression gate `logs/hijack-final230-{usa,china}`. Final parser can re-read any earlier raw trace with revised failure labels. `logs/hijack-natural230b` contains the 228 baseline and 230b comparisons, `logs/hijack-natural230c` and `logs/hijack-natural230d` contain the subsequent eight cases each. Raw local replays/logs are not tracked or published.
- Reusable commands and metric meanings in [AI playtest workflow](../support/AI_PLAYTEST_WORKFLOW.md#moving-dozer-interception-rules-228). Unit tests and name checker: 38 Python tests, 223 code-name references checked against 2117 object and 82 upgrade definitions.
- Exact selected preview passed the final 90% capture gates (USA 37/40, China 40/40) and all scenario completion/movement/construction checks. The recorded 1.6.11 Hostile Dawn replay finished at 13:16 with all 239 CRC comparisons verified (`logs/hijack-final230-recorded-crc`). Windows-only build/test; no cross-platform installation or release.
