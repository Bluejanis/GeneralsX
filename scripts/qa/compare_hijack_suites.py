"""Compare actual opening-Hijacker results across paired synthetic replay suites.

Use candidate cases as the cohort; permit extra baseline cases, but reject
missing/duplicate pairs or unequal frame horizons. Never count an enter order
as a capture or silently exclude a failed game. No game starts here.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path

from run_ai_1v1 import expected_frame


def index(manifests):
    cases = {}
    for manifest in manifests:
        if not manifest.get("mode", "").startswith("synthetic"):
            raise ValueError("Only synthetic game suites can be paired")
        for case in manifest["cases"]:
            key = (case["source_sha256"], case["seed"])
            if key in cases:
                raise ValueError(f"Duplicate fixture/seed: {key}")
            cases[key] = case
    return cases


def metrics(case):
    players = case["report"]["players"].values()
    fields = ("foot_hijack_start", "foot_hijack_dozers", "foot_hijack_losses",
              "foot_hijack_attempt", "foot_hijack_direction_orders", "foot_hijack_flank_orders",
              "foot_hijack_detour_orders", "foot_hijack_risk_orders", "foot_hijack_fresh_site_orders")
    sums = {field: sum(int(p.get(field, 0)) for p in players) for field in fields}
    # Older manifests have no capture/death linkage. Refresh raw logs rather
    # than silently treating a missing result as zero losses.
    for field in ("foot_hijack_dozers_destroyed_after_capture", "foot_hijack_dozers_no_death_recorded"):
        sums[field] = None if any(p.get("foot_hijack_dozers", 0) and field not in p for p in players) else sum(int(p.get(field, 0)) for p in players)
    return sums


def compare(baseline, candidate, expected=None, require_walking=False):
    base, cand = index(baseline), index(candidate)
    if not cand or (expected is not None and len(cand) != expected):
        raise ValueError(f"Expected {expected} pairs, found {len(cand)}")
    rows = []
    for key, after in cand.items():
        before = base.get(key)
        if before is None or not before["complete"] or not after["complete"]:
            raise ValueError(f"Missing or incomplete pair: {after['fixture']}")
        if before.get("requested_frame", before["report"]["last_frame"]) != after.get("requested_frame", after["report"]["last_frame"]):
            raise ValueError(f"Frame horizons differ: {after['fixture']}")
        b, a = metrics(before), metrics(after)
        if require_walking and (not b["foot_hijack_start"] or not a["foot_hijack_start"]):
            raise ValueError(f"Walking opening not activated for both rules: {after['fixture']}")
        rows.append(dict(fixture=after["fixture"], seed=after["seed"], baseline=b, candidate=a))
    return rows


def summary(rows):
    def count(which, field, games=False):
        values = [r[which][field] for r in rows]
        return "-" if any(v is None for v in values) else sum(v > 0 if games else v for v in values)
    out = ["# Paired opening Hijacker results", "", f"Completed pairs: {len(rows)}.", "",
           "| Metric | Baseline | Candidate |", "|---|---:|---:|"]
    for label, field, games in [("Games with walking opening", "foot_hijack_start", True),
                                ("Games with actual Dozer capture", "foot_hijack_dozers", True),
                                ("Actual Dozer captures", "foot_hijack_dozers", False),
                                ("Captured Dozers subsequently destroyed", "foot_hijack_dozers_destroyed_after_capture", False),
                                ("Captured Dozers with no death recorded", "foot_hijack_dozers_no_death_recorded", False),
                                ("Opening Hijacker losses", "foot_hijack_losses", False),
                                ("Enter orders", "foot_hijack_attempt", False),
                                ("Directional search orders", "foot_hijack_direction_orders", False),
                                ("Alternate approach orders", "foot_hijack_flank_orders", False),
                                ("Detector detour orders", "foot_hijack_detour_orders", False),
                                ("Close-risk capture orders", "foot_hijack_risk_orders", False),
                                ("Active construction orders", "foot_hijack_fresh_site_orders", False)]:
        out.append(f"| {label} | {count('baseline', field, games)} | {count('candidate', field, games)} |")
    gained = sum(not r["baseline"]["foot_hijack_dozers"] and bool(r["candidate"]["foot_hijack_dozers"]) for r in rows)
    lost = sum(bool(r["baseline"]["foot_hijack_dozers"]) and not r["candidate"]["foot_hijack_dozers"] for r in rows)
    out += ["", f"Paired gains: {gained}; paired losses: {lost}.", "",
            "| Case | Starts B/C | Captures B/C | Losses B/C | Direction/alternate C |", "|---|---:|---:|---:|---:|"]
    for r in rows:
        b,a=r["baseline"],r["candidate"]
        out.append(f"| {r['fixture']} | {b['foot_hijack_start']}/{a['foot_hijack_start']} | "
                   f"{b['foot_hijack_dozers']}/{a['foot_hijack_dozers']} | {b['foot_hijack_losses']}/{a['foot_hijack_losses']} | "
                   f"{a['foot_hijack_direction_orders']}/{a['foot_hijack_flank_orders']} |")
    return "\n".join(out)+"\n"


def read_manifest(path):
    path=path/"results.json" if path.is_dir() else path
    manifest=json.loads(path.read_text(encoding="utf8"))
    # The last emitted trace timestamp can differ by a frame even when both
    # games completed the same requested replay horizon. Verify the actual
    # saved replay footer for older manifests, rather than equating logging
    # cadence with the duration of the game.
    for case in manifest["cases"]:
        if "requested_frame" not in case and "log" in case:
            replay=path.parent/Path(case["log"]).with_suffix(".rep")
            if replay.is_file():
                case["requested_frame"]=expected_frame(replay.read_bytes())
    return manifest


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline", nargs="+", type=Path, required=True)
    parser.add_argument("--candidate", nargs="+", type=Path, required=True)
    parser.add_argument("--expected", type=int)
    parser.add_argument("--require-walking", action="store_true")
    parser.add_argument("--out", type=Path)
    args=parser.parse_args()
    def read(paths):
        return [read_manifest(p) for p in paths]
    try:
        result=summary(compare(read(args.baseline), read(args.candidate), args.expected, args.require_walking))
    except ValueError as exc:
        parser.error(str(exc))
    print(result, end="")
    if args.out:
        args.out.write_text(result, encoding="utf8")


if __name__ == "__main__":
    main()
