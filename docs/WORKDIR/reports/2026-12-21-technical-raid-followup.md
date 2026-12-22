# Technical raid follow-up (1.6.12)

## Findings and changes

The previous 204/205 opposite-start Tournament Island trials dispatched at 2:15/2:20, but did not drop passengers. The logs showed repeated attempts to approach one supply pile, unsafe routes and emergency exits. A safe alternative route to a different economic objective was missing.

- Rule 206 pairs an economic target (never a defensive building) with an actual safe vehicle route, a dismount point and a reachable infantry approach. It searches alternate economic targets and outer base/supply reconnaissance points. Known unfinished defenses are also avoided. Scout points prefer shrouded locations but permit fogged locations outside current vision; a shrouded-only experiment failed dispatch altogether.
- 207 enables the existing ground-path-verified flank over the reconnaissance plan. 208 promotes that flank, adds dynamic demolition count estimates at the logged 500 damage per terrorist (not a guarantee for all armor/variants), retargeting when a suitable objective is revealed, blast clearance and early return after dismount, scout-role separation, three-rocket first payload and safe home-area vehicle muster. 209 compares direct departure with the otherwise identical logic.
- The transport preserves safe movement instead of replanning every second, but reevaluates its actual path when new defenses become known. It may still need to retreat when no safe route exists. Do not interpret these checks as omniscient avoidance of hidden or newly built defenses.
- `GX_RAID_STATE`, `GX_RAID_SITE`, `GX_RAID_NO_SITE`, `GX_RAID_CARGO`, `GX_RAID_WITHDRAW`, and `GX_RAID_MUSTER` support compact reports. Actual passenger IDs are recorded at the dismount order; linked post-drop positive damage is measured for 30 seconds. Damage to allies is not distinguished by the current cross-player trace schema. A target site is not a hit, a drop order does not guarantee an objective kill.

## Intermediate outcomes

In `logs/raid-recon2-206-207/`, both USA and China flanks unloaded three terrorists. The 206 USA direct attack destroyed a power plant; 207 China destroyed a power plant with its landed crew. Both of those successful vehicles were lost to friendly terrorist blasts, motivating withdrawal. A subsequent 208 test (`logs/raid-withdraw-208-209/`) against opposite-start China destroyed two power plants (one by the vehicle, one by its passengers), and its Technical survived through 5:00 instead of being lost. The scout-role and home-muster refinements were then tested separately.

Each headline is a specific synthetic match observation; the positive results do not establish a population success rate. Old recordings remain rule-gated. No base Generals changes.

## Final staged build and four fixed-seed runs

Executable: `build/preview-1.6.12/GeneralsXZH.exe`, rule 208 default, SHA-256 `d873a09f5072be5d6e1035290f395c18760a57d44948aa226210b90066d0c8d0`. All four five-minute synthetic runs completed with no expected recorded CRC comparisons (`logs/raid-enter-final-208/summary.md`).

| Tournament Island | Opening | First launch | First drop | Observed economic outcome | Vehicle |
| --- | --- | ---: | ---: | --- | --- |
| China adjacent | Rocket | 2:23.13 | 2:41.13 | 3 rocket infantry; destroyed dozer at 2:50.73 | Survived 5:00 |
| China opposite | Demolition | 1:58.13 | 2:42.13 | 3 terrorists; destroyed 1,500-HP power plant at 2:51.10 | Lost to Red Guard at 4:10.83 |
| USA adjacent | Normal | — | — | Not a raid seed, no failure implied | — |
| USA opposite | Demolition | 1:56.13 | 2:32.13 | 3 terrorists; destroyed power plant at 2:39.50 | Lost to own terrorist blast at 2:37.10 |

All three selected raid openings used a reachable flank, unloaded and caused a linked economic kill (3/3 in this small sample). Baseline 204/205 had no unloaded transports in the two opposite-start pairs and the adjacent China rocket opening did not dispatch. Relative to earlier opposite-start dispatches, USA was 19 seconds earlier and China 22 seconds earlier. Across final runs, actual crew-linked cross-player damage within 30 seconds was 313, 1,499 and 1,157 respectively; intended-target damage was 249, 1,499 and 797. Remaining crew and vehicle losses vary. The USA vehicle's attempted withdrawal remained too close to a friendly blast; the China vehicle's later death was due to mobile infantry, not a defensive structure. No static defense killed a dispatched vehicle in these three runs.

The adjacent rocket muster diagnostics showed crew stalled 50–70 units from the Technical with stale/non-enter goals. Fix: count occupied seats before asking for more occupants; distinguish actual Enter state from lingering goal object, and refresh nearby blocked enter attempts every five seconds. This changed the adjacent rocket opening from no dispatch to a successful drop and reduced the opposite-start muster times. The vehicle can meet distant crew in the safe home area. Do not assume this fixes every boarding obstruction.

Additional 29 Python QA tests pass; name check passed 206 object/upgrade references. Intermediate recorded CRC checks passed both prior candidate hashes. The exact final staged hash also passed 239 recorded CRC comparisons in the original 1.6.11 Hostile Dawn replay (13:16 simulated, 60.4 s wall; `logs/raid-enter-final-crc/summary.md`).

## Next validation

- More Tournament Island seeds and other maps (including hijack openings), broader army mixes and 10+ minute matches. The sample of three raid openings does not establish a general 100% rate.
- Improve vehicle blast clearance by checking safe movement away from projected detonation point and reserving the transport until it has fully cleared it. Avoid relaunching an empty transport into the enemy base; measure end-to-end survival, not just departure. Verify evasive mobile-unit interactions.
- Monitor the geometry-dependent boarding failure and measure time to first/last actual crew entry, including stalled enter state.

## Obsidian handoff (vault not writable in this session)

`generalsx-ki-taktiken-janis.md`:
- [x] Technical-Rush: alternative Wirtschaftsziele, befahrbare Aufklärungs- und Flankenrouten; erkannte Verteidigung (auch im Bau) meiden; bei blockiertem Ziel erneut planen. Tatsächliche Fahr- und Fußwege prüfen.
- [x] Rekrutierung/Bemannen: Scout-Rollen trennen, beim Sammeln entgegenfahren, alte Einsteigeziele und blockierte Einsteigeversuche korrigieren. Drei Raketensoldaten beim ersten Rocket Rush.
- [x] Tournament Island: 3/3 ausgewählte Rush-Starts mit Absetzen UND Wirtschaftsgebäude-/Dozer-Abschuss. China adjacent 2:23/2:41 Dozer, China opposite 1:58/2:42 Kraftwerk, USA opposite 1:56/2:32 Kraftwerk. USA adjacent normale Eröffnung; kein Rush-Versuch.
- [ ] Rückzug nach Absetzen: im finalen Test ein Transport durch eigene Explosion, einer später durch Red Guards verloren; erster China-Transport überlebt. Weitere Seeds und Hijacker-Rush testen.
- [x] Diagnose: tatsächliche Besatzung, Zielschaden, Fahrzeugverlust, Position, Musterungszustand und Rückzugsweg automatisch auswerten.

`generalsx-multiplayer-tests.md`:
- [x] Windows Preview 1.6.12 mit Regeln 208 lokal unter `build/preview-1.6.12/GeneralsXZH.exe` bereitgestellt; noch keine offizielle Veröffentlichung oder Installation.
