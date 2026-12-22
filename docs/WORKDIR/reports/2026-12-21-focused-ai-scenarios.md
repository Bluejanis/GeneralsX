# Focused AI scenarios — Zero Hour 1.6.12 (21 December 2026)

## Candidate and scope

- Windows x64 RelWithDebInfo; locally staged executable: `build/preview-1.6.12/GeneralsXZH.exe`.
- SHA-256: `db384837116c61cefd32b4a953bb40eb762b94d63de7c2df0c98f577fa430693`.
- Rules 204 default; rules 205 explicitly opt in to experimental lateral flanks. Rules 202/203 third-Raptor reserve remains experimental and is not inherited by 204/205. No base Generals backport, no GitHub release, no overwrite of the installed game preview.
- New `scripts/qa/run_ai_focused.py` harness controls a headless 1v1 synthetic replay; actual game objects, weapon damage, containment, and AI bus behavior. It is not a normal match, and cannot verify recorded replay CRC. Full match comparisons remain separate.

## Bunker Buster timing

The first hit from the Stealth Fighter's missile is **not** the ejection event. The penetrating missile ejects the tank crew later (often around two seconds after initial damage). Two early Raptor salvos can destroy the entrance before that event, even though their hits look well timed relative to the initial Stealth Fighter damage.

The initial 90-case simultaneous-delay experiments used 5 delays, 3 requested approach distances, 2 cargo mixes, 3 formation phases. The generic offset helper capped the actual distance, so these were timing screens, not independent distance coverage. The corrected wide-distance fixture uses an exact radial position bounded by map extents and records the actual bomber distance.

| Experiment | Order spacing | Populated cases with cargo damage | Every ejected unit damaged |
| --- | --- | ---: | ---: |
| Simultaneous initial screening | 0.5 / 0.5 sec | 0/18 | 0/18 |
| Simultaneous initial screening | 1.0 / 1.0 sec | 12/18 | 12/18 |
| Simultaneous initial screening | 1.3 / 1.3 sec | 12/18 | 12/18 |
| Simultaneous initial screening | 1.6 / 1.6 sec | 18/18 | 16/18 |
| Simultaneous initial screening | 2.0 / 2.0 sec | 18/18 | 15/18 |
| Corrected wide split sweep | 1.0 / 2.0 sec | 14/18 | 12/18 |
| Corrected wide split sweep | 1.3 / 2.0 sec | 16/18 | 16/18 |
| Corrected wide split sweep | 1.3 / 2.4 sec | 16/18 | 16/18 |
| Corrected wide split sweep | 1.6 / 2.4 sec | 18/18 | 18/18 |
| Corrected wide split sweep | 1.6 / 2.8 sec | 18/18 | 16/18 |
| Wide confirmation with 650 minimum rally | 1.3 / 2.4 sec | 90/90 | 64/90 |
| Adaptive first delay, closer cases | 1.6 / 2.4 sec | 30/36 | 30/36 |
| Adaptive first delay, farther cases | 1.3 / 2.4 sec | 54/54 | 54/54 |
| **Final preferred-stage confirmation (850–1,400 requested)** | **1.3 / 2.4 sec** | **90/90** | **90/90** |

In the final confirmation, all **420/420** ejected units received positive Raptor damage. Actual bomber-to-target distance at lead release ranged 749–1,335 game units. Five distances × six formation phases × three mixes (four to six occupants) produced 90 populated trials. The first Raptor's mean damage delay relative to the first Stealth Fighter damage was **1.36 s**, and the second **1.89 s**. Earliest Raptor damage across both escorts averaged 1.31 s (0.70–1.90 s); the first hit on expelled cargo averaged **0.06 s after ejection**. That latter timing matters more than a nominal 2 s from the first hit.

Changes:
- Three aircraft stage in the same friendly area, with production eligibility requiring similar target distance and separation. Prefer safe friendly staging sites at least 850 units out, minimum 700 actual distance at release. If needed, accept a safe 650–850 fallback (minimum 400 actual distance); the wider confirmation at fallback distances observed worse all-cargo coverage. Cancel instead of launching from a closer point.
- Send escort 1 exactly 39 simulation frames after the lead; escort 2 72 frames after the lead. Retain the second escort's reservation until it is released. Existing visible-survivor recovery still applies, and the third-escort reserve is disabled. Do not promote the adaptive 1.6 s first delay: it increased full hits in the close group but lost six complete ejections.
- These tests bypass strategic target selection and isolate the timing mechanics. Actual match geometry, anti-air fire, moving cargo, damaged entrances, and staging availability may lower the rate. 90/90 controlled successes are not a guaranteed 100% match rate. The 650 fallback is intentionally kept to avoid refusing every close strike.

Evidence: `logs/focused-buster-90/`, `logs/focused-buster-split-wide/`, `logs/focused-buster-confirm-wide/`, `logs/focused-buster-adaptive-wide/`, `logs/focused-buster-preferred-final/`.

## Battle Bus

Dedicated fixture uses actual `DAMAGE_KILLPILOT` damage, not a manually re-owned bus. The engine neutralizes it and ejects passengers; the regular `manEmptyVehicles` routine sends a soldier to reclaim it. The pilot-kill is injected at a controlled time, so Jarmen Kell aiming/weapon selection is not itself tested.

| Phase | Result |
| --- | --- |
| Initial boarding, 8 nearby rocket soldiers | 4 aboard within 4.27 s; 8 aboard within 6.27 s |
| First mobile fight | 8 aboard, Humvees selected as valid targets |
| Snipe at frame 1590 | Neutral/unmanned, 0 aboard |
| Reclaim at frame 1667 | 2.57 s after snipe |
| Reload surviving passengers | 4 aboard within 3.70 s after reclaim, all 7 passengers reboarded (one soldier became driver) |
| Second mobile fight | Bus resumed combat with 7 aboard, ordered approach to an enemy Humvee |

68 positive rocket-soldier damage events in the complete focused match (including potential foot fire). Bus orders prefer mobile combat targets, use local friendly power, reserve seats, wait for nearby safe boarding, allow nearby survivors to remount even after fighting when supported, and no longer always wait for the eighth passenger in the field. Additional barracks/crew production was already implemented, now connected with batch recruitment support. More diverse situations (multiple simultaneous buses and live Jarmen sniper aiming, distracted/distant passengers) remain future tests.

Evidence: `logs/focused-bus-preferred-final/`. Pilot-kill status is explicitly logged in `GX_QA_SNIPED`.

## Early Technical raid and Tournament Island

- Recruitment begins from 20 s rather than 45 s, parallel vehicle / infantry production. Batch the needed infantry in a single tracked work order with exact infantry names, instead of potentially matching a Terrorist combat bike. Queue before ordinary production and reserve funding from multiple speculative early static defenses when not threatened. Keep one defense and permit more if cash or threat justifies them.
- Smaller rapid first payload (three terrorists for supply/power targets, four rocket infantry for truck harassment); full hijack crew preserved. Avoid splitting/reassigning boarding teams. New raid preparation ends at 3 minutes instead of trying a late start at 5–6; later unit tactics remain separate.
- Ground path preflight checks real terrain path nodes via engine ground-path search, actual vehicle path monitored after issuing the order. Candidate threat/range hard rejects known defenses; choose reachable nearby target approach if the ideal point is blocked by cliffs/water/building footprints; do not dismount far away from a known target. Stop repeated nearly-identical move orders. Emergency exit searches real traversable routes out of an already exposed defense radius and avoids entering a new known circle.
- Intermediate batch-only test launched at 2:59 in one fixture, but no usable raid in others. Budget and smaller first payload queued the Technical ~1:10 in the USA fixture; the reachable approach fix enabled the following launch times.

| Opposite start (same seed per pair, 5 min) | Rule 204 direct | Rule 205 experimental flank |
| --- | --- | --- |
| Stealth GLA vs Air Force | Dispatch 2:15.13; survived to 5:00 after taking 90 damage from newly built Patriot | Dispatch 2:15.13; survived without positive damage |
| Stealth GLA vs China | Dispatch 2:20.13; Gattling Cannon destroyed it at 4:13.97 | Dispatch 2:20.13; Gattling Cannon destroyed it at 4:14.70 |

No passenger drops in these final four opposite-start cases. In the prior four adjacent-start tests the USA seed chose a normal opening, and the China seed recruited/boarded without a launch. This is **not** a demonstrated successful flanking tactic yet; keep 205 opt-in. Earlier direct USA raid was destroyed by the Patriot at 2:36.53; the emergency escape correction enabled survival on identical opening. Earlier direct China route died at 2:53.73; final direct survived longer, but still died. Newly built or hidden defenses cannot be avoided with certainty without scouting them first; next steps are better upfront route reconnaissance, launch/boarding under pressure, a broader seed sweep, and measuring arrival/drop/harassment success rather than mere dispatch.

Evidence: `logs/raid-fast-204-205/`, `logs/raid-batch-204-205/`, `logs/raid-budget-204-205/`, `logs/raid-reachable-204-205/`, `logs/raid-emergency-204-205/`.

## Regression and lower-token workflow

- 27 Python unit tests pass; 201 AI name references validated against 2,117 object and 82 upgrade definitions.
- The exact locally staged executable replayed the original 1.6.11 Hostile Dawn game starting at 22:39 with 239 matching CRC records, in 56.8 wall seconds (recorded replay, not synthetic). Evidence: `logs/focused-preferred-final-crc/`. The raid-emergency comparison used the immediately preceding raid implementation; subsequent C++ changes affect only air staging or the explicit QA scenarios.
- New trace events: `GX_RAID_RECRUIT`, `GX_RAID_PATH_CHECK`, `GX_RAID_ADJUST`, `GX_RAID_EMERGENCY_EXIT`, `GX_BUS_TARGET`, scenario case/phase and pilot-kill markers. Compact report includes launch time, route acceptance and length, and bus mobile engagement. Focused runner writes raw data, case-level results and short summaries. Test with `python -m unittest discover -s scripts/qa -p "test_*.py"`; use the compact reports rather than reading entire traces.
- Build/test workflow and commands are documented in `docs/WORKDIR/support/AI_PLAYTEST_WORKFLOW.md`.

## Obsidian PM handoff (German)

The task notes live in Janis's Obsidian vault (obsidian-pm), which was not writable in this session. The following were ready to append; they were transferred to the vault on 21/12/2026.

### generalsx-ki-taktiken-janis.md

- [x] 1.6.12: Bunker Buster mit gemeinsamem Aufmarsch; 1.3 s / 2.4 s versetzte Raptor-Befehle. Bei bevorzugter Aufmarschdistanz 850–1400: 90/90 Tunnelgruppen und 420/420 ausgestiegene Einheiten mit positivem Raptor-Schaden; tatsächliche mittlere Trefferabstände 1.36 s / 1.89 s zur Stealth Fighter Erstwirkung. Nahbereich bleibt weniger zuverlässig.
- [x] Battle Bus: Pilot-Kill im Test, erneute Bemannung nach 2.57 s, 7 verbliebene Raketensoldaten wieder eingestiegen, erneut gegen mobile Einheiten eingesetzt.
- [x] Technical-Rush: parallele und gebündelte Ausbildung, früheres Budget und kleine erste Truppe, befahrbare Routen und Notausweichweg. Erste Abfahrt in Tournament Island bei 2:15 beziehungsweise 2:20 statt etwa 5 min.
- [ ] Technical-Rush: Ankunft/Absetzen und Erfolg weiter verbessern; China-Gattling zerstört den Transport weiterhin. Seitenroute 205 bleibt experimentell. Aufklärung vor der Route und mehr Seeds testen.
- [ ] Buster: Trefferquote in vollständigen KI-Partien und verschiedenen Verteidigungslagen absichern; 650er Nahbereich weiter verbessern.
- [x] Automatisierte Szenarien, kompakte Berichte und zusätzliche Diagnoseereignisse unter scripts/qa.

### generalsx-multiplayer-tests.md

- [x] Aktueller Windows-Preview-Build 1.6.12 mit Regeln 204 lokal unter `build/preview-1.6.12/GeneralsXZH.exe` bereitgestellt.
- [ ] Noch nicht veröffentlicht oder installiert; Janis kann den lokalen Build testen. Neue Online-Partien und taktische Tests bleiben offen.
