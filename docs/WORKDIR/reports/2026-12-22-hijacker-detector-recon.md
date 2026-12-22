# Detector-aware Hijacker pursuit and fresh reconnaissance (rules 233–234)

## Root cause: Island adjacent / Tank China / seed 10177

Rule 232a stopped at (1289,1504), about 215 units from the known Gattling Cannon (1424,1336), frame 3929 onward. Although 20 of 31 candidate destinations initially passed the cheap connectivity check, none passed full terrain + detector route validation. This did not prove there was no traversable route: the old controller assigned a uniform 350-unit stealth-detection exclusion circle. `Tank_ChinaGattlingCannon` in the installed INIZH.big has `DetectionRange = 200` (vision and weapon targeting data differ). The scout was outside the actual reveal radius but inside the incorrectly inflated exclusion. The old engine ground-path query also does not plan around these circles; checking a resulting path is not equivalent to finding a detour.

Rule 233 reads the real `StealthDetectorUpdate` range and target kind filter (including non-mine-only detectors); uses a 10-unit safety margin and validates two actual terrain routes around a detector via a waypoint. It allows a visible legal Dozer within 200 units to override the strict exclusion if actual checked approach length is at most 240 and summed buffered detection exposure is at most 90 units. Other recon paths remain hazard-checked; no planned escape route, no hidden target position. The risky route is only an estimate: the capture is still performed by ordinary engine enter/collision. Detector radius uses static module configuration with effective vision as fallback, not a hidden vehicle destination; known but fogged buildings are treated conservatively.

Rule 234 tracks four observed construction sites (progress confirmed by successive visible construction-percent samples; expiry after seven seconds), gives active construction priority over a stale lead, preserves an ongoing useful direction-of-travel search, rejects backward lead following after passing it, prioritizes fresh shroud coverage and penalizes recently reached locations. Four visited points and four site records are serialized in AIPlayer xfer v18. No preplanned escape route; the user's preference is to prioritize capture even at some risk. Fresh recon applies only to the opening stealth Hijacker, not other armies' routes.

## Targeted replay

230 captured the second Dozer at frame 6509; 232a/b/c failed to capture. 233 captured the first Dozer at frame 6399 (3:33.3) after a trace of 19.8 world units of estimated buffered exposure. 234 captured that same first Dozer at frame 6098 (3:23.3), without a risk order, on a different route around the known cannon. The sampled position was 238.9 units from it while approaching. This is evidence of a successful alternate approach, not proof of an exhaustive safe-path search around arbitrary combinations of detectors. `logs/hijack234-targeted/`.

## Focused tests

- Original 80-case matrix: 233 and 234 retain **79/80** (230 77/80; 232a 79/80). Mean capture time over all 79 successful cases: 233 21.32s, 234 20.47s. Moving away: 233 40.41s, 234 36.31s over 16 cases. Remaining failure is never-sighted USA crossing target. `logs/hijack-matrix-{233,234}-{usa,china}`.
- Added **12 powered Gattling Cannon trials** with three geometries (outside real detection range, blocking direct route, close risky capture), two distance variations, mirrored sides. Fixture includes a real power plant and verifies production >= consumption > 0, real cannon position, actual source-linked Dozer capture and the Dozer alive / owned at trial end. Cleanup waits 30 frames before each new trial to release destroyed structures' footprints. The first detector experiment failed one placement in 233/234 and is not counted; the corrected `logs/hijack-detector-{230,233,234}-b` cohorts all completed, identical cannon positions and power 10/3 in all cases. The strategic AI is paused in this fixture: the captured Dozer has no follow-up builder movement, so retention under the cannon is a deliberately stringent outcome, not a normal-play survival estimate.

| Rule | Actual ownership changes | Retained at end | Destroyed after capture | Hijacker lost before capture |
|---|---:|---:|---:|---:|
| 230 | 2/12 | 2 | 0 | 1 |
| 233 | 8/12 | 4 | 4 | 0 |
| 234 | 8/12 | 4 | 4 | 0 |

By geometry, actual captures for 230 → 234: outside actual radius 2/4 → 2/4; direct-route obstacle 0/4 → 2/4 (both retained after actual detector detour orders); close risky capture 0/4 → 4/4 (all four destroyed after capture roughly 17.6–17.9s later by the Gattling Cannon; no strategic retreat in this test). The two non-captures for each of the first two geometries are due to the map/discovery/terrain constraints; no guarantee every flank is traversable. Dozer denial is distinct from a retained usable captured builder.

## Fresh natural cohort

Preselected 24 independent paired five-minute normal matches on the same four compact map/faction fixtures as before (Tournament Desert and Island adjacent against USA/China). Seeds 10219, 10295, 10300, 10304, 10346, 10388 are the first six ascending seeds after 10177 selecting walking Hijacker opening index 2 for both choice counts (5 and 6), not selected by results. Rule 230 baseline: all 24 scout openings activated, 3/24 captures, 13 losses before capture. Do not compare against earlier 11/24 natural results without pairing the same seeds. Candidate 234: all 24 openings, **16/24 captures (66.7%) vs 3/24 (12.5%)**, losses before capture 5 vs 13, 13 paired improvements and no paired capture regression. `logs/hijack24-fresh-candidate234/paired-hijack.md`.

| Map / opponent (6 seeds each) | 230 captures | 234 captures | 230 scout losses | 234 scout losses |
|---|---:|---:|---:|---:|
| Desert / China | 0 | 4 | 2 | 0 |
| Desert / USA | 1 | 5 | 2 | 0 |
| Island adjacent / China | 2 | 6 | 4 | 0 |
| Island adjacent / USA | 0 | 1 | 5 | 5 |

The new counter links actual capture IDs to subsequent death traces: 2/3 baseline captures vs 9/16 new captures have no death recorded at five minutes (one vs seven subsequently destroyed). This is not proof of current ownership if the unit could be stolen again. All five Desert USA captures were subsequently destroyed, while all four Desert China captures had no death recorded. Capture risks are not the same as keeping a usable Dozer; the next improvement is to move the newly stolen builder out of immediate danger if possible (not plan an escape route for a Hijacker before capture). Island adjacent USA remains the weakest practical test.

234 used 16 directional, 3 alternate approach, 1 detector detour, 5 risk and 3 active construction orders. Desert USA seed 10219: two fresh-site orders at frames 3479/3509, actual Dozer capture at frame 3747 (roughly eight seconds after the second site order). Distinct rule 233 did not run the full fresh cohort, so do not attribute the entire gain to either change individually. Both 233/234 passed targeted/controlled comparisons.


Trace diagnostics: `GX_FOOT_HIJACK_DETECTOR` reports configured range and actual distance; `GX_FOOT_HIJACK_DETOUR` records accepted intermediate checked path, `GX_FOOT_HIJACK_RISK` buffered exposed length, `GX_FOOT_HIJACK_FRESH_SITE` recent observed progress-based order; none alone counts as capture. The focused report now separates actual ownership changes, retained Dozers, destroyed-after-capture, and loss before contact. `scripts/qa/compare_hijack_suites.py` also summarizes new trace metrics. Source/QA fixtures are Zero Hour only, no deployment or installed-preview overwrite.

## Local build and validation

Promote rule 234 as `AI_RULES_CURRENT`. Final playable stage `build/preview-1.6.13-hijack234/GeneralsXZH.exe`, SHA-256 `d9995db66f3b01682de359e984effb4c406935d431d1aabe360cbd29cce82974`. Candidate paired cohort used `de2a91898ad15a57f91dacfdf4e775ae609aceb55d9657ea56599007cc0043da` (default rule 230, explicit synthetic rule 234). Final replays of the regression seed 10177 and independent seed 10219 reproduced all GX events byte-for-byte; final staged focused runs reconfirm 79/80 and 8/12 actual captures, 4 retained in powered detector scenarios. 44 Python QA tests and 225 checked references against 2,117 objects and 82 upgrades.
The exact final stage also passed all 239 historical 1.6.11 Hostile Dawn CRC comparisons (`logs/hijack234-final-recorded-crc`), with no malformed complete records.
