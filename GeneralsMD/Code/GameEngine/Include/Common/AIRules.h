// GeneralsX @feature Bluejanis 18/12/2026 Replays name the AI rules they were recorded with.
#pragma once

// The replay header starts with "GX=<rules>;". Replays without it follow the retail rules.
enum AIRules
{
	AI_RULES_RETAIL = 0,
	AI_RULES_TEAM_STRATEGY = 165,
	AI_RULES_WING_STRATEGY,
	AI_RULES_WING_SUPPORT,
	AI_RULES_WING_COORDINATION,
	AI_RULES_WING_TACTICS,
	AI_RULES_WING_FORMATION,
	AI_RULES_WING_ROUTES,
	AI_RULES_MASS_STRIKES,
	AI_RULES_HOME_WING,
	AI_RULES_GUN_MEMORY,
	AI_RULES_BOUND_UNITS,
	AI_RULES_SEEN_ROUTE,
	AI_RULES_SUPPLY_SITES,
	AI_RULES_SIEGE_FOCUS,
	AI_RULES_ARTILLERY_SIEGE,
	AI_RULES_AIR_FORCE_MIX,
	AI_RULES_UNIT_ABILITIES,
	AI_RULES_ALLY_ATTACKS,
	AI_RULES_HIT_AND_RUN,
	AI_RULES_FOREIGN_SITES,
	AI_RULES_HIJACK_DOZERS,
	AI_RULES_SAFE_ROUTES,
	AI_RULES_BATTLE_PLANS,
	AI_RULES_STEALTH_HUNT,
	AI_RULES_BATTLE_BUSES,
	AI_RULES_TECHNICAL_RAIDS,
	AI_RULES_SALVAGE_CRATES,
	AI_RULES_FIELD_FIXES,
	AI_RULES_RAPTOR_STRIKES,
	AI_RULES_SMART_SORTIES,
	// GeneralsX @feature Codex 20/12/2026 Experimental AI-vs-AI side-route comparison only.
	AI_RULES_TEST_RAID_FLANKS,
	// Forward staging and parallel bus crews; flanking remains explicitly opt-in.
	AI_RULES_FORWARD_STAGING,
	AI_RULES_TEST_FORWARD_FLANKS,
	// Shorter Buster release, crew assembly and conservative raid routing.
	AI_RULES_REFINED_STAGING,
	AI_RULES_TEST_SAFE_FLANKS,
	AI_RULES_BUSTER_RECOVERY,
	AI_RULES_TEST_RECOVERY_FLANKS,
	AI_RULES_BUSTER_RESERVE,
	AI_RULES_TEST_RESERVE_FLANKS,
	// The reserve did not improve populated-tunnel hit rate in the first
	// trial. Keep it and the flank route opt-in until better evidence.
	AI_RULES_FAST_RAID_CREWS,
	AI_RULES_TEST_TRAVERSABLE_FLANKS,
	// Alternative economic targets and safe reconnaissance approaches.
	AI_RULES_RAID_RECON,
	AI_RULES_TEST_RECON_FLANKS,
	// Default safe flank and post-dismount blast clearance; direct approach comparison.
	AI_RULES_RAID_WITHDRAWAL,
	AI_RULES_TEST_DIRECT_RECON,
	// Coordinated dismount and reserved evacuation (next preview).
	AI_RULES_RAID_HANDOFF,
	// Smaller hijack crew and clearing stalled boarding positions.
	AI_RULES_RAID_MUSTER,
	// Preserve the verified demolition/rocket behavior; keep hijack aborts under raid control.
	AI_RULES_HIJACK_RETREAT,
	// Opening payload and compact-map reconnaissance experiments.
	AI_RULES_RAID_ACCELERATION,
	// Compare a stealth infantry opening against the Technical-based opening.
	AI_RULES_WALK_HIJACK,
	// Prevent isolated, empty light transports from driving into known defenses.
	AI_RULES_FIELD_RAID_SAFETY,
	// Prioritize the first foot Hijacker and track its own actual movement.
	AI_RULES_WALK_HIJACK_PRIORITY,
	// Transport-only comparison with the same field vehicle safety.
	AI_RULES_TEST_TRANSPORT_SAFETY,
	// Prefer walking for closer starts, retain a full supported raid on
	// longer routes, and preserve exact compact raid / defense retreat orders.
	AI_RULES_RAID_PROFILE,
	// Keep the successful walking and full-crew policies; reject
	// acceleration experiments that reduced actual objective completion.
	AI_RULES_VALIDATED_RAID_PROFILE,
	// Reserve Hijackers for worthwhile mobile vehicles; compare expansion ambushes and local recovery.
	AI_RULES_HIJACK_TARGET_VALUE,
	AI_RULES_HIJACK_EXPANSION,
	// Staged dismount and post-delivery economic harassment.
	AI_RULES_SPLIT_DEMO_RAID,
	// Restrict ambushes to the intended base; wait for actual blast clearance.
	AI_RULES_RAID_CLEARANCE,
	// Suppress independently acquired targets during a coordinated dismount.
	AI_RULES_DEMO_HOLD_FIRE,
	// Recover stalled foot scouts outside their own base and bound ambush deadlines.
	AI_RULES_HIJACK_REPOSITION,
	// GeneralsX @feature ClaudeCode 21/12/2026 From Janis's Defcon 6 game: capture enemy-held tech instead of
	// shooting it, replace a lost builder before other spending, take uncontested supplies when dry, and
	// keep hackers spread out behind the base.
	AI_RULES_CAPTURE_BUILDER_HACKERS,
	// Keep continuing Technicals out of the active blast area of either delivery.
	AI_RULES_DEMO_BLAST_ROUTE,
	// Only protect the current group after its transport has cleared.
	AI_RULES_DEMO_BLAST_ROUTE_RELEASE,
	// Briefly search from a visible Dozer's last observed position and movement.
	AI_RULES_HIJACK_TRACK,
	// Shorten waits after actually reaching a vacant expansion.
	AI_RULES_HIJACK_SCOUT_WAIT,
	// Continue along the last observed builder heading, with bounded search.
	AI_RULES_HIJACK_DIRECTIONAL_SEARCH,
	// Adjust approach tiles and validate an alternate route into contact.
	AI_RULES_HIJACK_ALT_APPROACH,
	// Use the actual detector range, safe intermediate terrain waypoints and bounded capture risk.
	AI_RULES_HIJACK_DETECTOR_ROUTE,
	// Prioritize recently progressing construction and scout fresh ground.
	AI_RULES_HIJACK_FRESH_RECON,
	// GeneralsX @feature ClaudeCode 22/12/2026 From Janis's Defcon 6 game: a rich AI adds builders and production
	// buildings instead of banking its bonus money behind one busy builder.
	AI_RULES_RICH_PRODUCTION,
	// GeneralsX @feature ClaudeCode 22/12/2026 Codex's Hijacker cohort: a stolen Dozer stood where it was taken and
	// 7 of 16 died again. It now drives home at once, round the known guns.
	AI_RULES_HIJACK_KEEP_DOZER,
	// GeneralsX @feature ClaudeCode 22/12/2026 Janis: spare power before it runs short, a third builder when builders and
	// factories are all busy and money is left, and renewable income in place before the supplies run out.
	AI_RULES_STEADY_ECONOMY,
	// GeneralsX @feature ClaudeCode 22/12/2026 Janis: a stolen Dozer lays out a power plant at home at once (and with plenty
	// of money a Command Center), for our workers to finish whether it gets home or not.
	AI_RULES_STOLEN_DOZER_SITES,
	// GeneralsX @feature ClaudeCode 22/12/2026 Janis: keep an army while saving for income, save only with a free builder,
	// also for power plants, and use Control Rods and Overcharge. A sold Command Center comes back once a general's
	// power that is fired from it has been bought.
	AI_RULES_INCOME_WITH_ARMY,
	// GeneralsX @feature ClaudeCode 22/12/2026 Codex: walking Hijackers died near USA bases to Sentry Drones they cannot
	// see. A Hijacker that finds itself revealed near an enemy base backs off to where it was last hidden and keeps
	// clear of that spot for a while.
	AI_RULES_HIJACK_REVEALED_RETREAT,
	// GeneralsX @feature ClaudeCode 22/12/2026 Long games without cheats: EA's "Sell off" skirmish script sold the whole
	// base of an AI that dipped below $2000 before its first supply building, which the refused "cover bug" money had
	// always prevented. An AI without cheats keeps its base while it can still build.
	AI_RULES_NO_CHEATS_KEEP_BASE,
	// GeneralsX @feature ClaudeCode 22/12/2026 Codex: Technical raids into GLA bases on Tournament Island never got their
	// crew out. A car shot at by an unseen Stinger Site escaped, then set out again past the same site at a fifth of its
	// health. A raid now keeps clear of where a car was hit, and a badly damaged car lets its crew out at home.
	AI_RULES_RAID_HIT_MEMORY,
	// GeneralsX @feature ClaudeCode 22/12/2026 Long games: a Rush GLA lost its Barracks and Arms Dealer, its build list
	// had no rebuilds left, and it banked $126k with 18 workers for 22 minutes. With money and a builder, a lost
	// Barracks or War Factory is laid out again.
	AI_RULES_REBUILD_PRODUCTION,
	// GeneralsX @feature ClaudeCode 22/12/2026 Janis's Hostile Dawn game: both pocket Air Forces (Raptor wing, no ground
	// production) filled six airfields and then banked $95k and $111k while Quad Cannons kept the Raptors away. With
	// $20k to spare the pocket also builds a War Factory and trains ground units, and from $40k a second superweapon.
	AI_RULES_AIR_WING_SURPLUS,
	// GeneralsX @feature ClaudeCode 22/12/2026 Janis's Defcon game: Red Guards walking to an Oil Refinery held their
	// capture order for up to two minutes, ignoring their team's attack orders, and died to Janis's units without
	// shooting back. A soldier shot at by an enemy in the last two seconds now follows its team again while it is
	// still walking to the building, or once it is below half health.
	AI_RULES_CAPTURE_YIELDS_UNDER_FIRE,
	// GeneralsX @feature ClaudeCode 22/12/2026 Sentry Drones were about a fifth of all USA vehicle losses in long Defcon
	// games: cheap and listed as an infantry counter, but weak. Their real use is seeing stealth units, which is what
	// stopped walking Hijackers. USA keeps at most two, and only while a GLA player is an enemy; a team slot that asks
	// for another trains a Humvee instead.
	AI_RULES_SENTRY_DRONE_DETECTORS,
	// GeneralsX @feature ClaudeCode 22/12/2026 Janis's Hostile Dawn game: China sent a Red Guard 1800 away to the derrick
	// beside Janis's base while nearer ones were free, then three more after it. The nearest-tech search for the base's
	// capturer now skips buildings closer to an enemy start than to ours.
	AI_RULES_CAPTURE_OWN_SIDE,
	// GeneralsX @feature ClaudeCode 22/12/2026 Janis's Hostile Dawn game, Air Force wings:
	// - A Sneak Attack tunnel opened in the enemy Air Force's base with Quad Cannons beside the exit; it only evacuated
	//   for 207 s and then lost ~25 Raptors anyway. With at least six armed jets, and two for every gun near the exit,
	//   the whole wing now strikes the guns and the exit at once.
	// - Volleys were two or three pairs on mobile guns only. Stationary Gattling Cannons and Stinger Sites are volley
	//   targets now (two pairs each), and a gun beside another one is safe to strike when that one is struck too.
	// - A jet parked below 70% health waits for the airfield's repair before its next sortie.
	AI_RULES_MASSED_WING,
	// GeneralsX @feature ClaudeCode 22/12/2026 Janis's Hostile Dawn game: China's Nuke Silo and GLA's Scud Storm stood
	// at the build list's spot toward the front and were destroyed. A superweapon's spot moves behind the base, away
	// from the enemy starts, when a legal spot exists 120–360 behind the base center.
	AI_RULES_SHELTERED_SUPERWEAPONS,
	// GeneralsX @feature ClaudeCode 22/12/2026 Janis's Hostile Dawn game: nobody took the money crates in the middle,
	// nor the supply crates that missed a USA drop zone, while China and GLA were short of money. An idle ground unit
	// within 1500 fetches a crate (one each) when no enemy ground strength is known within 450 of it.
	AI_RULES_FETCH_CRATES,
	// GeneralsX @feature ClaudeCode 22/12/2026 Janis's Hostile Dawn game: a teammate put a beacon on an enemy tech gun he
	// wanted gone, and the Air Force ally ignored it. An ally's beacon marks the nearest known enemy building or vehicle
	// within 160 as the Raptor wing's next target (four jets for a building, two for a vehicle).
	AI_RULES_ALLY_BEACONS,
	// GeneralsX @feature ClaudeCode 23/12/2026 Janis's Defcon game:
	// - The Air Force put its Strategy Center at the front of its base: it gets a spot behind the base like a superweapon.
	// - Humvees full of rocket soldiers died with them inside: a vehicle below 30% health unloads its passengers.
	// - It lost 54 Microwave Tanks and 20 Stealth Fighters from stock teams: two Microwave Tanks and four Stealth Fighters
	//   at most (the Raptor wing's own Stealth Fighters stay within that).
	AI_RULES_DEFCON_NOTES,
	// GeneralsX @feature ClaudeCode 23/12/2026 Janis: China lost Gattlings to a building full of his rocket soldiers and
	// nobody cleared it. Units whose weapons kill a garrison (building clearers, vehicle flame, Microwave) go for a
	// garrison near our army, two per building; a vehicle that can't clear it and is hit from inside backs off; with
	// none at hand and $2k+ the AI trains the cheapest one it can.
	AI_RULES_GARRISON_HANDLING,
	// GeneralsX @feature ClaudeCode 23/12/2026 Janis: the Rush AI should settle into a solid game later. From minute 8
	// (minute 4 once the rush has stalled) it builds its Command Center again with $1.5k to spare, not only for a
	// general's power; China Mavericks build an Internet Center from minute 10 with $4k.
	AI_RULES_RUSH_SETTLES,
	// GeneralsX @feature ClaudeCode 23/12/2026 Janis: more units clear buildings than the first garrison rule knew.
	// A clearer is now any unit carrying a weapon that kills the people inside, read from the weapon data rather than
	// guessed from names: flash-bangs once Rangers have them, Microwave, toxin Rebels and Tractors, flame, neutron
	// shells. A clearing weapon that is not the main one is switched to first. Artillery that outranges a garrison
	// (Tomahawk, Inferno Cannon, Scud Launcher, Rocket Buggy) goes for the building too.
	AI_RULES_GARRISON_WEAPON_DATA,
	// GeneralsX @feature ClaudeCode 23/12/2026 Janis: China had room behind its base and $20k but its new HQ waited
	// 11 minutes for a safe build site. A Rush AI with $3k to spare after the HQ rebuilds it from minute 6, and a
	// lost Command Center whose old site is held by the enemy is placed behind the base instead.
	AI_RULES_HQ_BEHIND_BASE,
	// GeneralsX @feature ClaudeCode 23/12/2026 Janis: China's army of 26 units sat idle in its base. Healthy idle units
	// at home join the nearest fight of ours or an ally that help can still win (a raid on the base first, being
	// closest); a single unit only joins one near home. Otherwise they wait at the front of the base, behind its
	// defences on the side of the nearest enemy, ready for the next wave or defence.
	AI_RULES_ARMY_NEVER_IDLE,
	// GeneralsX @feature ClaudeCode 23/12/2026 Janis: whatever is at home defends it. Every idle unit within reach of
	// the base goes for a raid there, damaged ones too, with no cap of four and no "can we still win" check; units
	// waiting at the front of the base get there fighting.
	AI_RULES_HOME_DEFENDS_ALL,
	// GeneralsX @feature ClaudeCode 23/12/2026 Janis: attack timing weighed against the enemy's whole army. The AI
	// remembers the enemy units it has seen; a wave goes early when our side has 1.3x the target's defences plus the
	// owner's remembered army (and others near the target), and a wave on the clock with less than 0.6x waits,
	// twice at most.
	AI_RULES_WEIGH_WHOLE_ARMY,
	// GeneralsX @feature ClaudeCode 23/12/2026 Janis: counters for the army the enemy has, in money rather than unit
	// counts and from the remembered army rather than only what is in sight now: anti-tank for tanks, anti-infantry
	// for infantry, anti-air for aircraft, both for the trained units and the teams chosen.
	AI_RULES_COUNTER_ARMY,
	// GeneralsX @feature ClaudeCode 23/12/2026 Janis: later attacks need artillery against the fixed defences. From
	// minute 10 the AI keeps one long-range artillery unit for every two known enemy defences (two to six), and its
	// artillery goes with the wave instead of staying home as reserve.
	AI_RULES_LATE_ARTILLERY,
	// GeneralsX @feature ClaudeCode 23/12/2026 Janis: buildings can be cleared from the air too. A Stealth Fighter with
	// Bunker Busters takes a garrison that shoots our army (one jet per building, not into more than one anti-air
	// gun), and the AI researches the Bunker Busters for it; a Chinook picks up three to five idle infantry near it
	// and combat-drops them into such a building where no anti-air guards it.
	AI_RULES_BUSTERS_AND_DROPS,
	// GeneralsX @bugfix ClaudeCode 23/12/2026 Janis: on Free Fire Zone the AI without cheats had no base all game. A
	// skirmish AI swaps its starting Command Center for the one in its build list at frame 0, and an ally's spy drone
	// stood on the spot; without cheats a blocked site was refused, so it never got one. Only buildings a dozer or
	// worker puts down are refused now; the starting base and script-built buildings go up as for everyone.
	AI_RULES_NO_CHEATS_START_BASE,
	// GeneralsX @feature ClaudeCode 23/12/2026 Janis: the Nuke general's tanks blow up when they die (until Isotope
	// Stability), which kills supply trucks and GLA workers next to them. Its tanks fight the dearest enemy group near
	// them (a Rush AI's from the start, a Maverick's once losing) apart from each other, and one about to die drives
	// into that group. A Rush AI playing Nuke rushes with Battlemasters only: no barracks, a second Supply Center and
	// War Factory, and waves split over two enemy supply spots.
	AI_RULES_NUCLEAR_TANK_BLAST,
	// GeneralsX @feature ClaudeCode 23/12/2026 Janis: China mines single buildings, and the mines stay hidden until one
	// goes off. A mine going off under an AI's units or its allies', or under their fire, tells it which building is
	// mined, as the blast tells a player. Its infantry and light vehicles keep out of that ring and fight from outside
	// it, and other buildings of a player who mines are kept clear of too, until a unit with a splash weapon has fired
	// at the near side of the ring. China AIs buy mines for their exposed buildings.
	AI_RULES_MINE_MEMORY,
	// GeneralsX @feature ClaudeCode 23/12/2026 Janis: the AI kept only GLA's empty Technicals out of the known defences
	// when they had no company. Any side's light vehicle on its own now does so: a Humvee, Combat Bike, buggy or Quad
	// Cannon.
	AI_RULES_LONE_UNIT_SAFETY,
	// GeneralsX @feature ClaudeCode 23/12/2026 Janis: air raids on the economy in the opening. The Infantry general's Helix
	// (eight seats, all firing from its bunker) takes Minigunners along with its Tank Hunters, for workers and rebels. A
	// Rush AI playing the Air Force general trains a second Chinook, whose riders fire out of it, and sends it with
	// Missile Defenders after supply trucks and workers, away from anti-air. Neither against China.
	AI_RULES_GUNSHIP_RUSH,
	// GeneralsX @feature ClaudeCode 23/12/2026 Janis: USA's supply Chinooks land at the supply pile, which lies away from
	// the base. A China Rush AI against USA keeps two Gattling tanks behind the pile its nearest Supply Center draws
	// from and shoots the Chinooks as they land; the Nuke tank rush trains them besides its Battlemasters.
	AI_RULES_SUPPLY_AMBUSH,
	// GeneralsX @bugfix ClaudeCode 23/12/2026 Janis: the Helix or Combat Chinook opening was chosen anew every second
	// from the current enemy's known faction. Turning on an enemy not yet seen, the Rush AI stopped training the Helix
	// with its Airfield already built (3 of 6 test games). The opening now stays once chosen.
	AI_RULES_STEADY_AIR_RAID,
	// GeneralsX @feature ClaudeCode 23/12/2026 Janis: a Helix cannot outfly jets. It kills them on the ground, or the
	// Airfield before it has any: parked jets first, then a jetless Airfield, then supply trucks and workers.
	AI_RULES_HELIX_GROUNDS_JETS,
	// GeneralsX @feature ClaudeCode 23/12/2026 Janis: one Gattling at each USA supply pile, not two at the nearest.
	AI_RULES_AMBUSH_EACH_SUPPLY,
	// GeneralsX @feature ClaudeCode 23/12/2026 Janis: dozers and workers clear mines; players do it rarely, where the
	// mines keep killing their units. A GLA worker may come out of the tunnel nearest the mines.
	AI_RULES_MINE_CLEARING,
	// GeneralsX @feature ClaudeCode 23/12/2026 Janis: a GLA Rush AI digs a tunnel hidden on the flank of the enemy base,
	// loads its army into the network at home meanwhile and attacks out of the tunnel when it opens.
	AI_RULES_HIDDEN_TUNNEL,
	// GeneralsX @feature ClaudeCode 23/12/2026 Janis: GLA attack waves ride the tunnel network. Where the enemy base is
	// far, the AI digs a forward tunnel short of it; wave units near a home tunnel go in there and come out forward.
	AI_RULES_TUNNEL_WAVES,
	AI_RULES_CURRENT = AI_RULES_TUNNEL_WAVES
};
