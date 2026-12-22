"""Run deterministic Zero Hour replay comparisons and generate small evidence reports.

Synthetic AI-only cases are not replay-CRC verification. Recorded cases are
never rewritten and must pass the engine CRC check. Runs are sequential.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import time

from ai_match import make_replay, with_rules, without_cheats
from ai_trace_report import FOCUS, load_report, markdown
from run_ai_1v1 import expected_frame, completion


def sha256(path):
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()


def synthetic(data, rules, frames=None, from_human=False, seed=None):
    if from_human:
        if frames is None:
            raise ValueError("--from-human requires --frames")
        data = make_replay(data, frames)
    else:
        old = expected_frame(data)
        if frames is not None:
            if frames < 300:
                raise ValueError("Use at least 300 frames (10 seconds)")
            # Fixtures end in two 19-byte CRC placeholder records.
            if struct.unpack_from("<I", data, len(data) - 38)[0] != old - 10:
                raise ValueError("Not a synthetic two-marker fixture; use --from-human")
            replay = bytearray(data)
            struct.pack_into("<I", replay, len(replay) - 38, frames - 10)
            struct.pack_into("<I", replay, len(replay) - 19, frames)
            data = bytes(replay)
    result = with_rules(data, rules)
    if seed is not None:
        if not 0 <= seed <= 0xffffffff:
            raise ValueError("Seed must be an unsigned 32-bit integer")
        result, count = re.subn(rb"SD=\d+;", b"SD=%d;" % seed, result, count=1)
        if count != 1:
            raise ValueError("Missing replay seed")
    if not re.search(rb"GX=%d;" % rules, result):
        raise ValueError("Missing GX rules in replay")
    return result


def verify_recorded(lines, returncode):
    verified, invalid = False, False
    for line in lines:
        match = re.search(r"REPLAY_CRC_VERIFIED comparisons=(\d+)", line)
        verified |= match is not None and int(match.group(1)) > 0
        invalid |= "REPLAY_CRC_MISMATCH" in line or "REPLAY_CRC_NOT_VERIFIED" in line
    return returncode == 0 and verified and not invalid


# Read by the game only when it plays a replay back; see GameLogic::startNewGame.
PLAYER_RULES_ENV = "GX_QA_PLAYER_RULES"
PLAYER_RULES = re.compile(r"\d+=\d+(,\d+=\d+)*")


def run_case(exe, assets, replay, output, damage, timeout, recorded, env=None):
    log = Path(str(output) + ".log")
    err = Path(str(output) + ".err")
    command = [str(exe), "-headless", "-aiTrace"]
    if damage:
        command.append("-aiTraceDamage")
    command.extend(["-assetPath", str(assets), "-replay", str(replay)])
    start = time.monotonic()
    try:
        with log.open("w", encoding="utf8") as stdout, err.open("w", encoding="utf8") as stderr:
            run = subprocess.run(command, cwd=exe.parent, stdout=stdout, stderr=stderr, timeout=timeout,
                                 creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0), check=False, env=env)
        # Completion uses only footer/CRC events and the last timestamp.
        def lines():
            for path in (log, err):
                with path.open(encoding="utf8", errors="replace") as stream:
                    yield from stream
        report = load_report(log, 5)
        if recorded:
            complete = verify_recorded(lines(), run.returncode)
        else:
            complete, _ = completion(lines(), expected_frame(replay.read_bytes()), run.returncode)
        comparisons = 0
        with err.open(encoding="utf8", errors="replace") as stream:
            for line in stream:
                match = re.search(r"REPLAY_CRC_VERIFIED comparisons=(\d+)", line)
                if match:
                    comparisons = int(match.group(1))
        return {"complete": complete, "returncode": run.returncode, "crc_comparisons": comparisons,
                "seconds": round(time.monotonic()-start, 1),
                "log": log.name, "stderr": err.name, "raw_bytes": log.stat().st_size,
                "replay_sha256": sha256(replay), "report": report}
    except subprocess.TimeoutExpired:
        return {"complete": False, "error": "timeout", "log": log.name, "stderr": err.name}


def write_summary(out, manifest, focus):
    (out / "results.json").write_text(json.dumps(manifest, indent=2), encoding="utf8")
    rows = ["# Zero Hour AI suite", "", f"Executable SHA-256: `{manifest['exe_sha256']}`",
            f"Mode: {manifest['mode']}; detailed damage: {manifest['damage']}.",
            "", "| Case | Rules | Status | Simulated | Wall seconds | Raw bytes | CRC comparisons |", "|---|---:|---|---:|---:|---:|---:|"]
    baselines = {}
    for case in manifest["cases"]:
        report = case.get("report", {})
        rows.append(f"| {case['fixture']} | {case['rules']} | {'PASS' if case['complete'] else 'FAIL'} | "
                    f"{report.get('duration','-')} | {case.get('seconds','-')} | {case.get('raw_bytes','-'):,} | {case.get('crc_comparisons', '-')} |"
                    if "raw_bytes" in case else f"| {case['fixture']} | {case['rules']} | FAIL | - | - | - | - |")
    for case in manifest["cases"]:
        if not case["complete"]:
            continue
        report = case["report"]
        base = baselines.setdefault(case["fixture"], report)
        rows.extend(["", f"## {case['fixture']} / rules {case['rules']}", "",
                     markdown(report, focus, None if base is report else base)])
    (out / "summary.md").write_text("\n".join(rows) + "\n", encoding="utf8")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("fixtures", type=Path, nargs="*")
    p.add_argument("--exe", type=Path)
    p.add_argument("--asset-path", type=Path)
    p.add_argument("--refresh", action="store_true", help="Recompute reports from an existing suite, without starting a game")
    p.add_argument("--out", required=True, type=Path)
    p.add_argument("--rules", nargs="+", type=int)
    p.add_argument("--seeds", nargs="+", type=int, help="Override fixture seed(s) for reproducible paired AI-only tests")
    p.add_argument("--frames", type=int)
    p.add_argument("--from-human", action="store_true")
    p.add_argument("--recorded", action="store_true")
    p.add_argument("--trace-damage", action="store_true")
    p.add_argument("--focus", choices=FOCUS, default="overview")
    p.add_argument("--timeout", type=int, default=600)
    p.add_argument("--player-rules", help="Mixed games: other rules for single AI players, e.g. 2=236,4=236 "
                   "(player index as in the GX traces; the others follow --rules)")
    p.add_argument("--no-cheats", help="AIs that play without cheats, by player index as in the GX traces, e.g. 3,5")
    args = p.parse_args()
    if args.refresh:
        if args.fixtures or args.exe or args.asset_path or args.rules or args.seeds or args.frames or args.recorded or args.from_human:
            p.error("--refresh needs only --out and optionally --focus")
        out = args.out.resolve()
        manifest = json.loads((out / "results.json").read_text(encoding="utf8"))
        for item in manifest["cases"]:
            if "report" not in item:
                continue
            log = out / item["log"]
            item["report"] = load_report(log, 5)
            err = out / item["stderr"]
            item["crc_comparisons"] = 0
            if err.is_file():
                with err.open(encoding="utf8", errors="replace") as stream:
                    for line in stream:
                        match = re.search(r"REPLAY_CRC_VERIFIED comparisons=(\d+)", line)
                        if match:
                            item["crc_comparisons"] = int(match.group(1))
        write_summary(out, manifest, args.focus)
        print(f"Refreshed {out / 'summary.md'}")
        return 0
    if not (args.exe and args.asset_path and args.fixtures):
        p.error("--exe, --asset-path and replay fixtures are required to run games")
    if args.recorded and (args.rules or args.seeds or args.frames or args.from_human):
        p.error("--recorded cannot change frames, seats, seed or rules")
    if args.seeds and any(not 0 <= seed <= 0xffffffff for seed in args.seeds):
        p.error("Seeds must be unsigned 32-bit integers")
    if not args.recorded and not args.rules:
        p.error("Synthetic cases require explicit --rules, baseline first")
    player_rules = args.player_rules or os.environ.get(PLAYER_RULES_ENV)
    if player_rules and (args.recorded or not PLAYER_RULES.fullmatch(player_rules)):
        p.error("--player-rules needs synthetic cases and the form 2=236,4=236")
    no_cheats = [int(player) for player in args.no_cheats.split(",")] if args.no_cheats else []
    if args.no_cheats and (args.recorded or not re.fullmatch(r"\d+(,\d+)*", args.no_cheats)):
        p.error("--no-cheats needs synthetic cases and the form 3,5")
    env = dict(os.environ)
    env.pop(PLAYER_RULES_ENV, None)
    if player_rules:
        env[PLAYER_RULES_ENV] = player_rules
    if args.from_human and (args.frames is None or args.frames < 300):
        p.error("--from-human requires --frames >= 300")
    exe, assets, out = args.exe.resolve(), args.asset_path.resolve(), args.out.resolve()
    if out.exists() and any(out.iterdir()):
        p.error("Use an empty output directory to avoid overwriting earlier evidence")
    out.mkdir(parents=True, exist_ok=True)
    manifest = {"exe": str(exe), "exe_sha256": sha256(exe), "assets": str(assets),
                "stage_big_sha256": {p.name: sha256(p) for p in sorted(exe.parent.glob("*.big"))},
                "stage_scripts_sha256": {p.name: sha256(p) for p in sorted((exe.parent / "Data/Scripts").glob("*")) if p.is_file()},
                "asset_big_files": {p.name: {"size": p.stat().st_size, "mtime_ns": p.stat().st_mtime_ns}
                                    for p in sorted(assets.glob("*.big"))},
                "mode": "recorded CRC" if args.recorded else "synthetic (no recorded CRC expected)",
                "damage": args.trace_damage, "player_rules": player_rules, "no_cheats": no_cheats, "cases": []}
    for n, fixture in enumerate(args.fixtures, 1):
        source = fixture.read_bytes()
        for seed in args.seeds or [None]:
            case = f"{n:02d}-{fixture.stem}" + (f"-seed{seed}" if seed is not None else "")
            for rules in [None] if args.recorded else args.rules:
                name = case + (f"-gx{rules}" if rules is not None else "")
                target = out / (name + ".rep")
                replay = source if args.recorded else synthetic(source, rules, args.frames, args.from_human, seed)
                target.write_bytes(without_cheats(replay, no_cheats) if no_cheats else replay)
                print(f"Running {name}", flush=True)
                item = run_case(exe, assets, target, out / name, args.trace_damage, args.timeout, args.recorded, env)
                item.update(fixture=case, rules=rules, seed=seed, source_sha256=sha256(fixture),
                            requested_frame=None if args.recorded else expected_frame(target.read_bytes()))
                manifest["cases"].append(item)
                write_summary(out, manifest, args.focus)
                print(f"{name}: {'PASS' if item['complete'] else 'FAIL'} ({item.get('seconds', '-')}s)", flush=True)
    return int(any(not item["complete"] for item in manifest["cases"]))


if __name__ == "__main__":
    sys.exit(main())
