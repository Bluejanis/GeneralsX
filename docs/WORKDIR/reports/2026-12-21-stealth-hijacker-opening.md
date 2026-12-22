# Stealth Hijacker opening and raid safety follow-up (next local candidate)

Continuing on the existing Zero Hour worktree, not the frozen 1.6.12 release snapshot. No publication, tagging, release CI or base Generals changes.

## Controlled comparison

All times are simulated game time (30 logic frames/s). The following six synthetic 1v1 fixtures use seed 76543220 (Hijacker opening) for five minutes each. The player is Stealth GLA, against Air Force USA or Tank China. A capture is credited only to the actual opening Hijacker ID, not to any other Hijacker owned by the AI.

| Map / opponent | 212 transport launch / drop | 213 two-person transport launch / drop | 214 / 216 foot available / first forward order | Actual 214 / 216 foot capture |
|---|---|---|---|---|
| Desert USA | 2:36 / none | 1:56 / none | 1:26 / 2:14 | None |
| Desert China | 1:58 / 2:15 | 1:55 / 2:10 | 1:06 / 1:17 | Supply truck 4:19.5 |
| Island USA adjacent | None / none | None / none | 1:16 / 1:57 | Dozer 3:13.5 |
| Island China adjacent | 2:34 / 2:53 | 1:58 / 2:17 | 1:16 / 1:57 | Dozer 3:53.8 |
| Island USA opposite | 2:35 / 3:02 | 1:52 / none | 1:16 / 1:57 | None |
| Island China opposite | 2:16 / 2:41 | 1:58 / none | 1:16 / 1:57 | None |

- A two-person transport often departed faster, but unloaded in only 2/6 vs 4/6 of the three-person transport cases. Do not replace the stronger three-person crew globally.
- Walking captured 3/6, specifically 3/4 closer-start cases (two dozers, one supply truck); 0/2 opposite-start cases. This is evidence for a distance-sensitive policy, not a measured win-rate difference.
- The 216 priority test replicated the 214 actual capture results. It revealed that the initial infantry could sit idle for ~40 seconds while full routes were unavailable. Training/dispatch commands are not evidence of physical progress.
- 218 tried bumping up the queue priority further and moving the Hijacker out of its production footprint. It made all four close-start units available by 1:06 but none actually captured. In the Island cases the infantry sat stationary after the initial move. The long-distance early crew-batch experiment also dispatched earlier but did not unload. These experiments are retained as selectable historical rules, not defaulted in the revised candidate.
- 219 restores the successful walking policy for selected Stealth Hijacker openings against a single dozer-based opponent whose start is less than 2,200 units away, and the full 1+2 transport payload at longer distance. This cutoff is an initial heuristic; sample additional maps/seeds before adjusting it.

## General Technical field safety and compact map alternatives

- The empty, isolated conventional Technical rule checks known static defenses and the actual ground route. It does not disable supported army attacks or control occupied/special-role raid cars. From minute three, a route that crosses a known defensive safety radius can be redirected via a reachable safe exit; a new reservation prevents normal wave/scout orders from immediately overriding the withdrawal. It does not promise immunity from mobile enemy units or unseen defenses.
- Paired Desert USA tests of 213 vs 217 at ten minutes: both recovered the two-person Hijacker transport (ID 191), but 213 later lost the car at 4:29 to an enemy Raptor. With the field-safety rule enabled 217 redirected it at 4:04 and 4:32; it survived ten minutes. These two simulations differ after the new rule runs; a single pair cannot establish a universal survival rate. Desert China ID 188 died during the occupied raid to a Tank Hunter in both.
- Compact map demolition: allow actual lateral ground-path alternatives rather than requiring a long side detour. 213 selected side routes but repeatedly reissued them inside the broad home radius. In the 215 ten-minute experiment China was the only compact demolition drop (3:41, 4 passengers); the transport returned at 4:33. With the exact compact-raid identity and reserved retreat in 218 both cases instead withdrew their crew in the absence of a sufficiently safe approach. This is a safety improvement, not proven improvement to demolition damage or win rate. Do not force a route through known defenses to obtain a drop.
- Dismounted stealth Hijackers prioritize reachable, visible eligible construction vehicles, check detectors, and nearby rocket infantry avoid destroying the vehicle that a nearby feasible Hijacker can capture. Rocket/ordinary demolition behavior is kept scoped as in the verified 212 profile unless explicitly in the compact map experiment.

## Diagnostics and reproducibility

New trace events: GX_FOOT_HIJACK_RECRUIT, START, WALK, STATE, UNBLOCK, ATTEMPT; GX_HIJACK_ACTUAL records the actual capture from the engine's ownership-change path; GX_RAID_BATCH_EXTEND and GX_TECH_DEFENSE_AVOID record the experimental production and field-safety decisions. Compact reports record first availability, first order, first observed movement, actual opening capture type/time, later generic captures separately, and defensive redirects. The events are opt-in; don't confuse an issued command with a successful effect.

Evidence: logs/raid-foot213-214-matrix, logs/raid-compact213-demo, logs/raid-215-field, logs/raid-foot216-priority, logs/raid-transport217-guard, logs/raid-profile218-hijack, logs/raid-profile218-demo, logs/raid-profile218-regression. Reuse the same maps, seats, seeds, simulation frames, AI rules and executable hashes rather than reanalyzing MBs of raw logs. Earlier 212 evidence remains in logs/raid-final212-*.
