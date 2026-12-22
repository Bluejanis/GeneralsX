#!/usr/bin/env python3
"""Analyze AI playtest logs (money, construction, losses, sorties, raid and regroup events).

Migrates the previous session's value.py, teamval.py, wf.py and late.py metrics
into one parameterized CLI. Use original game data for approximate build-cost
values; unknown costs are reported rather than silently treated as zero.

Usage: python scripts/qa/analyze_ai_match.py match.log [other.log ...]
       --asset-path <installed Zero Hour directory> --minutes 15
"""
import argparse
import collections
import json
import re
import sys
from pathlib import Path

from check_ai_names import ini_entries

FPS = 30
OBJECT = re.compile(r"(?mi)^\s*Object(?:Reskin)?\s+(\w+)\b([^\r\n]*)")
COST = re.compile(r"(?mi)^\s*BuildCost\s*=\s*(\d+)")
KIND = re.compile(r"(?mi)^\s*KindOf\s*=\s*([^\r\n;]+)")


def catalog(asset):
    """Read nominal costs and structure classifications without exporting INIs."""
    objects = {}
    texts = []
    for file in sorted(asset.glob("*.big")):
        texts.extend(ini_entries(file))
    for file in sorted(asset.rglob("*.ini")):
        texts.append(file.read_text(encoding="latin1"))
    for text in texts:
        matches = list(OBJECT.finditer(text))
        for i, match in enumerate(matches):
            data = text[match.end():matches[i + 1].start() if i + 1 < len(matches) else len(text)]
            value = COST.search(data)
            kind = KIND.search(data)
            parent = match[2].strip().split()
            old = objects.get(match[1], objects.get(parent[0], {}) if parent else {})
            objects[match[1]] = {
                "cost": int(value[1]) if value else old.get("cost"),
                "structure": "STRUCTURE" in kind[1].split() if kind else old.get("structure", False),
            }
    return objects


def analyze(lines, objects, cutoff=None):
    players = collections.defaultdict(collections.Counter)
    kills = collections.defaultdict(collections.Counter)
    losses = collections.defaultdict(collections.Counter)
    orders = collections.defaultdict(collections.Counter)
    built = collections.defaultdict(collections.Counter)
    unknown_costs = collections.Counter()
    last_frame = 0
    first_frame = None
    for line in lines:
        p = line.split()
        if len(p) < 3 or not p[0].startswith("GX_") or not p[1].isdigit() or not p[2].lstrip("-").isdigit():
            continue
        event, frame, player = p[0], int(p[1]), int(p[2])
        if event == "GX_SOURCE":  # This event uses a different field layout.
            continue
        if cutoff is not None and frame > cutoff:
            continue
        last_frame = max(frame, last_frame)
        first_frame = frame if first_frame is None else min(first_frame, frame)
        counts = players[player]
        counts[event] += 1
        if event == "GX_DEATH" and len(p) == 7 and p[5].lstrip("-").isdigit():
            killer, name = int(p[5]), p[6]
            cost = objects.get(name, {}).get("cost")
            losses[player][name] += 1
            if cost is None:
                unknown_costs[name] += 1
            else:
                counts["nominal_value_lost"] += cost
            if killer >= 0 and killer != player:
                kills[killer][name] += 1
                if cost is not None:
                    players[killer]["nominal_value_destroyed"] += cost
                if objects.get(name, {}).get("structure"):
                    players[killer]["structures_destroyed"] += 1
        elif event == "GX_ECON" and len(p) >= 4 and p[3].isdigit():
            cash = int(p[3])
            counts["cash_samples"] += 1
            counts["cash_sum"] += cash
            counts["last_cash"] = cash
        elif event == "GX_DEPOSIT" and len(p) >= 4 and p[3].isdigit():
            counts["deposits"] += int(p[3])
        elif event == "GX_BUILT" and len(p) >= 7:
            built[player][p[6]] += 1
        elif event == "GX_ORDER" and len(p) >= 6 and p[5].isdigit():
            orders[player][p[4]] += 1
            counts["sortie_jets_ordered"] += int(p[5])
    result = {}
    for player, counts in sorted(players.items()):
        stats = dict(counts)
        if counts["cash_samples"]:
            stats["mean_cash"] = round(counts["cash_sum"] / counts["cash_samples"], 1)
        result[str(player)] = {
            **stats, "kills_by_type": dict(kills[player]), "losses_by_type": dict(losses[player]),
            "construction_by_type": dict(built[player]), "sorties_by_target": dict(orders[player]),
        }
    return {"first_frame": first_frame, "last_frame": last_frame, "players": result,
            "unknown_costs": dict(unknown_costs)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", type=Path, nargs="+")
    parser.add_argument("--asset-path", type=Path, required=True)
    parser.add_argument("--minutes", type=float)
    args = parser.parse_args()
    objects = catalog(args.asset_path)
    if not objects:
        parser.error("No objects found in game data")
    reports = {}
    for path in args.logs:
        with path.open(encoding="utf8", errors="replace") as log:
            reports[str(path)] = analyze(log, objects, int(args.minutes * 60 * FPS) if args.minutes is not None else None)
    print(json.dumps(reports, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
