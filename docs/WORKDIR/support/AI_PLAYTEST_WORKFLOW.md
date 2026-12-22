# Zero Hour AI playtest workflow

## Start here (low-context routine)

1. Run `python -m unittest discover -s scripts/qa -p 'test_*.py'` (no game required).
2. Run `python scripts/qa/check_ai_names.py --asset-path "<ZH install>"`.
3. Compile **Zero Hour only**, and stage the candidate with its matching BIGs and licensed loose runtime scripts.
4. Run a short paired synthetic replay (same seats, map, seed and simulation frames, baseline rule first).
5. Inspect the compact `summary.md` first, then query only the relevant object IDs and time windows. Keep raw logs on disk.
6. Run extended synthetic tests and recorded CRC regression before releasing. Do not parallelize games on the same computer.

The existing Windows replay CI runs the Python tests and the name check against its extracted Zero Hour data. It does not require a new secret.

## Run a repeatable comparison

PowerShell example (replace the installation path as needed):

```powershell
$exe = 'build/preview-1.6.12/GeneralsXZH.exe'
$assets = 'C:\Program Files\EA Games\Command and Conquer Generals Zero Hour\Command and Conquer Generals Zero Hour'
python scripts/qa/run_ai_suite.py --exe $exe --asset-path $assets --out logs/1v1-short --rules 200 203 --frames 18000 --focus raid scripts/qa/bench/tournament-island/tournament-island-gla-usa-opposite.rep
```

Use a fresh output directory for each suite. Omit `--frames` to use the entire synthetic fixture. Existing human recordings can become AI-only fixtures with `--from-human --frames 60000`; this replaces human seats with Maverick (except observers) and removes recorded orders. Neither these matches nor synthetic fixtures can verify a recorded CRC. They must reach the requested simulated time, and a no-comparison diagnostic (exit 1) is expected. A failure or actual CRC mismatch is not a pass.

Use `--recorded` instead of `--rules` / `--from-human` / `--frames` to verify original replay compatibility; no replay options are rewritten. These runs require actual CRC comparisons and exit zero.

Recompute a different report focus from saved evidence without rerunning games: `python scripts/qa/run_ai_suite.py --out logs/1v1-short --refresh --focus transport`.

Each suite saves the exact replay bytes used, a manifest with executable and staged BIG hashes, asset directory/file metadata (not a full hash of the licensed installation), report JSON, compact `summary.md`, and separate stdout/stderr. The first successfully completed rule in each fixture is the comparison baseline. Only compare matching frame horizons. Rule 193 is the prior 1.6.11 behavior; 194/195 are the first 1.6.12 candidate/experimental flank pair; 196/197 add forward staging and parallel Battle Bus crewing; 198/199 shorten the Buster release and improve crew muster/safe raid routing; 200/201 refine exact-frame release and visible-survivor recovery. Rules 202/203 experimentally reserve a third armed Raptor; 203 also enables the experimental flank and escape search. Neither reserve nor flank is default because their trial results did not demonstrate improved success. Rules 204 (previous default) and 205 (experimental flank) add early batch raid recruitment, reachable-path checks, emergency exits, bus mobile targeting and actual post-snipe reclamation, and staggered Buster escort orders. The third-escort reserve from 202/203 is explicitly disabled in 204/205. Rules 206/207 add alternative economic objectives, safe reachable reconnaissance points and active-route reassessment, with 207 enabling the flank. Rules 208/209 add blast-area withdrawal, health-based demolition payload estimates, early scout/raid separation, home-area vehicle/infantry rendezvous and a smaller first rocket crew; 208 enables the safe flank, while 209 compares direct departure. Use the four Tournament Island fixtures to compare adjacent and opposite starts against China and USA with the same seeds, positions and frame horizons for both rules.

## Trace levels

- No trace flags: ordinary play; no new diagnostic output.
- `-aiTrace`: decisions, losses, capture intent/preparation/effect/cancellation, sampled ability-order overrides, economy/power, unspent cash, superweapon availability, supply stock, air ammo counts, ground combat value, bus occupancy, and strike dispatch.
- `-aiTraceDamage` (also enables `-aiTrace`): projectile launch/detonation/end, actual damage after armor and HP clipping, projectile victim damage, point-defense shots. Use `--trace-damage` on the suite. This is noisier; enable only when needed to learn about actual hit timing, damage, or interception.

The trace is not a gameplay stimulus. The new combat events include object IDs, source and target types, player IDs and logic frames (30 per simulated second). `GX_HIT` is projectile-to-victim linkage; `GX_DAMAGE` is the authoritative damage tally, so counting both doubles damage. Point-defense kills are counted only where the damage can be attributed to the same logged shooter. A projectile disappearing without a detonation is not proof of interception (e.g. cleanup). Air ammo counts are armed/full jets, not ready-to-sortie counts; ground value uses the AI combat-power heuristic, not purchase price. Superweapon disabled samples include any disabled state, not just power loss. Capture override samples are taken at one-second boundaries, not total suppressed commands. Ability effect events indicate trigger execution, not a guaranteed ownership change; use GX_CAPTURE and oil snapshots separately. The explicit cancellation counter covers range/replacement checks, not every possible interruption or unit death. Buster stage/lead/follow/abort records explain which groups actually assembled; `GX_BUS_RECRUIT` reports crew deficits, queued buses, completed barracks and rocket infantry orders; `GX_RAID_FLANK_CHECK` distinguishes a feasible route from a path or risk rejection, while `GX_RAID_FLANK` records the selected waypoint.

## Investigate a specific symptom

```powershell
python scripts/qa/ai_trace_report.py report logs/candidate/match.log --baseline logs/baseline/match.log --focus capture --player 4
python scripts/qa/ai_trace_report.py report logs/candidate/match.log --focus air
python scripts/qa/ai_trace_report.py report logs/candidate/match.log --baseline logs/baseline/match.log --focus bus --to-minute 20
python scripts/qa/ai_trace_report.py query logs/candidate/match.log --object 417 --focus capture --from-minute 2 --to-minute 5 --limit 30
python scripts/qa/ai_trace_report.py query logs/candidate/match.log --event GX_BUSTER_IMPACT --event GX_BUSTER_FOLLOW --limit 20
python scripts/qa/ai_trace_report.py query logs/candidate/match.log --event GX_DAMAGE --contains Chinook --limit 20
python scripts/qa/ai_trace_report.py report logs/candidate/match.log --json
```

Focus areas: overview, capture, air, economy, transport, combat, and narrow **buster**, **bus**, **raid** reports. Reports give counts/deltas, repeated cancellation reasons, source/target types with zero damage, and first evidence timestamps and raw log line numbers. Query matches known object-ID fields (not arbitrary numeric values). In older traces a missing diagnostic family means unknown, not zero. Trace schema distinguishes new basic versus detailed instrumentation.

For Bunker Buster escorts, compare the first positive Raptor weapon damage with the Stealth Fighter's first positive weapon damage and the subsequent bunker-ejection event separately. The current intended release delay is 39 simulation frames (1.3 seconds); this does not guarantee the same interval between actual damage events. `GX_BUSTER_CARGO` and `GX_BUSTER_EJECTED` distinguish empty tunnels, all occupants killed by the Buster, and survivors. For the 90% goal use **groups with surviving units hit by linked Raptors (including `GX_BUSTER_RETARGET` recovery) within five seconds / groups with surviving ejected units**; count distinct units damaged as a separate metric. Do not include empty tunnels or groups fully killed by Buster in that denominator. No observed hit is not a timing success. `GX_BUSTER_RESERVE` indicates a third armed jet was available. For bus tests compare distinct full buses, time to full and proportions of empty/idle samples (sampling frequency changed from five to two seconds) rather than raw sample counts; `GX_BUS_MUSTER`, `GX_BUS_DETAIL`, and `GX_BUS_JOIN` explain crew availability and movement. For flank tests, compare eligible checks, feasible selections, distinct flanked transports that unload, transports lost and damage/economic effects; do not treat a selected route as a successful raid. For oil capture, check completed effects, ownership changes and local opposition, not just order counts. For power planning, compare completed power, demand, pending capacity, treasury, and disabled superweapons. A single seed is evidence, not a strategy verdict.

## Keep AI session costs down

- Store acceptance tests, map/seed/rule sets and expected trace fields in the repo, not in chat history.
- Use the suite/summary as the handoff, then pull bounded raw evidence only for anomalies. The report is typically a few KB versus MBs of detailed logs. The byte ratio is a rough context-size proxy, not a measured model token count.
- Gate cheap checks (names, Python tests, build) before launching long matches. Start with 5–10 game minutes; use full 30+ minute tests for late-game behavior.
- Keep baseline and candidate on identical fixtures and vary one strategy rule at a time; run additional seeds before judging wins or losses.
- Prefer reusable narrow metrics over another custom one-off parser. Update the trace schema and tests when adding a new event.
- Keep game data and private raw replays local; don't upload them. Only committed synthetic fixtures and QA tools belong in the repository.


## Focused combat and transport scenarios

Use a unique empty output directory per run. These scenarios are explicitly opt-in, only operate in a headless synthetic replay with detailed damage tracing and rules >= 204, and use the actual Zero Hour engine/asset definitions:

```powershell
python scripts/qa/run_ai_focused.py buster --exe $exe --asset-path $assets --out logs/buster-simultaneous
python scripts/qa/run_ai_focused.py buster-split --exe $exe --asset-path $assets --out logs/buster-staggered
python scripts/qa/run_ai_focused.py buster-confirm --exe $exe --asset-path $assets --out logs/buster-confirm
python scripts/qa/run_ai_focused.py buster-adaptive --exe $exe --asset-path $assets --out logs/buster-adaptive
python scripts/qa/run_ai_focused.py buster-preferred-stage --exe $exe --asset-path $assets --out logs/buster-preferred
python scripts/qa/run_ai_focused.py bus --exe $exe --asset-path $assets --out logs/bus-recrew
```

Each Buster sweep has 90 cases. Confirm varies five requested distances, six formation phases, and three cargo mixes; a requested 400-unit rally is moved outward to the production minimum; preferred-stage uses 850–1,400-unit sites only. The actual bomber distance is saved in JSON. Distinguish first positive stealth-fighter damage, first Raptor damage, the later bunker ejection, and first positive damage to an ejected unit. A group may hit at least one but not every ejected target; the report distinguishes these. The bus fixture uses actual engine pilot-kill damage and regular AI reclamation/boarding, then a second mobile combat phase. It does not test a Jarmen Kell aiming decision.

Do not set `GENERALSX_QA_SCENARIO` in a regular replay or normal game environment; the runner passes it privately to a child process, and it is not a recorded gameplay stimulus. Focused scenarios test controlled unit/weapon behavior, not full AI strategic selection, network synchronization, or CRC compatibility.

For live-match evidence, `GX_RAID_PATH_CHECK` records actual ground-route candidate length/nodes/acceptance, `GX_RAID_ADJUST` a repaired destination, and `GX_RAID_EMERGENCY_EXIT` an escape route when already exposed to a newly discovered defense. `GX_RAID_GO` may occur more than once per vehicle; use first dispatch frame, unique vehicles, passenger drops, and source-linked damage for a success comparison. `GX_BUS_TARGET` gives mobile-target orders. The compact reports retain evidence for each stage without feeding raw traces into a coding model.

### Technical raid outcome diagnostics (rules 206+)

- `GX_RAID_STATE`: one-second position, HP, onboard count, goal position, unsafe route and currently inside a known defense safety radius; this is not a measurement of time actually under fire.
- `GX_RAID_SITE`: selected reachable candidate, target ID (zero for reconnaissance), coordinates, score and candidate count. `GX_RAID_NO_SITE`: no viable candidate. Repeated site selections during a match are not distinct attacks.
- `GX_RAID_CARGO`: actual contained passenger IDs and chosen target immediately before the dismount order. The report links positive damage and kills within 30 simulation seconds to these passengers, distinguishing damage to the intended target; allied-player damage is not distinguished from enemy-player damage by this trace schema. No cargo event means crew-linked damage is unknown.
- `GX_RAID_MUSTER`: every five seconds while an incomplete crew waits at home, records aboard/free/actively entering counts, transport position and distance to nearest eligible infantry. Stale goal IDs are not active enter orders. Nearby blocked enter attempts can be refreshed.
- `GX_RAID_WITHDRAW`: selected blast-clearance waypoint after passengers left. Compare unique dispatched/dropped vehicles, first arrival time, transport losses (including own-player losses), identified target damage, and crew damage. A drop order is not proof of a destroyed objective, and transport survival means only that it survived the tested time horizon.

### Follow-up: seed pairs and actual Technical boarding (rule 210+)

`run_ai_suite.py` accepts `--seeds 31415928 76543220` in synthetic mode.
Together with `--rules 208 210` it runs the Cartesian product of
fixtures, seeds and rules. Keep recorded CRC runs separate and never rewrite
the seed of a human recording. Use unique output directories.

- `GX_RAID_BOARD_ACTUAL` records the actual contained-by transition and seat count. Compare with `GX_RAID_LOAD` (enter order); the pre-first-launch statistics count distinct actual entrants, not the number of repeated orders.
- `GX_RAID_HANDOFF_PLAN`, `GX_RAID_HANDOFF_STATE` and `GX_RAID_HANDOFF_RELEASE` distinguish planned escape, observed clearance and release on timeout. `GX_RAID_HOME` confirms arrival at the friendly home radius, not match-long survival.
- `GX_RAID_MUSTER_RELOCATE` is an opt-in trace for a stalled transport's clear-ground relocation. More relocation orders alone are not success.
- `GX_RAID_ABORT_RESERVED` and `GX_RAID_ABORT_HOME` measure failed Hijacker raid withdrawal separately from dismount return.
- Inspect the raw trace only for a flagged event or to resolve source/target IDs. For ordinary comparisons use `summary.md` or the structured `results.json` and focus filters rather than supplying an entire multi-megabyte trace to a model.

### Early walking Hijacker and field Technical protection (rules 213+)

For a paired Hijacker-opening comparison, run the six Tournament Desert/Island adjacent/opposite USA and China fixtures with seed 76543220 and the same frame limit. For compact demolition compare Desert USA/China with seed 31415928. The initial six-case matrix uses 9,000 frames; the compact-route and withdrawal cases use 18,000 frames.

- GX_FOOT_HIJACK_RECRUIT / START / WALK distinguish queued production, assigned actual infantry, and its first forward order; GX_FOOT_HIJACK_STATE samples position and goal. GX_FOOT_HIJACK_UNBLOCK is a local movement experiment, not a success. Compare first observed progress, not only order timing.
- GX_HIJACK_ACTUAL is the engine-level successful vehicle ownership change and contains the original actor and target ID/type. Match actor ID to GX_FOOT_HIJACK_START or the actual GX_RAID_CARGO IDs. Do not credit later unrelated Hijackers toward opening success.
- GX_RAID_BATCH_EXTEND is an accepted addition to a matching production work order. Demand, accepted queue entries, actual produced infantry, boarding and departure are different.
- GX_TECH_DEFENSE_AVOID records a redirect of an isolated conventional empty Technical away from known defense exposure; confirm the actual unit remained alive and distinguish later redeployment or mobile-unit damage from the raid's outcome.
- A faster first order or dispatch can actually reduce capture/dismount. Select the default using actual effects and paired regression results rather than early timing alone. See the [opening experiment report](../reports/2026-12-21-stealth-hijacker-opening.md).
