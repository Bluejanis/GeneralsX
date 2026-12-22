"""Streaming, bounded AI combat report and object/time-window query.

Input is the opt-in GX_ trace emitted by Zero Hour. Raw traces remain the
source of truth; the compact report highlights anomalies and evidence IDs.
Run: python scripts/qa/ai_trace_report.py report match.log --focus capture
     python scripts/qa/ai_trace_report.py query match.log --object 123 --from-minute 12 --limit 30
"""
from __future__ import annotations

import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import re

FPS = 30
SCHEMA = 1
# Object ID fields, not frame/player/position/value fields.
OBJECT_FIELDS = {
    "GX_PROJECTILE": (3, 4, 5), "GX_PROJECTILE_END": (3, 4), "GX_CAPTURE_OVERRIDE": (3, 4), "GX_IMPACT": (3, 4), "GX_HIT": (3, 4, 5),
    "GX_DAMAGE": (3, 5), "GX_PDL": (3, 4), "GX_FLIGHT": (3, 4, 5),
    "GX_FIRE": (3, 4), "GX_DEATH": (3, 4), "GX_BUILT": (3,), "GX_SITE": (3,),
    "GX_CAPTURE": (4,), "GX_ABILITY_START": (3, 4), "GX_ABILITY_PREP": (3, 4),
    "GX_ABILITY_EFFECT": (3, 4), "GX_ABILITY_CANCEL": (3, 4),
    "GX_RECAPTURE": (3, 4), "GX_OIL_CAPTURE": (3,), "GX_PLAN": (4,),
    "GX_STRIKE_ORDER": (3,), "GX_BUSTER_IMPACT": (3, 4),
    "GX_BUSTER_FOLLOW": (3, 4), "GX_BUSTER_LEAD": (3, 4), "GX_BUSTER_STAGE": (3, 4, 5, 6), "GX_BUSTER_ABORT": (3,), "GX_BUSTER_RELEASED": (3,), "GX_AIR_RALLY": (3,), "GX_BUS_OCCUPANCY": (3,),
    "GX_BUSTER_CARGO": (3, 4), "GX_BUSTER_EJECTED": (3, 4, 5), "GX_BUSTER_RETARGET": (3, 4, 5, 6), "GX_BUSTER_NO_RECOVERY": (3, 4), "GX_BUSTER_RESERVE": (3, 4, 5), "GX_BUS_DETAIL": (3,), "GX_BUS_MUSTER": (3,), "GX_BUS_JOIN": (3, 4), "GX_RAID_SAFE_ABORT": (3,), "GX_RAID_ESCAPE": (3,),
    "GX_BUS_BOARD": (3, 5), "GX_BUS_READY": (3,), "GX_BUS_TARGET": (3, 4), "GX_EMERGENCY_TUNNEL": (3,),
    "GX_CHINOOK_SCREEN": (3, 4), "GX_STOCK": (3, 4), "GX_ORDER": (3,),
    "GX_ABILITY": (3, 4), "GX_ABORT": (3, 4, 5), "GX_PARTIAL": (3, 4),
    "GX_RAID_BOARD_ACTUAL": (3, 4), "GX_RAID_HANDOFF_PLAN": (3, 4), "GX_RAID_HANDOFF_STATE": (3, 4), "GX_RAID_HANDOFF_RELEASE": (3, 4), "GX_RAID_HOME": (3,),
    "GX_FOOT_AMBUSH_PLAN": (3,4), "GX_FOOT_AMBUSH_WAIT": (3,4), "GX_FOOT_HIJACK_BLOCKED": (3,), "GX_FOOT_HIJACK_REPOSITION": (3,), "GX_RAID_SPLIT_PLAN": (3,4), "GX_RAID_SPLIT_CONTINUE": (3,4), "GX_RAID_SPLIT_FALLBACK": (3,), "GX_RAID_BLAST_HOLD": (3,4), "GX_DEMO_HARASS": (3,4), "GX_DEMO_SALVAGE": (3,4), "GX_SALVAGE_ACTUAL": (3,4),
    "GX_FOOT_HIJACK_START": (3,), "GX_FOOT_HIJACK_WALK": (3,), "GX_FOOT_HIJACK_UNBLOCK": (3,), "GX_FOOT_HIJACK_STATE": (3,), "GX_RAID_BATCH_EXTEND": (3,), "GX_FOOT_HIJACK_ATTEMPT": (3, 4), "GX_HIJACK_ACTUAL": (3, 4), "GX_FOOT_HIJACK_EVAL": (3,4), "GX_FOOT_HIJACK_CANCEL": (3,4), "GX_FOOT_HIJACK_EXIT": (3,4), "GX_FOOT_HIJACK_FLANK": (3,4), "GX_FOOT_HIJACK_TRACK": (3,4), "GX_FOOT_HIJACK_DIRECTION": (3,4), "GX_FOOT_HIJACK_DETECTOR": (3,4), "GX_FOOT_HIJACK_DETOUR": (3,4), "GX_FOOT_HIJACK_RISK": (3,4), "GX_FOOT_HIJACK_FRESH_SITE": (3,4), "GX_FOOT_HIJACK_SITE": (3,4), "GX_HIJACK_ENTER_RESULT": (3,4), "GX_TECH_DEFENSE_AVOID": (3,),
    "GX_RAID_GO": (3,), "GX_RAID_DROP": (3,), "GX_RAID_FLANK": (3,),
    "GX_RAID_MUSTER": (3,), "GX_RAID_MUSTER_RELOCATE": (3,), "GX_RAID_ABORT_RESERVED": (3,), "GX_RAID_ABORT_HOME": (3,), "GX_RAID_CARGO": (3, 4, 5), "GX_RAID_WITHDRAW": (3,), "GX_RAID_NO_SITE": (3,), "GX_RAID_STATE": (3,), "GX_RAID_SITE": (3, 4), "GX_RAID_FLANK_CHECK": (3,), "GX_RAID_PATH_CHECK": (3,), "GX_RAID_ADJUST": (3,), "GX_RAID_EMERGENCY_EXIT": (3,), "GX_RAID_STRIKE": (3, 5), "GX_RAID_REBOARD": (3, 5), "GX_RAID_LOAD": (3, 5),
}

FOCUS = {
    "overview": (),
    "capture": ("GX_ABILITY_START", "GX_ABILITY_EFFECT", "GX_ABILITY_CANCEL", "GX_CAPTURE_OVERRIDE", "GX_CAPTURE", "GX_RECAPTURE"),
    "air": ("GX_PROJECTILE", "GX_IMPACT", "GX_HIT", "GX_PDL", "GX_FLIGHT", "GX_AIR_STATE",
            "GX_BUSTER_STAGE", "GX_BUSTER_LEAD", "GX_BUSTER_ABORT", "GX_BUSTER_RELEASED", "GX_AIR_RALLY", "GX_BUSTER_IMPACT", "GX_BUSTER_FOLLOW", "GX_BUSTER_CARGO", "GX_BUSTER_EJECTED", "GX_BUSTER_RETARGET", "GX_BUSTER_NO_RECOVERY", "GX_BUSTER_RESERVE", "GX_EMERGENCY_TUNNEL", "GX_CHINOOK_SCREEN", "GX_ABORT"),
    "economy": ("GX_ECON", "GX_POWER", "GX_STOCK", "GX_STRIKE", "GX_STRIKE_ORDER"),
    "transport": ("GX_BUS_OCCUPANCY", "GX_BUS_BOARD", "GX_BUS_READY", "GX_BUS_RECRUIT", "GX_BUS_DETAIL", "GX_BUS_MUSTER", "GX_BUS_JOIN", "GX_BUS_TARGET", "GX_LATE_DEMO_RAID", "GX_RAID_SAFE_ABORT", "GX_RAID_ESCAPE",
                  "GX_RAID_BOARD_ACTUAL", "GX_RAID_HANDOFF_PLAN", "GX_RAID_HANDOFF_STATE", "GX_RAID_HANDOFF_RELEASE", "GX_RAID_HOME", "GX_RAID_GO", "GX_RAID_DROP", "GX_RAID_RECRUIT", "GX_RAID_STATE", "GX_RAID_SITE", "GX_RAID_CARGO", "GX_RAID_MUSTER", "GX_RAID_MUSTER_RELOCATE", "GX_RAID_ABORT_RESERVED", "GX_RAID_ABORT_HOME", "GX_RAID_WITHDRAW", "GX_RAID_NO_SITE", "GX_RAID_PATH_CHECK", "GX_RAID_ADJUST", "GX_RAID_EMERGENCY_EXIT", "GX_RAID_FLANK", "GX_RAID_FLANK_CHECK", "GX_RAID_STRIKE", "GX_RAID_REBOARD", "GX_RAID_LOAD"),
    "combat": ("GX_DAMAGE", "GX_HIT", "GX_DEATH", "GX_FORCE", "GX_PLAN", "GX_ORDER"),
}
FOCUS["buster"] = tuple(event for event in FOCUS["air"] if event.startswith("GX_BUSTER")) + ("GX_DAMAGE",)
FOCUS["bus"] = tuple(event for event in FOCUS["transport"] if event.startswith("GX_BUS"))
FOCUS["raid"] = tuple(event for event in FOCUS["transport"] if event.startswith("GX_RAID")) + ("GX_DAMAGE", "GX_DEATH", "GX_FOOT_HIJACK_RECRUIT", "GX_FOOT_HIJACK_START", "GX_FOOT_HIJACK_WALK", "GX_FOOT_HIJACK_UNBLOCK", "GX_FOOT_HIJACK_STATE", "GX_RAID_BATCH_EXTEND", "GX_FOOT_HIJACK_ATTEMPT", "GX_HIJACK_ACTUAL", "GX_FOOT_HIJACK_EVAL", "GX_FOOT_HIJACK_CANCEL", "GX_FOOT_HIJACK_EXIT", "GX_FOOT_HIJACK_FLANK", "GX_FOOT_HIJACK_TRACK", "GX_FOOT_HIJACK_DIRECTION", "GX_FOOT_HIJACK_DETECTOR", "GX_FOOT_HIJACK_DETOUR", "GX_FOOT_HIJACK_RISK", "GX_FOOT_HIJACK_FRESH_SITE", "GX_FOOT_HIJACK_SITE", "GX_HIJACK_ENTER_RESULT", "GX_TECH_DEFENSE_AVOID", "GX_FOOT_AMBUSH_PLAN", "GX_FOOT_AMBUSH_WAIT", "GX_FOOT_HIJACK_BLOCKED", "GX_FOOT_HIJACK_REPOSITION", "GX_RAID_SPLIT_PLAN", "GX_RAID_SPLIT_CONTINUE", "GX_RAID_SPLIT_FALLBACK", "GX_RAID_BLAST_HOLD", "GX_DEMO_HARASS", "GX_DEMO_SALVAGE", "GX_SALVAGE_ACTUAL")


def events(lines):
    """Yield frame, player, event, fields, source line, original text. Ignore legacy GX_SOURCE."""
    for number, line in enumerate(lines, 1):
        p = line.split()
        if len(p) < 3 or not p[0].startswith("GX_") or p[0] == "GX_SOURCE":
            continue
        try:
            frame, player = int(p[1]), int(p[2])
        except ValueError:
            continue
        yield frame, player, p[0], p, number, line.rstrip()


def stamp(frame):
    if frame is None:
        return "-"
    sec = frame // FPS
    return f"{sec // 60:02}:{sec % 60:02}"


def top(counter, limit):
    return [{"key": list(key) if isinstance(key, tuple) else key, "count": count}
            for key, count in counter.most_common(limit)]


def analyze(lines, limit=5, end_frame=None):
    """Bounded per-player results. Damage records aggregate online, not retained by event."""
    stats = defaultdict(Counter)
    counts = Counter()
    cancel = Counter()
    repeated = Counter()
    no_damage = Counter()
    intercepted = Counter()
    evidence = {}
    # Only currently unresolved projectile/escort IDs retained. Completed IDs are discarded.
    projectiles = {}
    pdl_targets = defaultdict(set)
    pending_ends = {}
    trace_schema = {}
    busters = {}
    buster_stages = {}
    buster_leads = {}
    buster_lead_ids = {}
    buster_weapon_hits = {}
    # Group by the explicit lead order; do not count hits on empty tunnels or
    # by unrelated aircraft. Track actual surviving occupants for five seconds.
    cargo_groups = {}
    cargo_escorts = defaultdict(set)
    ejected = defaultdict(list)
    follows = {}
    foot_hijackers = defaultdict(set)
    captured_foot_dozers = defaultdict(list)
    foot_initial_position = {}
    raid_boarded = defaultdict(dict)
    raid_load_orders = {}
    raid_home = defaultdict(set)
    raid_clear = defaultdict(set)
    raid_vehicles = defaultdict(set)
    raid_dropped = defaultdict(set)
    raid_crew = {}
    raid_targets = defaultdict(set)
    demo_harass_targets = set()
    demo_harass_cars = set()
    flank_vehicles = defaultdict(set)
    flank_dropped = defaultdict(set)
    bus_best = defaultdict(dict)
    bus_first = {}
    bus_last = {}
    bus_full = set()
    time_samples = defaultdict(Counter)
    last = 0
    rejected = 0
    def finalize_ends(frame):
        # Destruction can precede its damage/detonation log in the same frame.
        # Keep the IDs until that frame has been fully consumed.
        for projectile, ended in list(pending_ends.items()):
            if ended >= frame:
                continue
            if projectile in projectiles:
                launcher, *_ = projectiles.pop(projectile)
                stats[launcher]["projectile_ends_without_detonation"] += 1
            pdl_targets.pop(projectile, None)
            pending_ends.pop(projectile)

    def finish_follow(key):
        order, impact, hit = follows[key]
        if impact is None or hit is None:
            return
        player = key[0]
        c = stats[player]
        delay = hit - impact
        c["buster_follow_hits"] += 1
        c["buster_follow_delay_frames_sum"] += delay
        weapon_hit = buster_weapon_hits.get((player, key[2]))
        if weapon_hit is not None:
            c["buster_weapon_gap_frames_sum"] += hit - weapon_hit
            c["buster_weapon_gap_count"] += 1
        time_samples[player]["buster_follow_before_impact"] += delay < 0
        time_samples[player]["buster_follow_under_one_second"] += 0 <= delay < FPS
        time_samples[player]["buster_follow_one_to_three_seconds"] += FPS <= delay <= 3 * FPS
        time_samples[player]["buster_follow_over_three_seconds"] += delay > 3 * FPS
        current_max = time_samples[player].get("buster_follow_max_seconds", delay / FPS)
        time_samples[player]["buster_follow_max_seconds"] = round(max(current_max, delay / FPS), 2)
        follows.pop(key)

    for frame, player, name, p, line_no, raw in events(lines):
        if end_frame is not None and frame > end_frame:
            continue
        if pending_ends and frame > last:
            finalize_ends(frame)
        last = max(last, frame)
        counts[name] += 1
        c = stats[player]
        try:
            if name == "GX_TRACE_SCHEMA":
                trace_schema[player] = int(p[4]) != 0
            elif name == "GX_ECON":
                cash, generation, demand = map(int, p[3:6])
                c["economy_samples"] += 1
                c["cash_sum"] += cash
                c["peak_cash"] = max(c["peak_cash"], cash)
                c["last_cash"] = cash
                if generation < demand:
                    c["low_power_samples"] += 1
                    c["rich_low_power_samples"] += cash >= 5000
            elif name == "GX_POWER":
                pending, demand, plants, sw, offline, oil = map(int, p[3:9])
                c["power_samples"] += 1
                c["superweapon_samples"] += sw
                c["disabled_superweapon_samples"] += offline
                c["last_oils"] = oil
                c["peak_oils"] = max(c["peak_oils"], oil)
            elif name == "GX_STOCK":
                c["stock_samples"] += 1
                c["empty_supply_center_samples"] += int(p[6]) <= 0
            elif name == "GX_AIR_STATE":
                total, armed, full, airborne, ammo = map(int, p[3:8])
                if total:
                    c["air_samples"] += 1
                    c["raptor_sum"] += total
                    c["armed_sum"] += armed
                    c["full_sum"] += full
                    c["peak_raptors"] = max(c["peak_raptors"], total)
            elif name == "GX_FORCE":
                c["ground_samples"] += 1
                c["last_ground_value"] = int(p[4])
                c["peak_ground_value"] = max(c["peak_ground_value"], int(p[4]))
            elif name == "GX_DEATH":
                c["losses"] += 1
                killer = int(p[5])
                if killer >= 0 and killer != player:
                    stats[killer]["kills"] += 1
                if int(p[3]) in foot_hijackers[player]:
                    c["foot_hijack_losses"] += 1
                for captor in captured_foot_dozers.pop(int(p[3]), []):
                    stats[captor]["foot_hijack_dozers_destroyed_after_capture"] += 1
                    stats[captor]["foot_hijack_dozers_no_death_recorded"] -= 1
                if int(p[3]) in raid_vehicles[player]:
                    c["raid_transport_losses"] += 1
                    c["raid_transport_lost_to_own_player"] += killer == player
                if (killer, int(p[4])) in raid_crew and killer != player:
                    drop_frame, _ = raid_crew[(killer, int(p[4]))]
                    if 0 <= frame - drop_frame <= 30 * FPS:
                        stats[killer]["raid_crew_kills"] += 1
                if (killer, int(p[4]), int(p[3])) in demo_harass_targets:
                    stats[killer]["demo_harass_kills"] += 1
                if "JetRaptor" in p[6]:
                    c["raptor_losses"] += 1
            elif name == "GX_CAPTURE":
                new_owner = int(p[3])
                stats[new_owner]["captures"] += 1
            elif name == "GX_ABILITY_START":
                c["ability_starts"] += 1
            elif name == "GX_ABILITY_PREP":
                c["ability_preparations"] += 1
            elif name == "GX_ABILITY_EFFECT":
                c["ability_effects"] += 1
            elif name == "GX_ABILITY_CANCEL":
                c["ability_cancels"] += 1
                key = (player, p[6], p[7] if len(p) > 7 else "unknown")
                cancel[key] += 1
                evidence.setdefault(("cancel", key), (frame, line_no))
                pair = (player, int(p[3]), int(p[4]))
                repeated[pair] += 1
                evidence.setdefault(("repeat", pair), (frame, line_no))
            elif name == "GX_CAPTURE_OVERRIDE":
                c["capture_override_samples"] += 1
            elif name == "GX_RECAPTURE":
                c["recapture_orders"] += 1
            elif name == "GX_DAMAGE":
                # After armor and HP clipping; do not double count GX_HIT damage.
                attempted, adjusted, actual = map(float, p[9:12])
                target_player = int(p[4])
                cargo_key = (player, int(p[3]))
                if cargo_key in raid_crew and actual > 0:
                    dropped_at, intended_target = raid_crew[cargo_key]
                    if 0 <= frame - dropped_at <= 30 * FPS and player != target_player:
                        c["raid_crew_damage"] += actual
                        if int(p[5]) == intended_target:
                            c["raid_intended_damage"] += actual
                            raid_targets[player].add(int(p[5]))
                if player >= 0 and player != target_player:
                    c["damage_attempts"] += 1
                    c["attempted_damage"] += attempted
                    c["actual_damage"] += max(0, actual)
                    c["zero_damage_attempts"] += actual <= 0 and attempted > 0
                    if actual <= 0 and attempted > 0:
                        key = (p[6], p[7])
                        no_damage[key] += 1
                        evidence.setdefault(("zero", key), (frame, line_no))
                if int(p[3]) in pdl_targets.get(int(p[5]), ()) and float(p[13]) <= 0 and actual > 0:
                    c["pdl_target_kills"] += 1
                    launch = projectiles.get(int(p[5]))
                    if launch:
                        launch_player, _, launch_unit, intended_target, weapon = launch
                        stats[launch_player]["confirmed_intercepted_launches"] += 1
                        if intended_target >= 0:
                            key = (launch_player, intended_target, weapon)
                            intercepted[key] += 1
                            evidence.setdefault(("intercepted", key), (frame, line_no))
                    pdl_targets.pop(int(p[5]), None)
                key = (player, int(p[3]), int(p[5]))
                lead_key = (player, int(p[5]))
                if actual > 0 and buster_lead_ids.get(lead_key) == int(p[3]) and frame - buster_leads[lead_key] <= 35 * FPS:
                    buster_weapon_hits.setdefault(lead_key, frame)
                if actual > 0 and key in follows:
                    order, impact, hit = follows[key]
                    # Do not attribute a much later unrelated sortie to an old order.
                    if hit is None and frame - order <= 35 * FPS:
                        follows[key] = (order, impact, frame)
                        finish_follow(key)
                    elif frame - order > 35 * FPS:
                        follows.pop(key)
                if actual > 0:
                    for group, eject_frame in ejected.get((player, int(p[5])), ()):
                        if 0 <= frame - eject_frame <= 5 * FPS and int(p[3]) in cargo_escorts[group]:
                            cargo_groups[group][2].add(int(p[5]))
            elif name == "GX_PROJECTILE":
                c["projectiles_launched"] += 1
                projectiles[int(p[4])] = (player, frame, int(p[3]), int(p[5]), p[6])
            elif name == "GX_IMPACT":
                c["projectile_detonations"] += 1
                if int(p[3]) in projectiles:
                    launcher, *_ = projectiles.pop(int(p[3]))
                    stats[launcher]["tracked_projectile_impacts"] += 1
                c["harmless_detonations"] += int(p[9]) == 0
            elif name == "GX_PROJECTILE_END":
                pending_ends[int(p[3])] = frame
            elif name == "GX_HIT":
                c["projectile_hit_events"] += 1
                c["projectile_damaging_hits"] += float(p[7]) > 0
            elif name == "GX_PDL":
                c["pdl_shots"] += 1
                pdl_targets[int(p[4])].add(int(p[3]))
            elif name == "GX_BUSTER_STAGE":
                target = int(p[3])
                busters.pop((player, target), None)
                buster_leads.pop((player, target), None)
                buster_lead_ids.pop((player, target), None)
                buster_weapon_hits.pop((player, target), None)
                buster_stages[(player, target)] = frame
                for key in list(follows):
                    if key[0] == player and key[2] == target:
                        follows.pop(key)
                c["buster_stages"] += 1
            elif name == "GX_BUSTER_LEAD":
                target = int(p[4])
                buster_leads[(player, target)] = frame
                buster_lead_ids[(player, target)] = int(p[3])
                c["buster_leads"] += 1
                started = buster_stages.pop((player, target), None)
                if started is not None:
                    c["buster_assembly_frames_sum"] += frame - started
                    c["buster_assembly_count"] += 1
            elif name == "GX_BUSTER_ABORT":
                c["buster_aborts"] += 1
            elif name == "GX_BUSTER_RELEASED":
                c["buster_released"] += 1
            elif name == "GX_AIR_RALLY":
                c["air_rallies"] += 1
            elif name == "GX_BUSTER_IMPACT":
                target, launcher = int(p[3]), int(p[4])
                lead = buster_lead_ids.get((player, target))
                # New traces may contain multiple bomb impacts, or an unrelated
                # bomber hitting the same tunnel. Match the first impact of the
                # current explicitly staged lead (legacy logs were pre-deduped).
                if lead is not None and (launcher not in (0, -1, lead) or (player, target) in busters):
                    continue
                busters[(player, target)] = frame
                c["buster_impacts"] += 1
                for key in list(follows):
                    if key[0] == player and key[2] == target:
                        order, _, hit = follows[key]
                        if abs(frame - order) <= 35 * FPS:
                            follows[key] = (order, frame, hit)
                            finish_follow(key)
            elif name == "GX_BUSTER_FOLLOW":
                c["buster_follow_orders"] += 1
                target = int(p[4])
                lead = buster_leads.get((player, target))
                if lead is not None:
                    c["buster_order_gap_frames_sum"] += frame - lead
                    c["buster_order_gap_count"] += 1
                    cargo_escorts[(player, target, lead)].add(int(p[3]))
                follows[(player, int(p[3]), target)] = (frame, busters.get((player, target)), None)
            elif name in ("GX_BUSTER_CARGO", "GX_BUSTER_EJECTED"):
                target, launcher = map(int, p[3:5])
                lead = buster_leads.get((player, target))
                if lead is None or launcher != buster_lead_ids.get((player, target)) or frame - lead > 35 * FPS:
                    continue
                group = (player, target, lead)
                # A second bomb from the same lead may see an empty tunnel.
                # Accumulate only genuinely ejected IDs; don't count it again.
                sample = cargo_groups.setdefault(group, [0, set(), set(), frame])
                sample[3] = max(sample[3], frame)
                if name == "GX_BUSTER_CARGO":
                    sample[0] += int(p[5])
                    c["buster_cargo_events"] += 1
                else:
                    unit = int(p[5])
                    sample[1].add(unit)
                    ejected[(player, unit)].append((group, frame))
            elif name in ("GX_BUSTER_RETARGET", "GX_BUSTER_NO_RECOVERY", "GX_BUSTER_RESERVE"):
                target, launcher = map(int, p[3:5])
                c[name.removeprefix("GX_").lower()] += 1
                lead = buster_leads.get((player, target))
                if name == "GX_BUSTER_RETARGET" and lead is not None and launcher == buster_lead_ids.get((player, target)):
                    cargo_escorts[(player, target, lead)].add(int(p[5]))
            elif name == "GX_BUS_RECRUIT":
                need, queued_buses, barracks, queued_rockets, recruited = map(int, p[3:8])
                c["bus_recruit_samples"] += 1
                c["bus_peak_barracks"] = max(c["bus_peak_barracks"], barracks)
                c["bus_rocket_orders"] += recruited
                c["bus_parallel_samples"] += barracks >= 2
                c["bus_unfilled_seat_sum"] += need
            elif name == "GX_RAID_STATE":
                c["raid_state_samples"] += 1
                c["raid_unsafe_samples"] += int(p[10]) != 0
                c["raid_exposed_samples"] += int(p[11]) != 0
            elif name == "GX_RAID_SITE":
                c["raid_target_site" if int(p[4]) else "raid_recon_site"] += 1
            elif name == "GX_RAID_PATH_CHECK":
                accepted, nodes, length = int(p[4]), int(p[5]), float(p[6])
                c["raid_path_checks"] += 1
                c["raid_path_accepted"] += accepted != 0
                c["raid_path_rejected"] += accepted == 0
                if accepted:
                    c["raid_path_length_sum"] += length
                    c["raid_path_nodes_sum"] += nodes
            elif name in ("GX_RAID_ADJUST", "GX_RAID_RECRUIT", "GX_BUS_TARGET", "GX_RAID_EMERGENCY_EXIT", "GX_RAID_WITHDRAW", "GX_RAID_NO_SITE"):
                c[name.removeprefix("GX_").lower()] += 1
            elif name == "GX_RAID_LOAD":
                raid_load_orders.setdefault((player, int(p[5]), int(p[3])), frame)
                c["raid_load"] += 1
            elif name == "GX_FOOT_HIJACK_RECRUIT":
                c["foot_hijack_recruit"] += 1
            elif name == "GX_FOOT_HIJACK_START":
                foot_hijackers[player].add(int(p[3]))
                if not c["foot_hijack_start"]:
                    c["foot_hijack_start_frames"] = frame
                c["foot_hijack_start"] += 1
            elif name == "GX_FOOT_HIJACK_WALK":
                if not c["foot_hijack_walk"]:
                    c["foot_hijack_walk_frames"] = frame
                c["foot_hijack_walk"] += 1
            elif name == "GX_FOOT_HIJACK_UNBLOCK":
                c["foot_hijack_unblock"] += 1
            elif name == "GX_FOOT_HIJACK_STATE":
                actor = int(p[3])
                position = (float(p[4]), float(p[5]))
                first = foot_initial_position.setdefault((player, actor), position)
                if not c["foot_hijack_progress_frames"] and sum((a-b)**2 for a,b in zip(position,first)) >= 100**2:
                    c["foot_hijack_progress_frames"] = frame
            elif name == "GX_FOOT_AMBUSH_PLAN":
                c["foot_ambush_plans"] += 1
            elif name == "GX_FOOT_AMBUSH_WAIT":
                c["foot_ambush_wait_samples"] += 1
            elif name == "GX_FOOT_HIJACK_REPOSITION":
                c["foot_hijack_repositions"] += 1
            elif name == "GX_FOOT_HIJACK_BLOCKED":
                c["foot_blocked_samples"] += 1
                c["foot_blocked_no_quick_route"] += int(p[5]) == 0
            elif name == "GX_RAID_SPLIT_PLAN":
                c["raid_split_plans"] += 1
                c["raid_split_requested_passengers"] += int(p[5])
            elif name == "GX_RAID_SPLIT_CONTINUE":
                c["raid_split_confirmed"] += 1
                c["raid_split_remaining_passengers"] += int(p[5])
            elif name == "GX_RAID_BLAST_HOLD":
                c["raid_blast_hold_samples"] += 1
            elif name == "GX_RAID_SPLIT_FALLBACK":
                c["raid_split_fallback"] += 1
            elif name == "GX_DEMO_HARASS":
                demo_harass_cars.add((player, int(p[3])))
                demo_harass_targets.add((player, int(p[3]), int(p[4])))
                c["demo_harass_orders"] += 1
            elif name == "GX_DEMO_SALVAGE":
                demo_harass_cars.add((player, int(p[3])))
                c["demo_salvage_orders"] += 1
            elif name == "GX_SALVAGE_ACTUAL":
                if (player, int(p[3])) in demo_harass_cars:
                    c["demo_actual_salvage"] += 1
                    c["demo_actual_weapon_upgrades"] += int(p[6]) > int(p[5])
                    c["demo_max_salvage_weapon_level"] = max(c["demo_max_salvage_weapon_level"], int(p[6]))
            elif name == "GX_RAID_BATCH_EXTEND":
                c["raid_batch_extend_units"] += int(p[5])
            elif name == "GX_FOOT_HIJACK_EVAL":
                c["foot_hijack_eval_" + p[6]] += 1
            elif name == "GX_FOOT_HIJACK_CANCEL":
                c["foot_hijack_no_target_samples"] += 1
            elif name == "GX_FOOT_HIJACK_EXIT":
                c["foot_hijack_enter_exits"] += int(p[5])
            elif name == "GX_FOOT_HIJACK_FLANK":
                c["foot_hijack_flank_orders"] += 1
            elif name == "GX_FOOT_HIJACK_DIRECTION":
                c["foot_hijack_direction_orders"] += 1
                c["foot_hijack_direction_max_distance"] = max(c["foot_hijack_direction_max_distance"], float(p[8]))
                c["foot_hijack_direction_max_age_seconds"] = max(c["foot_hijack_direction_max_age_seconds"], round(int(p[7])/FPS, 2))
            elif name == "GX_FOOT_HIJACK_DETECTOR":
                c["foot_hijack_detector_samples"] += 1
            elif name == "GX_FOOT_HIJACK_DETOUR":
                c["foot_hijack_detour_orders"] += 1
            elif name == "GX_FOOT_HIJACK_RISK":
                c["foot_hijack_risk_orders"] += 1
                c["foot_hijack_max_risk_distance"] = max(c["foot_hijack_max_risk_distance"], float(p[5]))
            elif name == "GX_FOOT_HIJACK_FRESH_SITE":
                c["foot_hijack_fresh_site_orders"] += 1
            elif name == "GX_FOOT_HIJACK_TRACK":
                c["foot_hijack_track_orders"] += 1
            elif name == "GX_FOOT_HIJACK_SITE":
                c["foot_hijack_site_orders"] += 1
            elif name == "GX_HIJACK_ENTER_RESULT":
                c["hijack_engine_enter_ended"] += 1
            elif name == "GX_FOOT_HIJACK_ATTEMPT":
                c["foot_hijack_attempt"] += 1
            elif name == "GX_HIJACK_ACTUAL":
                actor = int(p[3])
                dozer = "Dozer" in p[5]
                c["hijack_actual"] += 1
                c["hijack_actual_dozers"] += dozer
                c["hijack_actual_supply_trucks"] += "SupplyTruck" in p[5]
                if actor in foot_hijackers[player]:
                    if not c["foot_hijack_actual"]:
                        c["foot_hijack_capture_frames"] = frame
                    c["foot_hijack_actual"] += 1
                    c["foot_hijack_dozers"] += dozer
                    if dozer:
                        captured_foot_dozers[int(p[4])].append(player)
                        c["foot_hijack_dozers_no_death_recorded"] += 1
                        c["foot_hijack_dozers_destroyed_after_capture"] += 0
                if (player, actor) in raid_crew:
                    c["raid_crew_hijacks"] += 1
                    c["raid_crew_hijacked_dozers"] += dozer
            elif name == "GX_TECH_DEFENSE_AVOID":
                c["tech_defense_avoid"] += 1
                c["tech_defense_already_exposed"] += int(p[4]) != 0
            elif name == "GX_RAID_BOARD_ACTUAL":
                vehicle, passenger = map(int, p[3:5])
                raid_boarded[(player, vehicle)].setdefault(passenger, frame)
                c["raid_actual_board_events"] += 1
            elif name == "GX_RAID_MUSTER_RELOCATE":
                c["raid_muster_relocations"] += 1
            elif name == "GX_RAID_ABORT_RESERVED":
                c["raid_abort_reserved"] += 1
            elif name == "GX_RAID_ABORT_HOME":
                c["raid_abort_home"] += 1
            elif name == "GX_RAID_HANDOFF_PLAN":
                c["raid_handoff_plans"] += 1
            elif name == "GX_RAID_HANDOFF_STATE":
                if int(p[8]):
                    raid_clear[player].add(int(p[3]))
            elif name == "GX_RAID_HANDOFF_RELEASE":
                c["raid_handoff_releases"] += 1
                c["raid_handoff_release_clear"] += int(p[6]) != 0
            elif name == "GX_RAID_HOME":
                raid_home[player].add(int(p[3]))
            elif name == "GX_RAID_CARGO":
                raid_crew[(player,int(p[4]))] = (frame,int(p[5]))
                c["raid_cargo_at_drop"] += 1
            elif name == "GX_RAID_GO":
                vehicle = int(p[3])
                if vehicle not in raid_vehicles[player]:
                    aboard = raid_boarded[(player, vehicle)]
                    if aboard:
                        c["raid_boarded_before_launch"] += len(aboard)
                        c["raid_muster_span_frames"] += max(aboard.values()) - min(aboard.values())
                        c["raid_muster_span_count"] += 1
                        for passenger, entered in aboard.items():
                            ordered = raid_load_orders.get((player, vehicle, passenger))
                            if ordered is not None and entered >= ordered:
                                c["raid_entry_wait_frames"] += entered - ordered
                                c["raid_entry_wait_count"] += 1
                raid_vehicles[player].add(vehicle)
                if not c["raid_go"]:
                    c["raid_first_dispatch_frames"] = frame
                c["raid_go"] += 1
            elif name == "GX_RAID_FLANK_CHECK":
                c["raid_flank_checks"] += 1
                c["raid_flank_short_or_ineligible"] += float(p[6]) < 0
                if len(p) > 8:
                    c["raid_flank_no_path"] += int(p[8]) == 0
                    c["raid_flank_risk_rejected"] += int(p[8]) == 1 and int(p[5]) == 0
            elif name == "GX_RAID_FLANK":
                c["raid_flank"] += 1
                flank_vehicles[player].add(int(p[3]))
            elif name == "GX_RAID_DROP":
                raid_dropped[player].add(int(p[3]))
                if not c["raid_drop"]:
                    c["raid_first_drop_frames"] = frame
                c["raid_drop"] += 1
                if int(p[3]) in flank_vehicles[player]:
                    flank_dropped[player].add(int(p[3]))
            elif name == "GX_BUS_OCCUPANCY":
                bus, aboard, reserved = map(int, p[3:6])
                c["bus_samples"] += 1
                c["bus_passenger_sum"] += aboard
                c["bus_empty_samples"] += aboard == 0
                c["bus_ready_samples"] += aboard >= 4
                bus_best[player][bus] = max(aboard, bus_best[player].get(bus, 0))
                bus_last[(player, bus)] = aboard
                bus_first.setdefault((player, bus), frame)
                if aboard >= 8 and (player, bus) not in bus_full:
                    bus_full.add((player, bus))
                    c["bus_full_frames_sum"] += frame - bus_first[(player, bus)]
                    c["bus_full_count"] += 1
            elif name == "GX_BUS_DETAIL":
                home, idle, attack, available, fighting, distant = map(int, p[4:10])
                c["bus_detail_samples"] += 1
                c["bus_idle_away_samples"] += not home and idle
                crew = bus_last.get((player, int(p[3])), 0)
                c["bus_ready_idle_away_samples"] += not home and idle and crew >= 4
                c["bus_empty_idle_away_samples"] += not home and idle and crew == 0
                c["bus_nearby_free_samples"] += available > 0
                c["bus_crew_busy_samples"] += fighting > 0 and available == 0
                c["bus_crew_distant_samples"] += distant > 0 and available == 0
            elif name in ("GX_BUS_MUSTER", "GX_BUS_JOIN", "GX_RAID_SAFE_ABORT", "GX_RAID_ESCAPE"):
                c[name.removeprefix("GX_").lower()] += 1
            elif name == "GX_BUS_BOARD":
                c["bus_board_orders"] += 1
            elif name == "GX_BUS_READY":
                c["bus_deploy_orders"] += 1
            elif name in ("GX_EMERGENCY_TUNNEL", "GX_CHINOOK_SCREEN", "GX_STRIKE_ORDER", "GX_LATE_DEMO_RAID", "GX_ABORT",
                          "GX_RAID_STRIKE", "GX_RAID_REBOARD", "GX_RAID_LOAD"):
                c[name.removeprefix("GX_").lower()] += 1
        except (ValueError, IndexError):
            rejected += 1
    finalize_ends(float("inf"))
    for (player, target, lead), (occupants, survivors, hits, impact_frame) in cargo_groups.items():
        c = stats[player]
        c["buster_empty_groups"] += occupants == 0
        c["buster_occupied_groups"] += occupants > 0
        c["buster_all_killed_by_buster"] += occupants > 0 and not survivors
        pending = bool(survivors) and not hits and last - impact_frame < 5 * FPS
        c["buster_pending_groups"] += pending
        c["buster_groups_with_survivors"] += bool(survivors) and not pending
        c["buster_groups_hitting_survivors"] += bool(hits)
        c["buster_ejected_survivors"] += len(survivors)
        c["buster_ejected_hit_by_escort"] += len(hits)
    output = {}
    for player, count in sorted(stats.items()):
        if player < 0 or not count:
            continue
        info = dict(count)
        for field, numerator, denominator in (
            ("mean_cash", "cash_sum", "economy_samples"),
            ("mean_raptors", "raptor_sum", "air_samples"),
            ("mean_armed_raptors", "armed_sum", "air_samples"),
            ("mean_full_raptors", "full_sum", "air_samples"),
            ("mean_bus_passengers", "bus_passenger_sum", "bus_samples"),
            ("mean_buster_follow_seconds", "buster_follow_delay_frames_sum", "buster_follow_hits"),
            ("mean_buster_order_gap_seconds", "buster_order_gap_frames_sum", "buster_order_gap_count"),
            ("mean_buster_weapon_gap_seconds", "buster_weapon_gap_frames_sum", "buster_weapon_gap_count"),
            ("mean_buster_assembly_seconds", "buster_assembly_frames_sum", "buster_assembly_count"),
            ("mean_bus_time_to_full_seconds", "bus_full_frames_sum", "bus_full_count"),
            ("mean_raid_accepted_path_length", "raid_path_length_sum", "raid_path_accepted"),
            ("mean_raid_muster_span_seconds", "raid_muster_span_frames", "raid_muster_span_count"),
            ("mean_raid_entry_wait_seconds", "raid_entry_wait_frames", "raid_entry_wait_count"),
        ):
            if count[denominator]:
                info[field] = round(count[numerator] / count[denominator] / (FPS if field.endswith("seconds") else 1), 2)
        if count["foot_hijack_progress_frames"]:
            info["foot_hijack_first_observed_progress_seconds"] = round(count["foot_hijack_progress_frames"] / FPS, 2)
        for prefix, event in (("start", "start"), ("walk", "walk"), ("capture", "actual")):
            if count["foot_hijack_" + event]:
                info["foot_hijack_first_" + prefix + "_seconds"] = round(count["foot_hijack_" + prefix + "_frames"] / FPS, 2)
        if count["raid_go"]:
            info["raid_first_dispatch_seconds"] = round(count["raid_first_dispatch_frames"] / FPS, 2)
        if count["raid_drop"]:
            info["raid_first_drop_seconds"] = round(count["raid_first_drop_frames"] / FPS, 2)
        if raid_vehicles[player]:
            info["raid_vehicles_dispatched"] = len(raid_vehicles[player])
            info["raid_vehicles_dropped"] = len(raid_dropped[player])
            info["raid_vehicles_home"] = len(raid_home[player])
            info["raid_vehicles_blast_clear"] = len(raid_clear[player])
        if raid_targets[player]:
            info["raid_intended_targets_damaged"] = len(raid_targets[player])
        if bus_best[player]:
            info["buses_observed"] = len(bus_best[player])
            info["buses_ever_ready"] = sum(value >= 4 for value in bus_best[player].values())
            info["buses_ever_full"] = sum(value >= 8 for value in bus_best[player].values())
        if count["buster_groups_with_survivors"]:
            info["buster_occupied_hit_rate_pct"] = round(100 * count["buster_groups_hitting_survivors"] / count["buster_groups_with_survivors"], 1)
        info.update(time_samples[player])
        if flank_vehicles[player]:
            info["flanked_vehicles"] = len(flank_vehicles[player])
            info["flanked_vehicles_dropped"] = len(flank_dropped[player])
        output[str(player)] = info
    def annotated(counter, kind):
        result = top(counter, limit)
        for item in result:
            frame, line = evidence[(kind, tuple(item["key"]))]
            item.update(frame=frame, time=stamp(frame), line=line)
        return result
    return {"schema": SCHEMA, "last_frame": last, "duration": stamp(last),
            "events": sum(counts.values()), "malformed_known_events": rejected,
            "coverage": dict(counts), "trace_schema": trace_schema, "players": output,
            "top_cancellation_reasons": annotated(cancel, "cancel"),
            "top_repeated_cancellations": annotated(repeated, "repeat"),
            "top_zero_damage_pairs": annotated(no_damage, "zero"),
            "top_intercepted_targets": annotated(intercepted, "intercepted"),
            "unresolved_projectile_launches": len(projectiles)}


# Metrics kept short; raw JSON includes full aggregated counters.
METRICS = {
    "overview": ("kills", "losses", "peak_ground_value", "last_cash", "rich_low_power_samples",
                 "captures", "ability_cancels", "raptor_losses", "bus_deploy_orders"),
    "capture": ("captures", "ability_starts", "ability_preparations", "ability_effects", "ability_cancels", "capture_override_samples", "recapture_orders"),
    "air": ("mean_raptors", "mean_armed_raptors", "mean_full_raptors", "raptor_losses", "abort",
            "pdl_shots", "pdl_target_kills", "confirmed_intercepted_launches", "air_rallies", "buster_stages", "buster_leads", "buster_released", "buster_aborts", "mean_buster_assembly_seconds", "mean_buster_order_gap_seconds", "mean_buster_weapon_gap_seconds", "buster_impacts", "buster_follow_orders", "buster_follow_hits", "mean_buster_follow_seconds",
            "buster_empty_groups", "buster_occupied_groups", "buster_all_killed_by_buster", "buster_groups_with_survivors", "buster_groups_hitting_survivors", "buster_pending_groups", "buster_occupied_hit_rate_pct", "buster_ejected_survivors", "buster_ejected_hit_by_escort", "buster_reserve", "buster_retarget", "buster_no_recovery", "buster_follow_before_impact",
            "buster_follow_one_to_three_seconds", "buster_follow_over_three_seconds", "buster_follow_max_seconds",
            "emergency_tunnel", "chinook_screen"),
    "economy": ("mean_cash", "peak_cash", "last_cash", "economy_samples", "low_power_samples", "rich_low_power_samples",
                "disabled_superweapon_samples", "superweapon_samples", "empty_supply_center_samples", "last_oils", "strike_order"),
    "transport": ("bus_samples", "mean_bus_passengers", "buses_observed", "buses_ever_ready", "buses_ever_full", "mean_bus_time_to_full_seconds", "bus_empty_samples",
                  "bus_board_orders", "bus_deploy_orders", "bus_target", "bus_peak_barracks", "bus_parallel_samples", "bus_rocket_orders", "bus_muster", "bus_join", "bus_idle_away_samples", "bus_ready_idle_away_samples", "bus_empty_idle_away_samples", "bus_nearby_free_samples", "bus_crew_busy_samples", "bus_crew_distant_samples", "late_demo_raid", "raid_go", "raid_first_dispatch_seconds", "raid_recruit", "raid_state_samples", "raid_unsafe_samples", "raid_exposed_samples", "raid_target_site", "raid_recon_site", "raid_withdraw", "raid_no_site", "raid_path_checks", "raid_path_accepted", "raid_path_rejected", "mean_raid_accepted_path_length", "raid_adjust", "raid_emergency_exit", "raid_drop", "raid_first_drop_seconds", "raid_vehicles_dispatched", "raid_vehicles_dropped", "raid_transport_losses", "raid_transport_lost_to_own_player", "raid_actual_board_events", "raid_muster_relocations", "raid_abort_reserved", "raid_abort_home", "raid_boarded_before_launch", "mean_raid_muster_span_seconds", "mean_raid_entry_wait_seconds", "raid_handoff_plans", "raid_handoff_releases", "raid_handoff_release_clear", "raid_vehicles_blast_clear", "raid_vehicles_home", "raid_cargo_at_drop", "raid_crew_damage", "raid_intended_damage", "raid_intended_targets_damaged", "raid_crew_kills", "raid_safe_abort", "raid_escape", "raid_flank", "raid_flank_checks", "raid_flank_short_or_ineligible", "raid_flank_no_path", "raid_flank_risk_rejected", "flanked_vehicles", "flanked_vehicles_dropped", "raid_strike", "raid_reboard", "raid_load"),
    "combat": ("kills", "losses", "peak_ground_value", "last_ground_value", "damage_attempts", "zero_damage_attempts",
               "actual_damage", "projectiles_launched", "tracked_projectile_impacts", "projectile_ends_without_detonation", "projectile_damaging_hits"),
}
METRICS["buster"] = tuple(metric for metric in METRICS["air"] if "buster" in metric)
METRICS["bus"] = tuple(metric for metric in METRICS["transport"] if "bus" in metric)
METRICS["raid"] = tuple(metric for metric in METRICS["transport"] if "raid" in metric or "flank" in metric) + (
    "foot_hijack_recruit", "foot_hijack_start", "foot_hijack_first_start_seconds",
    "foot_hijack_walk", "foot_hijack_first_walk_seconds", "foot_hijack_unblock", "foot_hijack_first_observed_progress_seconds", "raid_batch_extend_units", "foot_hijack_attempt",
    "foot_hijack_eval_hidden", "foot_hijack_eval_path", "foot_hijack_eval_hazard", "foot_hijack_eval_eligible",
    "foot_hijack_no_target_samples", "foot_hijack_enter_exits", "foot_hijack_flank_orders", "foot_hijack_track_orders", "foot_hijack_direction_orders", "foot_hijack_direction_max_distance", "foot_hijack_direction_max_age_seconds", "foot_hijack_detector_samples", "foot_hijack_detour_orders", "foot_hijack_risk_orders", "foot_hijack_max_risk_distance", "foot_hijack_fresh_site_orders", "foot_hijack_site_orders", "hijack_engine_enter_ended",
    "foot_hijack_actual", "foot_hijack_dozers", "foot_hijack_dozers_destroyed_after_capture", "foot_hijack_dozers_no_death_recorded", "foot_hijack_first_capture_seconds", "foot_hijack_losses",
    "hijack_actual", "hijack_actual_dozers", "raid_crew_hijacks", "raid_crew_hijacked_dozers",
    "tech_defense_avoid", "tech_defense_already_exposed", "hijack_actual_supply_trucks", "foot_ambush_plans", "foot_ambush_wait_samples", "foot_blocked_samples", "foot_hijack_repositions", "foot_blocked_no_quick_route", "raid_split_plans", "raid_split_confirmed", "raid_split_requested_passengers", "raid_split_remaining_passengers", "raid_split_fallback", "raid_blast_hold_samples", "demo_harass_orders", "demo_harass_kills", "demo_salvage_orders", "demo_actual_salvage", "demo_actual_weapon_upgrades", "demo_max_salvage_weapon_level")
# Missing event families are unknown (old traces), not zero.
COVERAGE = {
    "ability_starts": "GX_ABILITY_START", "ability_preparations": "GX_ABILITY_PREP",
    "ability_effects": "GX_ABILITY_EFFECT", "ability_cancels": "GX_ABILITY_CANCEL",
    "capture_override_samples": "GX_CAPTURE_OVERRIDE",
    "peak_ground_value": "GX_FORCE", "last_ground_value": "GX_FORCE", "last_oils": "GX_POWER",
    "mean_raptors": "GX_AIR_STATE", "mean_armed_raptors": "GX_AIR_STATE", "mean_full_raptors": "GX_AIR_STATE",
    "pdl_shots": "GX_PDL", "pdl_target_kills": "GX_PDL", "confirmed_intercepted_launches": "GX_PDL",
    "buster_follow_hits": "GX_DAMAGE", "buster_follow_before_impact": "GX_DAMAGE",
    "mean_buster_follow_seconds": "GX_DAMAGE", "buster_follow_one_to_three_seconds": "GX_DAMAGE",
    "buster_follow_over_three_seconds": "GX_DAMAGE", "buster_follow_max_seconds": "GX_DAMAGE",
    "disabled_superweapon_samples": "GX_POWER",
    "superweapon_samples": "GX_POWER", "empty_supply_center_samples": "GX_STOCK",
    "bus_samples": "GX_BUS_OCCUPANCY", "mean_bus_passengers": "GX_BUS_OCCUPANCY",
    "buses_observed": "GX_BUS_OCCUPANCY", "buses_ever_ready": "GX_BUS_OCCUPANCY", "bus_empty_samples": "GX_BUS_OCCUPANCY",
    "damage_attempts": "GX_DAMAGE", "zero_damage_attempts": "GX_DAMAGE", "actual_damage": "GX_DAMAGE",
    "projectiles_launched": "GX_PROJECTILE", "tracked_projectile_impacts": "GX_PROJECTILE",
    "projectile_damaging_hits": "GX_HIT", "projectile_ends_without_detonation": "GX_PROJECTILE_END",
}


def metric(report, player, name):
    # These events were added after trace schema 1. Old traces cannot give
    # a denominator for the newly measured occupied-tunnel success ratio.
    if (name.startswith("buster_") and name in {"buster_empty_groups", "buster_occupied_groups", "buster_all_killed_by_buster", "buster_groups_with_survivors", "buster_groups_hitting_survivors", "buster_occupied_hit_rate_pct", "buster_ejected_survivors", "buster_ejected_hit_by_escort"} and "GX_BUSTER_CARGO" not in report["coverage"]):
        return None
    if name == "buster_occupied_hit_rate_pct" and name not in report["players"].get(player, {}):
        return None
    if name in {"bus_idle_away_samples", "bus_ready_idle_away_samples", "bus_empty_idle_away_samples", "bus_nearby_free_samples", "bus_crew_busy_samples", "bus_crew_distant_samples"} and "GX_BUS_DETAIL" not in report["coverage"]:
        return None
    if name in {"raid_actual_board_events", "raid_muster_relocations", "raid_abort_reserved", "raid_abort_home", "raid_boarded_before_launch", "mean_raid_muster_span_seconds", "mean_raid_entry_wait_seconds"} and "GX_RAID_BOARD_ACTUAL" not in report["coverage"]:
        return None
    if name in {"raid_handoff_plans", "raid_handoff_releases", "raid_handoff_release_clear", "raid_vehicles_blast_clear", "raid_vehicles_home"} and "GX_RAID_HANDOFF_PLAN" not in report["coverage"]:
        return None
    if name in {"raid_cargo_at_drop", "raid_crew_damage", "raid_intended_damage", "raid_intended_targets_damaged", "raid_crew_kills"} and "GX_RAID_CARGO" not in report["coverage"]:
        return None
    if name == "raid_first_drop_seconds" and name not in report["players"].get(player, {}):
        return None
    if name in {"raid_state_samples", "raid_unsafe_samples", "raid_exposed_samples", "raid_target_site", "raid_recon_site"} and "GX_RAID_STATE" not in report["coverage"] and "GX_RAID_SITE" not in report["coverage"]:
        return None
    if name in COVERAGE and COVERAGE[name] not in report["coverage"]:
        schemas = report.get("trace_schema", {})
        if not schemas:
            return None
        if COVERAGE[name] in {"GX_DAMAGE", "GX_PROJECTILE", "GX_PROJECTILE_END", "GX_HIT", "GX_PDL"} and not any(schemas.values()):
            return None
    if (name.startswith("mean_") or name == "raid_first_dispatch_seconds") and name not in report["players"].get(player, {}):
        return None
    value = report["players"].get(player, {}).get(name, 0)
    # No follow impact means no timing mean.
    if name in ("mean_buster_follow_seconds", "buster_follow_max_seconds") and not report["players"].get(player, {}).get("buster_follow_hits"):
        return None
    return value


def markdown(report, focus="overview", baseline=None, players=None):
    metrics = METRICS[focus]
    ids = sorted(set(report["players"]) | (set(baseline["players"]) if baseline else set()), key=int)
    ids = [p for p in ids if not players or int(p) in players]
    # Rows are metrics, columns players: one compact table with readable full metric names.
    rows = [f"Frames: {report['last_frame']} ({report['duration']}); GX events: {report['events']:,}; malformed known events: {report['malformed_known_events']}.",
            "Ability effects are triggers, not confirmed ownership changes. Cancellation counts cover explicit range/replacement checks. Damage is cross-player, not necessarily enemy-only. Projectile ends without detonation include match cleanup; not confirmed interceptions. Occupied Buster hit rate = groups with surviving ejected units taking positive damage from a linked escort within five seconds / groups with surviving ejected units. Values are observations, not proof of causal improvements. '-' = unavailable; parenthesized = candidate minus baseline.",
            "", "| Metric | " + " | ".join("P" + p for p in ids) + " |", "|---|" + "---:|" * len(ids)]
    for name in metrics:
        values = []
        for player in ids:
            value = metric(report, player, name)
            old = metric(baseline, player, name) if baseline else None
            if value is None:
                values.append("-")
            elif old is None:
                values.append(f"{value:,.2f}".rstrip("0").rstrip(".") if isinstance(value, float) else f"{value:,}")
            else:
                values.append(f"{value:,.2f} ({value-old:+,.2f})" if isinstance(value, float) or isinstance(old, float) else f"{value:,} ({value-old:+,})")
        rows.append("| " + name.replace("_", " ") + " | " + " | ".join(values) + " |")
    for label, key in (("Top repeated cancellations (player, unit, target)", "top_repeated_cancellations"),
                       ("Cancellation reasons (player, reason, AI state)", "top_cancellation_reasons"),
                       ("Zero-damage pairs (source, target)", "top_zero_damage_pairs"),
                       ("Confirmed intercepted launches (launch player, intended target ID, weapon)", "top_intercepted_targets")):
        if report.get(key) and (focus in ("overview", "capture") and "cancellation" in key or
                                focus in ("overview", "air", "combat") and ("damage" in key or "intercepted" in key)):
            rows.append("\n**" + label + ":**")
            for row in report[key]:
                if players and ("cancellation" in key or "intercepted" in key) and row["key"][0] not in players:
                    continue
                rows.append(f"- {', '.join(map(str, row['key']))}: {row['count']} (first {row['time']}, log line {row['line']})")
    return "\n".join(rows)


def query(lines, *, player=None, object_id=None, kinds=None, contains=(), start=0, end=None, limit=30):
    found = []
    count = 0
    for frame, owner, name, fields, number, raw in events(lines):
        if frame < start or end is not None and frame > end or player is not None and owner != player:
            continue
        if kinds and name not in kinds:
            continue
        if contains and not all(fragment.casefold() in raw.casefold() for fragment in contains):
            continue
        if object_id is not None and not any(i < len(fields) and fields[i] == str(object_id) for i in OBJECT_FIELDS.get(name, ())):
            continue
        count += 1
        if len(found) < limit:
            found.append(f"{stamp(frame)} L{number}: {raw}")
    return found, count


def load_report(path, top_n, end_frame=None):
    with path.open(encoding="utf-8", errors="replace") as lines:
        return analyze(lines, top_n, end_frame)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    report = sub.add_parser("report")
    report.add_argument("log", type=Path)
    report.add_argument("--baseline", type=Path)
    report.add_argument("--focus", choices=FOCUS, default="overview")
    report.add_argument("--player", type=int, action="append")
    report.add_argument("--top", type=int, default=5)
    report.add_argument("--to-minute", type=float, help="Compare candidate and baseline through the same simulated minute (preserves original evidence line numbers)")
    report.add_argument("--json", action="store_true")
    q = sub.add_parser("query")
    q.add_argument("log", type=Path)
    q.add_argument("--player", type=int)
    q.add_argument("--object", type=int)
    q.add_argument("--event", action="append")
    q.add_argument("--contains", action="append", default=[], help="Case-insensitive literal filter; repeat to require multiple fragments")
    q.add_argument("--focus", choices=FOCUS, default="overview")
    q.add_argument("--from-minute", type=float, default=0)
    q.add_argument("--to-minute", type=float)
    q.add_argument("--limit", type=int, default=30)
    args = parser.parse_args()
    if args.command == "report":
        end_frame = int(args.to_minute * 60 * FPS) if args.to_minute is not None else None
        result = load_report(args.log, args.top, end_frame)
        baseline = load_report(args.baseline, args.top, end_frame) if args.baseline else None
        print(json.dumps({"candidate": result, "baseline": baseline} if baseline else result, indent=2) if args.json else markdown(result, args.focus, baseline, args.player))
    else:
        with args.log.open(encoding="utf-8", errors="replace") as log:
            rows, n = query(log, player=args.player, object_id=args.object, kinds=args.event or FOCUS[args.focus], contains=args.contains,
                            start=int(args.from_minute * 60 * FPS), end=int(args.to_minute * 60 * FPS) if args.to_minute is not None else None,
                            limit=args.limit)
        print(f"{n} matches; showing {len(rows)}.")
        print("\n".join(rows))


if __name__ == "__main__":
    main()
