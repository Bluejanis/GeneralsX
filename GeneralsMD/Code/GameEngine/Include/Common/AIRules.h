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
	AI_RULES_CURRENT = AI_RULES_INCOME_WITH_ARMY
};
