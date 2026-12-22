# Technical raid follow-up — local 1.6.13 candidate

Deployment of 1.6.12 was handed off to Claude by Janis. No deployment or GitHub mutation in this follow-up. The 1.6.12 source snapshot under `build/release-1.6.12-source/` and staged Windows executable under `build/preview-1.6.12/` remain unchanged; use the snapshot rather than the moving worktree for the 1.6.12 release. Zero Hour only.

## Rule 210: coordinated demolition handoff

- Use the actual contained crew's IDs. Plan an accessible dismount and an outward vehicle route with distance from the projected blast; if an exit is unavailable, don't unload there. Reserve the exact car and crew against conflicting generic orders. Release the crew after clearance or a bounded four-second wait. Keep the car under retreat control until it reaches friendly territory or the reservation expires.
- The old empty-car heuristic could commandeer unrelated Technicals. It remains only for historical rules.
- New telemetry records actual boarding (not merely an order), handoff plan, evacuation progress, release and arrival at the home radius. Log once per relevant event; compact reports show prelaunch boarding span, mean wait from enter order to actual boarding, and unique home/clear vehicles.
- The runner supports `--seeds` with explicit unsigned seeds for paired comparisons. Keep original fixture, rules, seed, match length and binary SHA in results. Use `--focus raid` for concise evidence.

### Paired 208 vs 210: original Tournament Island fixtures

Eight five-minute synthetic runs completed. Times below are simulated time.

| Opening | 208 first departure/drop | 210 first departure/drop | 210 result |
|---|---|---|---|
| China adjacent rocket | 2:23 / 2:41 | 2:23 / 2:41 | Same dozer kill; car survived 5:00 |
| China opposite demolition | 1:58 / 2:42 | 1:58 / 2:41 | Power plant destroyed; car clear 2:46, home 3:29, later redeployed and lost to Red Guard at 4:16 |
| USA adjacent | Normal opening | Normal opening | Not a raid test |
| USA opposite demolition | 1:56 / 2:32 | 1:56 / 2:31 | Power plant destroyed; car home 3:07 and survived 5:00 (208 lost it to its own crew at 2:37) |

Both demolition cars reached their home radius after their successful drop, compared with no confirmed return in the old run. Both were released on the four-second timeout rather than waiting for true clearance; the observed successful detonation was later. This is small-sample evidence, not a guaranteed success rate. The China car's later death happened after the return, not while withdrawing.

### Broader 208 vs 210 tests

Twelve more 10-minute synthetic runs: Tournament Island adjacent Hijacker seed 76543220 against USA/China, and Tournament Desert vs USA/China with demo seed 31415928 and hijack seed 76543220. All completed. Neither rule launched the four Hijacker cases by the 3-minute cutoff. Both launched the two Desert demolition cases but neither dropped the crew: reachable safe approach remained unavailable. Safe ground path/known defenses are not proof of safe movement against a changing or still-hidden enemy.

The early Hijacker opening was choosing five seats, and the standalone hijacker role competed for the first recruited unit. Crew boarding was frequently blocked even near the vehicle. This motivated the experiment below.

## Rule 211 experiment — not the final profile

Use a 1-Hijacker/2-rocket-infantry payload, reserve the opening's hijacker for its transport, prefer enemy dozers when known, avoid treating missile projectiles as infantry, and relocate the vehicle to a nearby mutually reachable clear space if its actual onboard count stalls for five seconds. Record relocation orders and wait before reissuing boarding.

Four 10-minute Hijacker synthetic cases (seed 76543220):

| Map / opponent | 210 launch / drop | 211 launch / drop |
|---|---|---|
| Island USA adjacent | No / no | No / no; 3 aboard by 2:34, no safe site |
| Island China adjacent | No / no | 2:34 / 2:53; 4 aboard at drop, crew lost to mobile troops |
| Desert USA | No / no | 2:36 / no; Patriot revealed, emergency exit, later car killed by Patriot |
| Desert China | No / no | 1:58 / 2:15; supply truck destroyed by landed rocket infantry; later crew and car lost |

This improved dispatch (0/4 to 3/4) and dismount (0/4 to 2/4), but the policy did not reliably preserve the crew or car. The Desert China Hijacker itself died; the later successful dozer theft was a different unit, not creditable to this raid.

On the original four Island tests, applying relocation across all opening types introduced regressions: the 211 China adjacent rocket transport left with a slightly later crew, dropped farther into enemy territory, and was killed by a Gattling Cannon; the China opposite demolition car did not reach home before a Tank Hunter killed it. Therefore 211 is kept as an experimental comparison, not promoted unchanged.

## Rule 212 selective profile

The original verified rocket and demolition behavior is preserved by limiting the smaller crew, boarding relocation and projectile exclusion to Hijacker openings. The first 212 candidate (`9516b254...`) reproduced all three successful original Island openings including both demolition returns. The Desert USA car escaped the Patriot and reached home at 2:53, but was accidentally relaunched before the opening ended and was killed by the same Patriot later. The final 212 candidate waits for actual evacuation and ends the failed opening instead of relaunching; the normal standalone Hijacker defense can then resume.

In the final Desert USA rerun, the three-person transport launched at 2:36, discovered a Patriot and began emergency withdrawal at 2:45; it safely returned the crew home by 2:54. No further raid dispatch of that vehicle was logged. The conventional AI later sent it back into battle, and the Patriot killed it at 4:26. This separates successful raid withdrawal from later ordinary army survival: avoidance of a newly known defense is not universally solved for all movement orders. Standalone Hijacker behavior also achieved a Medic theft later in the match (not credited as a successful raid objective).

### Final local candidate and repeatable evidence

- `build/preview-1.6.13-final/GeneralsXZH.exe` (next local candidate, rule 212), SHA-256 `9a90e0fd5f824f877815d000ba8486ade05c1acb84ed4b18bce490572391e012`. Staged alongside assets and dependencies, not installed and not an official version.
- 44 completed synthetic simulations across baselines, experiments and final verification. The final executable completed all eight tests (four 5-minute original Island cases and four 10-minute Hijacker cases). Compared the original Island cases against rule 210 event by event for actual boarding, departures, cargo, dismount, handoff release and return home; all four event sequences matched exactly.
- Final Hijacker outcomes: 3/4 dispatched before 3:00, 2/4 unloaded near an economic target, 1/4 destroyed the linked target (Desert China supply truck), 1/4 completed an intentional return home without a drop (Desert USA). The previously selected 208/210 profile dispatched 0/4. A route denied in one case is not a loss, and a successful dispatch or drop is not a kill.
- The exact final staged binary also passed all 239 original replay CRC comparisons in the 1.6.11 Hostile Dawn recording (13:16 simulated, 62.6 seconds wall time). This verifies that specific recording, not every replay or cross-platform multiplayer.
- 32/32 Python QA unit tests, including seed/rule pairs and recorded CRC verification; 207 named references checked against 2,117 objects and 82 upgrades. No whitespace errors.
- Evidence directories: `logs/raid-handoff-208-210/`, `logs/raid-handoff-hijack-seed/`, `logs/raid-handoff-desert-seeds/`, `logs/raid-muster211-*/`, `logs/raid-retreat212-*/`, `logs/raid-final212-*/`. Read summaries before logs; the raw replay fixtures are local.

## Obsidian PM handoff

Vault was readable but outside the writable project roots. The following task status can be copied to `generalsx-ki-taktiken-janis.md` and the local-preview line to `generalsx-multiplayer-tests.md`:

- [x] Coordinate actual demolition passengers and transport exit; preflight outward ground path, keep the transport under raid control during withdrawal. Verified both original opposite-start vehicles made it home.
- [x] Improve Hijacker preparation and blocked boarding: one Hijacker and two rockets, only move a stalled transport to clear reachable space; keep the standalone Hijacker role from taking the first opening passenger. Limit the behavior to Hijacker openings after other opening types regressed.
- [x] Additional fixed seeds and Tournament Desert tests, including ten-minute horizons. Detect newly discovered defense; abort, return crew home, wait for real evacuation and do not start the failed raid again during the same opening.
- [x] Extend diagnostics: actual boarding timestamp, boarding relocation, transport/crew release, successful home return and failed-raid home return. Pair seeds in runner; extend regression tests.
- [x] Local next candidate staged separately at `build/preview-1.6.13-final/GeneralsXZH.exe`. 1.6.12 remains independent and deployment is handed off to Claude.
- [ ] Reduce remaining preparation delay (second rocket soldier usually finishes late; a transport cannot board someone who does not exist yet).
- [ ] Desert USA/China demolition safe approach: both 208 and 210 launch but did not identify a viable dismount location; test earlier scouting and multiple goal/exit routes.
- [ ] Make conventional army path selection respect known static defense avoidance for vulnerable fast vehicles after a raid returns; the recovered USA Technical died to Patriot later in ordinary combat, not upon withdrawal. Do not apply a blanket permanent exclusion to the entire army, which may need to attack defenses with an appropriate force.
- [ ] Improve small-foot crew target selection and coordination around mobile enemy infantry, and test more permutations before treating the Hijacker rush as reliable.
