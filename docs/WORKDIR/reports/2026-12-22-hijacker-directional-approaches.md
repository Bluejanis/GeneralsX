# Directional Hijacker scouting and alternate Dozer approach (rules 231–232)

## Scope and candidates

Janis requested more scouting along the last observed Dozer heading, alternative traversable approaches, and 24 normal test matches. Preserve rule 230c, the previous Zero Hour worktree, and no base Generals changes. Rule 231 adds a bounded forward search following the last two visible observations. Rule 232 also remembers a visible Dozer rejected at its initial approach point and tests alternative destinations. Neither uses the actual position or destination of a hidden vehicle for movement decisions.

- **231:** search for up to 24 simulation seconds after the last sighting, with successive forward points up to 600 world units, plus lateral points if needed. Each route uses existing known-detector exclusion and ground-path checks. Abort an expired or stalled search and return to normal scouting. Only a visible, legally capturable target can receive an enter order.
- **232:** for a visible Dozer whose direct approach path fails, try three rings of eight points, adjusted to actual infantry destination cells. Sort by path-length lower bound, evaluate up to eight full paths, require an onward reachable near-contact point, retain detector clearance, and preserve progress instead of reissuing the same walk. A genuine contact is still handled by normal enter/collision mechanics. Remember a visually observed builder even when no immediate alternative is reachable, so future search follows observed heading instead of forgetting it. No pathfinder engine changes or terrain/detector bypass.

## Dedicated 80-case matrix

| Policy | Stationary | Approaching | Crossing | Away | Construction | Total |
|---|---:|---:|---:|---:|---:|---:|
| 230 | 16/16 | 16/16 | 13/16 | 16/16 | 16/16 | 77/80 |
| 231 | 16/16 | 16/16 | 13/16 | 16/16 | 16/16 | 77/80 |
| 232 | 16/16 | 16/16 | 15/16 | 16/16 | 16/16 | 79/80 (98.75%) |

The two USA crossing cases previously rejected by route checks now succeed. Trial 2: visible but initial path rejected, directional search at 13.5 seconds (6 seconds after latest sighting), new enter at 20.5 seconds and actual capture at 25.07 seconds. Trial 22: directional search at 13.5 seconds, alternate approach at 21.5 seconds with checked route cost 188.8, actual capture at 34.67 seconds. Trial 7 still never had vision of the Dozer; tracking cannot reconstruct a target that was never sighted. All trials finished with expected actual motion and construction status. Across the 77 cases captured by both baseline and 232, mean capture time went from 22.17 to 21.50 seconds. Directional scouting generated 22 orders across the two 232 matrices, including orders at 19 and 20 seconds since last sighting. Direction-only rule 231 generated 13 orders and no increase in capture count. The longer search is useful in combination with remembering visible-but-blocked Dozers; neither a trace order nor a path check alone counts as a capture.

Evidence: `logs/hijack-final230-{usa,china}`, `logs/hijack-matrix-231-{usa,china}`, `logs/hijack-matrix-232-{usa,china}`. The isolated matrix is deliberately not a normal match: defending forces and economy are paused, the test setup uses real movement and construction, and the map session retains exploration history.

## Twenty-four paired normal matches

The initial six fixtures x four seeds normal cohort ran 24 times on rule 230. Only eight games selected the early walking Hijacker strategy: opposite starting positions exceed the existing distance cutoff (2200 world units), and seeds 31415928 / 27182818 select different raid types. For the actual walking-test cohort, use the four compact fixtures (Desert against China/USA, Island adjacent against China/USA) and six seeds that select the walking opening for both opponent factions: previous seeds 76543220, 10035, and first four ascending seeds after 10035 satisfying the deterministic opening selection for both opponent factions (10055, 10089, 10173, 10177). This selection depends only on the raid-choice function, not capture results. Reuse eight matching baseline runs and add sixteen baseline runs; all 24 actually train and assign the walking opening Hijacker. Each game runs 9000 logic frames (five minutes). Pair by fixture SHA-256, seed and requested replay horizon. Capture success requires source-linked actual Dozer capture by the opening walking Hijacker, rather than any other theft in the match.

Baseline 230: **11/24** actual Dozer capture games, 6 opening scout losses, not a general win-rate estimate. Candidate 232a completed the exact same six-by-four cohort. Do not compare raw total captures in the initial broader 24 (which includes sixteen unrelated openings) to the focused twenty-four.

### Results and selection

| Metric | 230 baseline | 232a experiment |
|---|---:|---:|
| Walking opening games | 24 | 24 |
| Games with actual Dozer capture | 11/24 (45.8%) | 10/24 (41.7%) |
| Opening Hijacker losses | 6 | 6 |
| Enter orders | 27 | 26 |
| Directional search orders | 0 | 3 |
| Alternate approach orders | 0 | 5 |

One paired regression, no paired gains. The changed case is Island adjacent against Tank China, seed 10177. Rule 230 lost contact with the first Dozer but later captured a second one at frame 6509 (3:37). Rule 232a alternated the initial lead and farther search points, reacquired the first Dozer, then became stationary after a newly known Gattling Cannon blocked safe routes; the Hijacker was alive but no Dozer was captured. The alternative route solver is necessary for the two previously failed controlled crossing cases, but a safe-looking route can become unsafe after detecting previously unknown defenses. This cohort is conditional on the walking opening, not all GLA matches or a win-rate measurement.

Two follow-up variants were tested: 232b preserved safe forward walks and tried outward escape from known detector circles; 232c instead preserved the original short-range track before the longer search. Each retained 79/80 controlled captures but failed to recover the one regression in a targeted rerun; 232c also lost the scout. Neither was promoted or evaluated as a full new 24-game cohort. The selected experimental implementation is **232a** as tested in all 24 matches; the source default remains **230** to avoid promoting an unproven improvement. Rule 231/232 are available for explicit synthetic replay tests. The experimental playable build remains separate; the previous 230c local stage has not been overwritten. No base Generals changes or publication.

Remaining potential: dynamically evaluate whether a safe pursuit is still useful after newly revealed enemy detection, preserve a safe retreat path before deeper scouting, use fresh observed construction activity rather than overcommitting to an obsolete target, and test the next refinement on a separate set of seeds to avoid optimizing for this one regression. The one controlled never-sighted target requires better reconnaissance, not better capture positioning.

## Reproduction and diagnostics

`compare_hijack_suites.py` reads existing manifests (no game starts), pairs fixture hashes and seeds, verifies completion and requested horizon from saved replay footers or manifest, and optionally requires both scouts to have been deployed. Totals count games with captures separately from orders, actual capture count, losses, and directional / alternate approach orders. The old `last_frame` trace timestamp can differ by one frame despite the same replay horizon; do not mistake it for actual match length.

`GX_FOOT_HIJACK_DIRECTION` contains actor, builder, chosen point, age from last observation in logic frames, forward distance and lateral offset. `GX_FOOT_HIJACK_FLANK` reports an accepted alternate approach and now its checked cost. Focused and natural reports expose directional counts and maximum age/distance. The parser keeps older formats compatible. `logs/hijack24-baseline230`, `logs/hijack24-baseline230-extra`, `logs/hijack24-candidate232`. Candidate stage `build/preview-1.6.13-hijack232/GeneralsXZH.exe`, SHA-256 `097da7561371fe82be601e29c205d8ad974d0043ead389da9c2168da29aebb34` (case-insensitive). Local only; no release.

Validation: exact 232a experimental stage passed 239 matching recorded Hostile Dawn 1.6.11 CRC comparisons (`logs/hijack232-recorded-crc`); 41 Python QA tests and 223 game-data references. The unchanged 230c baseline stage had already passed the same historical replay.

Default-source rebuild: `build/preview-1.6.13-hijack230-default/GeneralsXZH.exe` (SHA-256 `776d4b12c0eff542f9a9ef131c30e12e573beb33f698413dda1cd145ef2feb13`). The targeted paired rerun reproduced the previous full-cohort GX traces exactly (658 GX records on 230, 936 on 232), confirming the rule selection and preservation of the experimental behavior.
The same final default-source executable passed the 239 recorded Hostile Dawn CRC comparisons (`logs/hijack230-default-recorded-crc`).
