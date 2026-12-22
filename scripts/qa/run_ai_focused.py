"""Controlled Zero Hour scenario experiments, run sequentially like the AI suite.

The engine enables the scenario only for a headless synthetic replay with
detailed tracing and explicit QA environment variable. No recorded replay is
used as evidence of deterministic CRC compatibility here.
"""
from __future__ import annotations

import argparse
from collections import Counter, defaultdict
import json
import math
import os
from pathlib import Path
import statistics
import subprocess
import time

from run_ai_suite import synthetic, sha256
from run_ai_1v1 import completion

FIXTURE = Path(__file__).parent / "bench/1v1/tournament-desert-gla-usa.rep"


def parse_buster(lines):
    cases, targets, current = [], {}, None
    for line in lines:
        p = line.split()
        if not p:
            continue
        kind = p[0]
        if kind == "GX_QA_CASE":
            frame, player, trial, delay, distance, mix, target, cargo = map(int, p[1:9])
            variant = int(p[9]) if len(p) > 9 else 0
            second_delay = int(p[10]) if len(p) > 10 else delay
            current = dict(trial=trial, start=frame, player=player, order_frames=delay, second_order_frames=second_delay,
                           distance=distance, mix=mix, variant=variant, target=target, cargo=cargo,
                           lead=None, follow=None, last_follow=None, follow_jets={}, buster=None, first_stealth_damage=None, ejected=[], raptor_hits=[],
                           complete=False)
            cases.append(current)
            targets[target] = current
        elif kind in ("GX_BUSTER_LEAD", "GX_BUSTER_FOLLOW"):
            frame, player, jet, target = map(int, p[1:5])
            if target in targets:
                key = "lead" if kind.endswith("LEAD") else "follow"
                case = targets[target]
                if case[key] is None:
                    case[key] = frame
                if kind.endswith("LEAD") and len(p) >= 8:
                    case["actual_lead_distance"] = float(p[7])
                if kind.endswith("FOLLOW"):
                    case["last_follow"] = frame
                    case["follow_jets"][jet] = frame
        elif kind == "GX_BUSTER_CARGO":
            frame, player, target, launcher, count, survivors = map(int, p[1:7])
            if target in targets and count > 0 and targets[target]["buster"] is None:
                case = targets[target]
                case["buster"] = frame
                case["actual_cargo"] = count
                case["survivors"] = survivors
        elif kind == "GX_BUSTER_EJECTED":
            frame, player, target, launcher, unit = map(int, p[1:6])
            if target in targets:
                targets[target]["ejected"].append(unit)
        elif kind == "GX_DAMAGE" and current and len(p) >= 14:
            frame, player, source, victim_player, victim = map(int, p[1:6])
            if player == current["player"] and float(p[10]) > 0:
                if "JetRaptor" in p[6]:
                    current["raptor_hits"].append((frame, victim, source))
                elif "JetStealthFighter" in p[6] and victim == current["target"] and current["first_stealth_damage"] is None:
                    current["first_stealth_damage"] = frame
        elif kind == "GX_QA_END" and current and int(p[3]) == current["trial"]:
            current["complete"] = True
    for c in cases:
        hits = [(f, v, source) for f, v, source in c.pop("raptor_hits") if v == c["target"] or v in c["ejected"]]
        c["escorts"] = [{"id": jet, "order_frames": order-c["lead"] if c["lead"] is not None else None,
                         "first_damage_frame": min((f for f, v, source in hits if source == jet), default=None)}
                        for jet, order in c.pop("follow_jets").items()]
        first = min((f for f, _, _ in hits), default=None)
        c["impact_delay_frames"] = first - c["first_stealth_damage"] if first is not None and c["first_stealth_damage"] is not None else None
        c["ejection_to_raptor_frames"] = first - c["buster"] if first is not None and c["buster"] is not None else None
        c["first_ejected_damage_frames"] = min((f-c["buster"] for f,v,_ in hits if c["buster"] is not None and f >= c["buster"] and v in c["ejected"]), default=None)
        c["actual_second_order_frames"] = c["last_follow"] - c["lead"] if c["last_follow"] is not None and c["lead"] is not None else None
        c["actual_order_frames"] = c["follow"] - c["lead"] if c["follow"] is not None and c["lead"] is not None else None
        after = {v for f, v, _ in hits if c["buster"] is not None and f >= c["buster"] and v in c["ejected"]}
        c["ejected_hit"] = len(after)
        c["success"] = bool(after)
        c["all_ejected_hit"] = bool(c["ejected"]) and after == set(c["ejected"])
    return cases


def parse_bus(lines):
    phases, occupancy, boards, targets, damage, snipes = [], [], [], [], [], []
    for line in lines:
        p = line.split()
        if not p:
            continue
        if p[0] == "GX_QA_BUS":
            phases.append(dict(frame=int(p[1]), player=int(p[2]), phase=p[3], bus=int(p[4])))
        elif p[0] == "GX_QA_SNIPED":
            snipes.append(dict(frame=int(p[1]), player=int(p[2]), bus=int(p[3]), unmanned=bool(int(p[4])), remaining_aboard=int(p[5])))
        elif p[0] == "GX_BUS_OCCUPANCY":
            occupancy.append(tuple(map(int, p[1:6])))
        elif p[0] == "GX_BUS_BOARD":
            boards.append((int(p[1]), int(p[2]), int(p[3]), int(p[5])))
        elif p[0] == "GX_BUS_TARGET":
            targets.append(dict(frame=int(p[1]), bus=int(p[3]), target=int(p[4]), name=p[5], aboard=int(p[6])))
        elif p[0] == "GX_DAMAGE" and len(p) >= 14 and "TunnelDefender" in p[6] and float(p[10]) > 0:
            damage.append((int(p[1]), p[6], p[7], float(p[10])))
    rows = []
    for i, phase in enumerate(phases):
        end = phases[i+1]["frame"] if i+1 < len(phases) else float("inf")
        samples = [x for x in occupancy if phase["frame"] <= x[0] < end and x[2] == phase["bus"]]
        full = next((x[0] for x in samples if x[3] >= 8), None)
        ready = next((x[0] for x in samples if x[3] >= 4), None)
        rows.append({**phase, "peak_aboard": max((x[3] for x in samples), default=0),
                     "first_four_seconds": (ready-phase["frame"])/30 if ready is not None else None,
                     "first_full_seconds": (full-phase["frame"])/30 if full is not None else None,
                     "board_orders": sum(phase["frame"] <= x[0] < end and x[3] == phase["bus"] for x in boards)})
    return dict(phases=rows, mobile_targets=targets, rocket_damage_events=len(damage), pilot_kills=snipes)


def summary_buster(cases):
    groups = defaultdict(list)
    for c in cases:
        if c["complete"]:
            groups[(c["order_frames"], c["second_order_frames"])].append(c)
    rows = ["| Order delay | Complete | Populated impacts | Actual first Raptor damage delay (mean / range, s) | First cargo damage after ejection (mean, s) | Ejected unit hit | All ejected hit | Individual ejected units hit |",
            "|---:|---:|---:|---:|---:|---:|---:|---:|"]
    for (d, d2), group in sorted(groups.items()):
        actual = [c["impact_delay_frames"]/30 for c in group if c["impact_delay_frames"] is not None]
        impact = f"{statistics.mean(actual):.2f} / {min(actual):.2f}â€“{max(actual):.2f}" if actual else "â€”"
        eligible = [c for c in group if c["cargo"] > 0]
        cargo_delays = [c["first_ejected_damage_frames"]/30 for c in group if c["first_ejected_damage_frames"] is not None]
        cargo_delay = f"{statistics.mean(cargo_delays):.2f}" if cargo_delays else "-"
        rows.append(f"| {d/30:.2f}/{d2/30:.2f}s | {len(group)} | {sum(c.get('actual_cargo',0)>0 for c in group)} | {impact} | {cargo_delay} | "
                    f"{sum(c['success'] for c in eligible)}/{len(eligible)} | {sum(c['all_ejected_hit'] for c in eligible)}/{len(eligible)} | "
                    f"{sum(c['ejected_hit'] for c in eligible)}/{sum(len(c['ejected']) for c in eligible)} |")
    return "\n".join(rows)


def parse_demo(lines):
    setup, states, split, continued, crate, kills = None, [], [], [], [], []
    crew_by_target = {}
    for line in lines:
        p = line.split()
        if not p:
            continue
        if p[0] == "GX_QA_DEMO_SETUP":
            setup = dict(zip(("frame", "player", "car", "first", "second", "truck1", "truck2", "aboard"), map(int, p[1:])))
        elif p[0] == "GX_QA_DEMO_STATE":
            states.append(dict(zip(("frame", "player", "car", "alive", "aboard", "first_alive", "second_alive", "weapon_level"), map(int, p[1:]))))
        elif setup and p[0] in ("GX_RAID_SPLIT_PLAN", "GX_RAID_SPLIT_CONTINUE", "GX_SALVAGE_ACTUAL") and int(p[3]) == setup["car"]:
            (split if p[0].endswith("PLAN") else continued if p[0].endswith("CONTINUE") else crate).append(list(map(int, p[1:])))
        elif setup and p[0] == "GX_RAID_CARGO" and int(p[3]) == setup["car"]:
            crew_by_target.setdefault(int(p[5]), set()).add(int(p[4]))
        elif setup and p[0] == "GX_DEATH" and int(p[3]) != 0 and int(p[3]) in (setup["first"], setup["second"], setup["truck1"], setup["truck2"]):
            kills.append(p[1:])
    plant_kills = {int(row[2]) for row in kills
                   if setup and int(row[2]) in (setup["first"], setup["second"])
                   and int(row[3]) in crew_by_target.get(int(row[2]), set())}
    truck_kills = {int(row[2]) for row in kills
                   if setup and int(row[2]) in (setup["truck1"], setup["truck2"])
                   and int(row[3]) == setup["car"]}
    actual_upgrades = sum(row[-1] > row[-2] for row in crate)
    last_alive = bool(states and states[-1]["alive"])
    success = bool(setup and last_alive and
                   (len(truck_kills) == 2 and actual_upgrades >= 2 and states[-1]["weapon_level"] == 2
                    if setup["aboard"] == 0 else len(plant_kills) == 2 and continued and states[-1]["aboard"] == 0))
    return dict(setup=setup, last_state=states[-1] if states else None,
                split_orders=split, confirmed_continuations=continued, actual_salvages=crate,
                target_deaths=kills, crew_linked_plant_kills=len(plant_kills), truck_kills_by_car=len(truck_kills),
                actual_weapon_upgrades=actual_upgrades, objective_success=success, max_weapon_level=max((s["weapon_level"] for s in states), default=0))


def parse_oil(lines):
    """Oil derrick capture vs. shooting (Janis's Defcon 6 game, 21/12/2026)."""
    setup, states, orders, cancels, captures, enemy = None, [], 0, 0, {}, None
    derrick_damage, rebel_damage = 0.0, 0.0
    for line in lines:
        p = line.split()
        if not p:
            continue
        if p[0] == "GX_QA_OIL_SETUP":
            setup = dict(zip(("frame", "player", "near", "far", "capture_far", "capture_near", "idle1", "idle2"), map(int, p[1:])))
        elif p[0] == "GX_QA_OIL_STATE":
            states.append(dict(zip(("frame", "player", "near_owner", "near_alive", "far_owner", "far_alive", "rebel_alive"), map(int, p[1:]))))
        elif p[0] == "GX_QA_OIL_ORDER":
            orders += 1
        elif p[0] == "GX_QA_OIL_ENEMY":
            enemy = int(p[3])
        elif setup and p[0] == "GX_ABILITY_CANCEL" and int(p[3]) in (setup["capture_far"], setup["capture_near"]):
            cancels += 1
        elif setup and p[0] == "GX_CAPTURE" and int(p[2]) == setup["player"] and int(p[4]) in (setup["near"], setup["far"]):
            captures.setdefault(int(p[4]), int(p[1]))
        elif setup and p[0] == "GX_DAMAGE" and int(p[2]) == setup["player"]:
            if int(p[5]) in (setup["near"], setup["far"]):
                derrick_damage += float(p[10])
            elif enemy is not None and int(p[5]) == enemy:
                rebel_damage += float(p[10])
    last = states[-1] if states else None
    rebel_dead = bool(last and last["rebel_alive"] == 0)
    return dict(setup=setup, last_state=last, capture_orders=orders, capture_cancels=cancels,
                captured_seconds={str(k): round((v - setup["frame"]) / 30, 1) for k, v in captures.items()} if setup else {},
                damage_to_derricks=round(derrick_damage, 1), damage_to_enemy_rebel=round(rebel_damage, 1),
                rebel_killed=rebel_dead,
                objective_success=bool(captures) and derrick_damage == 0 and rebel_dead)


HIJACK_MOTIONS = ("stationary", "towards", "crossing", "away", "construction")


def parse_hijack(lines):
    cases, actors = [], {}
    for line in lines:
        p = line.split()
        if not p:
            continue
        tag = p[0]
        if tag == "GX_QA_HIJACK_CASE":
            frame, player, trial, motion, distance, side, thief, target, site = map(int, p[1:])
            c = dict(frame=frame, player=player, trial=trial, motion=HIJACK_MOTIONS[motion],
                     distance=distance, side=side, thief=thief, target=target, site=site,
                     attempts=0, evals=Counter(), cancels=0, enter_exits=0, flanks=0, tracks=0, direction_orders=0, direction_max_distance=0.0, direction_max_age_seconds=0.0, ambush_waits=0, site_orders=0, engine_results=Counter(),
                     closest=None, visible_samples=0, enter_samples=0, target_moving_samples=0,
                     construction_samples=0, samples=0, capture_frame=None, complete=False,
                     last_state=None)
            cases.append(c)
            actors[thief] = c
        elif tag == "GX_QA_HIJACK_STATE" and cases:
            c = cases[-1]
            (frame, player, trial, alive, captured, target_alive, visible, legal, entering, moving) = map(int, p[1:11])
            if trial != c["trial"]:
                continue
            tx, ty, dx, dy = map(float, p[11:15])
            target_moving, detector, construction = map(int, p[15:18])
            c["samples"] += 1
            if alive and not captured and target_alive:
                d = math.hypot(tx-dx, ty-dy)
                c["closest"] = min(d, c["closest"]) if c["closest"] is not None else d
                c["visible_samples"] += visible
                c["enter_samples"] += entering
            c["target_moving_samples"] += target_moving
            c["construction_samples"] += construction
            c["last_state"] = dict(frame=frame, alive=alive, captured=captured, target_alive=target_alive,
                                   visible=visible, legal=legal, entering=entering, moving=moving, detector=detector)
        elif tag == "GX_QA_HIJACK_END" and cases:
            c = cases[-1]
            frame, player, trial, captured, alive, target_alive = map(int, p[1:])
            if c["trial"] == trial:
                c.update(complete=True, end_captured=bool(captured), end_alive=bool(alive), end_target_alive=bool(target_alive))
        elif tag in ("GX_FOOT_AMBUSH_WAIT", "GX_FOOT_HIJACK_SITE", "GX_FOOT_HIJACK_TRACK", "GX_FOOT_HIJACK_DIRECTION", "GX_FOOT_HIJACK_ATTEMPT", "GX_FOOT_HIJACK_EVAL", "GX_FOOT_HIJACK_CANCEL", "GX_FOOT_HIJACK_EXIT", "GX_FOOT_HIJACK_FLANK",
                     "GX_HIJACK_ENTER_RESULT", "GX_HIJACK_ACTUAL"):
            c = actors.get(int(p[3]))
            if not c:
                continue
            if tag == "GX_FOOT_AMBUSH_WAIT":
                c["ambush_waits"] += 1
                continue
            if tag == "GX_FOOT_HIJACK_SITE":
                c["site_orders"] += 1
                continue
            if int(p[4]) != c["target"]:
                continue
            if tag == "GX_FOOT_HIJACK_TRACK":
                c["tracks"] += 1
            elif tag == "GX_FOOT_HIJACK_DIRECTION":
                c["direction_orders"] += 1
                c["direction_max_distance"] = max(c["direction_max_distance"], float(p[8]))
                c["direction_max_age_seconds"] = max(c["direction_max_age_seconds"], int(p[7])/30)
            elif tag == "GX_FOOT_HIJACK_ATTEMPT":
                c["attempts"] += 1
            elif tag == "GX_FOOT_HIJACK_EVAL":
                c["evals"][p[6]] += 1
            elif tag == "GX_FOOT_HIJACK_CANCEL":
                c["cancels"] += 1
            elif tag == "GX_FOOT_HIJACK_FLANK":
                c["flanks"] += 1
            elif tag == "GX_FOOT_HIJACK_EXIT":
                c["enter_exits"] += int(p[5])
            elif tag == "GX_HIJACK_ENTER_RESULT":
                c["engine_results"][p[5] + ":" + p[6]] += 1
            elif c["capture_frame"] is None:
                c["capture_frame"] = int(p[1])
    for c in cases:
        # A claimed success needs the engine's source-linked capture, not an issued order.
        c["actual_capture"] = c["capture_frame"] is not None
        c["success"] = c["actual_capture"] and c.get("end_captured", False)
        c["capture_seconds"] = round((c["capture_frame"]-c["frame"])/30, 2) if c["capture_frame"] is not None else None
        c["closest"] = round(c["closest"], 1) if c["closest"] is not None else None
        if c["success"]:
            reason = "captured"
        elif not c["complete"]:
            reason = "incomplete"
        elif c["actual_capture"]:
            reason = "captured-then-destroyed" if not c["end_target_alive"] else "captured-not-retained"
        elif not c["end_alive"]:
            reason = "hijacker-lost"
        elif not c["end_target_alive"]:
            reason = "target-lost"
        elif not c["attempts"]:
            non_hidden = Counter({k: v for k, v in c["evals"].items() if k != "hidden"})
            reason = "no-order:" + ((non_hidden or c["evals"]).most_common(1)[0][0] if c["evals"] else "no-target-evaluation")
        elif c["cancels"] or c["enter_exits"]:
            reason = "policy-replan"
        elif c["engine_results"]:
            reason = "engine-enter-ended"
        else:
            reason = "chase-timeout"
        c["outcome"] = reason
    return cases


def summary_hijack(cases):
    good = [c for c in cases if c["complete"]]
    lines = ["# Hijacker focused matrix", f"Completed: {len(good)}/{len(cases)}; captured: {sum(c['success'] for c in good)}/{len(good)}.",
             f"Actual ownership changes: {sum(c.get('actual_capture', c['capture_frame'] is not None) for c in good)}/{len(good)}; retained at end: {sum(c['success'] for c in good)}; lost before capture: {sum(not c['end_alive'] and c['capture_frame'] is None for c in good)}.",
             "", "| Movement | Captured | Mean capture s | Main failures |", "|---|---:|---:|---|"]
    for motion in HIJACK_MOTIONS:
        group = [c for c in good if c["motion"] == motion]
        successes = [c["capture_seconds"] for c in group if c["success"]]
        fails = Counter(c["outcome"] for c in group if not c["success"])
        lines.append(f"| {motion} | {len(successes)}/{len(group)} | {statistics.mean(successes):.2f} | {dict(fails)} |" if successes
                     else f"| {motion} | 0/{len(group)} | - | {dict(fails)} |")
    if any(c.get("defense") for c in good):
        lines += ["", "| Detector case | Actual captures | Retained | Lost before capture |", "|---|---:|---:|---:|"]
        for kind, label in enumerate(("Outside real radius", "Detour required", "Close risky capture")):
            group = [c for c in good if c.get("defense", {}).get("kind") == kind]
            lines.append(f"| {label} | {sum(c['capture_frame'] is not None for c in group)}/{len(group)} | {sum(c['success'] for c in group)} | {sum(not c['end_alive'] and c['capture_frame'] is None for c in group)} |")
    lines += ["", "| Trial | Motion | Distance | Side | Result | Attempts | No-target samples | Closest sampled | Capture s | Construction samples |",
              "|---:|---|---:|---:|---|---:|---:|---:|---:|---:|"]
    for c in good:
        lines.append(f"| {c['trial']} | {c['motion']} | {c['distance']} | {c['side']} | {c['outcome']} | {c['attempts']} | {c['cancels']} | {c['closest']} | {c['capture_seconds']} | {c['construction_samples']} |")
    return "\n".join(lines)

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("scenario", choices=["buster", "buster-split", "buster-confirm", "buster-adaptive", "buster-preferred-stage", "bus", "demo", "demo-salvage", "oil", "hijack", "hijack-detector"])
    p.add_argument("--exe", required=True, type=Path)
    p.add_argument("--asset-path", required=True, type=Path)
    p.add_argument("--out", required=True, type=Path)
    p.add_argument("--fixture", default=FIXTURE, type=Path)
    p.add_argument("--frames", type=int)
    p.add_argument("--seed", type=int)
    p.add_argument("--rules", type=int, default=204)
    p.add_argument("--timeout", type=int, default=600)
    p.add_argument("--require-success", action="store_true", help="For demo fixtures, fail unless actual source-linked objectives succeed")
    p.add_argument("--min-capture-rate", type=float, help="Fail hijack matrix if actual capture fraction is below this value (0..1)")
    args = p.parse_args()
    if args.min_capture_rate is not None and (not args.scenario.startswith("hijack") or not 0 <= args.min_capture_rate <= 1):
        p.error("--min-capture-rate requires hijack and a value from 0 to 1")
    out = args.out.resolve()
    if out.exists() and any(out.iterdir()):
        p.error("Use an empty output directory")
    out.mkdir(parents=True, exist_ok=True)
    frames = args.frames or (81100 if args.scenario.startswith("buster") else 5400 if args.scenario.startswith("demo") else 2000 if args.scenario == "oil" else 22050 if args.scenario == "hijack-detector" else 72090 if args.scenario.startswith("hijack") else 3600)
    replay = out / "scenario.rep"
    replay.write_bytes(synthetic(args.fixture.read_bytes(), args.rules, frames, seed=args.seed if args.seed is not None else (31415928 if args.scenario.startswith("demo") else None)))
    log, err = out/"scenario.log", out/"scenario.err"
    exe = args.exe.resolve()
    cmd = [str(exe), "-headless", "-aiTrace", "-aiTraceDamage", "-assetPath", str(args.asset_path.resolve()), "-replay", str(replay)]
    env = {**os.environ, "GENERALSX_QA_SCENARIO": args.scenario}
    start = time.monotonic()
    with log.open("w", encoding="utf8") as stdout, err.open("w", encoding="utf8") as stderr:
        result = subprocess.run(cmd, cwd=exe.parent, stdout=stdout, stderr=stderr, env=env,
                                timeout=args.timeout, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    def read(path):
        return path.read_text(encoding="utf8", errors="replace").splitlines()
    lines = read(log)
    complete, last = completion(iter(lines + read(err)), frames, result.returncode)
    if args.scenario.startswith("hijack"):
        data = parse_hijack(lines)
        defenses = {int(p[3]): {"kind": int(p[4]), "detector": int(p[5]), "position": list(map(float, p[6:8]))}
                    for line in lines if (p := line.split()) and p[0] == "GX_QA_HIJACK_DEFENSE"}
        power = {int(p[3]): [int(p[4]), int(p[5])] for line in lines
                 if (p := line.split()) and p[0] == "GX_QA_HIJACK_DEFENSE_POWER"}
        for case in data:
            if case["trial"] in defenses:
                case["defense"] = defenses[case["trial"]]
                case["defense"]["power"] = power.get(case["trial"], [])
    elif args.scenario == "oil":
        data = parse_oil(lines)
    elif args.scenario.startswith("demo"):
        data = parse_demo(lines)
    else:
        data = parse_buster(lines) if args.scenario.startswith("buster") else parse_bus(lines)
    if args.scenario.startswith("hijack"):
        expected = min(12 if args.scenario == "hijack-detector" else 40, max(0, (frames - 88) // (1830 if args.scenario == "hijack-detector" else 1800)))
        completed = [c for c in data if c["complete"]]
        scenario_complete = bool(completed) and [c["trial"] for c in completed] == list(range(expected)) and all(
            c["samples"] > 0 and (args.scenario != "hijack-detector" or (c.get("defense") and len(c["defense"]["power"]) == 2 and c["defense"]["power"][0] >= c["defense"]["power"][1] > 0)) and (c["motion"] != "construction" or (c["site"] and c["construction_samples"] > 0)) and
            (c["motion"] == "stationary" or c["target_moving_samples"] > 0) for c in completed)
    elif args.scenario.startswith("buster"):
        expected = min(90, max(0, (frames - 88) // 900))
        scenario_complete = bool(data) and sum(c["complete"] for c in data) >= expected
    elif args.scenario.startswith("demo") or args.scenario == "oil":
        scenario_complete = bool(data.get("setup") and data.get("last_state"))
    else:
        scenario_complete = bool(data["phases"]) and (frames < 2600 or any(p["phase"] == "second-combat" for p in data["phases"]))
    manifest = dict(scenario=args.scenario, complete=complete, scenario_complete=scenario_complete, returncode=result.returncode, last_frame=last,
                    rules=args.rules, exe_sha256=sha256(exe), seconds=round(time.monotonic()-start, 1),
                    errors=[x for x in lines if x.startswith("GX_QA_ERROR")], data=data)
    (out/"results.json").write_text(json.dumps(manifest, indent=2), encoding="utf8")
    report = summary_hijack(data) if args.scenario.startswith("hijack") else summary_buster(data) if args.scenario.startswith("buster") else json.dumps(data, indent=2)
    print(report)
    print(f"Completed={complete}, last={last}, wall={manifest['seconds']}s")
    (out/"summary.md").write_text(report+"\n", encoding="utf8")
    capture_gate_failed = (args.min_capture_rate is not None and
                           (not completed or sum(c["success"] for c in completed) / len(completed) < args.min_capture_rate))
    return int(not complete or not scenario_complete or bool(manifest["errors"]) or capture_gate_failed or
               (args.require_success and (args.scenario.startswith("demo") or args.scenario == "oil") and not data["objective_success"]))


if __name__ == "__main__":
    raise SystemExit(main())
