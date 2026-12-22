# 1.6.12 candidate: AI diagnostics and validation (2026-12-21)

Zero Hour only. Local Windows x64 RelWithDebInfo candidate: `build/preview-1.6.12/GeneralsXZH.exe`. SHA-256: `79ea99b40a7a000eacdbf7db395bfc6391d941e9cf89c950d41d81dea40dbc83`. No official release, installed preview update, source commit or base Generals change.

## Verification results

| Test | Result | Evidence |
|---|---|---|
| Python QA | 18 tests passed | `python -m unittest discover -s scripts/qa -p 'test_*.py'` |
| AI identifier check | 182 references, 2,117 objects, 82 upgrades; no unexempted unknowns | `check_ai_names.py --asset-path <ZH>` |
| Recorded Hostile Dawn, original rules 193 | All three passed: 239 + 384 + 590 = 1,213 verified CRC comparisons | `logs/hostile-dawn-final-crc/summary.md` |
| Synthetic Hostile Dawn #3, candidate 194 | 60,000 requested frames, 33:20; 153,375 GX events, no malformed complete records | `logs/hostile-dawn-final-194/summary.md` |
| Tournament Desert GLA vs China and vs USA | Four 10-minute runs, rules 194/195, all reached requested time. GX event sequences identical by matchup; no flank route selected | `logs/1v1-flank-194-195-short/summary.md` |

Synthetic replays deliberately contain no recorded CRC to compare; completion is not a replay CRC verification. Tests used the installed licensed game data and ran sequentially on the authorized local PC, not Blue-Legion.

## Findings to prioritize

- **Capture order interference:** earlier same-seed ten-minute GX=194 run had 1,334 explicit cancellation events across players 4 and 5; guarded run had 29. The two had seven ability triggers in both runs, so fewer cancellations alone do not prove improved captures. In the full earlier and final same-seed runs, all explicit cancellation events fell from 1,102 to 33. P4/P5 ownership changes went from two to ten, but neutral/garrison ownership transfers can contribute and matches diverged. Remaining concentrated cancellation: unit 418/target 241, 16 events, first at 5:10 (final log line 7154); AI state 1 (movement) is the dominant remaining replacement reason.
- **Bunker Buster timing:** 25 impact events, 45 follow-up orders, 12 linked first positive damage observations. Average delay 5.47 seconds from impact; all 12 were later than three seconds. This does not meet the two-second goal. The next experiment should log actual escort candidate readiness, staging position, estimated time to weapon release, projectile travel, and whether another order interrupts the escort. Only tune against measured damage timing.
- **Chinook defense:** 21 logged Chinook point-defense shots in the full synthetic test; e.g. at 23:30 P3 Chinook 492 destroyed missile 22321 (lines 99794–99796). At 25:28 two different P6 Chinooks 2585 and 345 shot down missiles in quick succession (lines 106787 onward). Confirms the point-defense mechanism, not combat invulnerability or the effectiveness of deliberate simultaneous strikes against separate Chinooks. Positive Chinook-target damage in this run was a source-less fatal event, not evidence of a combat kill.
- **Battle Buses:** players 2 and 5 had 36 buses observed, nine ever reached at least four passengers. 53 deployment order events (may repeat the same bus), and 409 of 1,077 occupancy samples were empty. Still worth improving the infantry/transport allocation and idle buses.
- **Air and economy:** P3/P6 average armed Raptors 16.71/14.98; do not confuse armed with actual sortie-eligible fighters. 24/27 Raptor losses, 200/145 abort events. P3/P6 retained 75,445/12,000 cash at the end. Three and two rich-low-power samples respectively. Large cash reserves/late spending and better strike timing deserve a targeted next test.
- **Emergency defense:** 340 emergency-tunnel samples and 67 Chinook-screen orders occurred, confirming these paths were exercised. They are not proof each tunnel was destroyed promptly or all airfields saved.
- **Flanks:** in GLA vs China no raid-go event, and in GLA vs USA five raid-go events, but neither matchup emitted GX_RAID_FLANK under 195. The experimental route should stay opt-in. Add route eligibility/rejection diagnostics and use a longer-distance fixture or scenario with the precise raid prerequisites; one seed per matchup is insufficient to judge performance.

## Efficient session handoff

Use `docs/WORKDIR/support/AI_PLAYTEST_WORKFLOW.md` and the summary files rather than reading entire raw traces. The final detailed full-match log is 13.7 MB; the refreshed suite overview is approximately 3 KB (about 4,500x smaller in bytes, not measured token savings). The 2.4 MB short trace also condensed to ~2 KB. For exact evidence use object IDs and narrow time/event queries; `run_ai_suite.py --refresh` rebuilds the focus report without replaying the game. The raw evidence remains local.
