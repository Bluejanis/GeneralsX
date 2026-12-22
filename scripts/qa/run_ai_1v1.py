#!/usr/bin/env python3
"""Run matched AI-only Tournament Desert replays; no human seat or orders.

Prepare without launching the game:
  python scripts/qa/run_ai_1v1.py --out logs/raid-flanks --prepare-only
Run sequentially on a dedicated playtest machine:
  python scripts/qa/run_ai_1v1.py --out logs/raid-flanks --exe <exe> --asset-path <ZH>
Rules 200 (candidate), 203 (experimental safe flank) use identical seeds. Rule 202 is the reserve-jet experiment; historical rules remain selectable.
"""
import argparse
import json
import re
import struct
import subprocess
import sys
from pathlib import Path

from ai_match import CRC_RECORD, with_rules, table

HERE = Path(__file__).resolve().parent
FIXTURES = HERE / "bench/1v1"
DEFAULT_SEEDS = (15975976, 27182818, 31415926)
RULES = (200, 203)


def make_case(data, seed, rules):
    replay = with_rules(data, rules)
    replay, count = re.subn(rb"SD=\d+;", b"SD=%d;" % seed, replay, count=1)
    if count != 1:
        raise ValueError("Missing replay seed")
    return replay


def expected_frame(data):
    marker = struct.pack("<I", CRC_RECORD)
    if data[-15:-11] != marker:
        raise ValueError("Fixture does not end in a checksum marker")
    return struct.unpack("<I", data[-19:-15])[0]


def last_trace_frame(lines):
    result = 0
    for line in lines:
        fields = line.split()
        if len(fields) > 2 and fields[0].startswith("GX_") and fields[0] != "GX_SOURCE" and fields[1].isdigit():
            result = max(result, int(fields[1]))
    return result


def completion(lines, expected, returncode):
    last = 0
    actual = None
    no_crc = False
    mismatch = False
    for line in lines:
        fields = line.split()
        if len(fields) > 2 and fields[0].startswith("GX_") and fields[0] != "GX_SOURCE" and fields[1].isdigit():
            last = max(last, int(fields[1]))
        footer = re.search(r"Elapsed Time:.*Game Time: (\d+):(\d+)/", line)
        if footer:
            actual = 30 * (int(footer.group(1)) * 60 + int(footer.group(2)))
        no_crc |= "Replay finished without comparing any CRC" in line or "REPLAY_CRC_NOT_VERIFIED" in line
        mismatch |= "REPLAY_CRC_MISMATCH" in line or "CRC MISMATCH" in line
    # Synthetic replays intentionally compare no recorded checksums, but must
    # reach their requested simulation time without an actual CRC mismatch.
    finished = actual is not None and abs(actual - expected) <= 60
    return bool(finished and last >= expected - 300 and not mismatch and
                (returncode == 0 or (returncode == 1 and no_crc))), last


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--exe", type=Path)
    parser.add_argument("--asset-path", type=Path)
    parser.add_argument("--prepare-only", action="store_true")
    parser.add_argument("--seeds", nargs="+", type=int, default=DEFAULT_SEEDS)
    parser.add_argument("--rules", nargs="+", type=int, default=RULES)
    parser.add_argument("--timeout", type=int, default=300)
    args = parser.parse_args()
    if not args.prepare_only and not (args.exe and args.asset_path):
        parser.error("--exe and --asset-path are required unless using --prepare-only")
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    results = []
    for fixture in sorted(FIXTURES.glob("*.rep")):
        source = fixture.read_bytes()
        target_frame = expected_frame(source)
        for seed in args.seeds:
            for rules in args.rules:
                case = f"{fixture.stem}-{seed}-gx{rules}"
                path = out / (case + ".rep")
                path.write_bytes(make_case(source, seed, rules))
                if args.prepare_only:
                    print(f"Prepared {path.name} ({target_frame} frames)")
                    continue
                log = out / (case + ".log")
                exe = args.exe.resolve()
                try:
                    with log.open("w", encoding="utf8") as output:
                        process = subprocess.run([str(exe), "-headless", "-aiTrace", "-assetPath",
                                                  str(args.asset_path.resolve()), "-replay", str(path)],
                                                 cwd=exe.parent, stdout=output, stderr=subprocess.STDOUT,
                                                 timeout=args.timeout, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0), check=False)
                    lines = log.read_text(encoding="utf8", errors="replace").splitlines()
                    complete, reached = completion(lines, target_frame, process.returncode)
                    columns, rows = table(lines)
                    result = {"case": case, "complete": complete, "last_frame": reached,
                              "expected_frame": target_frame, "returncode": process.returncode,
                              "players": {player: dict(zip(columns, row)) for player, row in rows.items()}}
                except subprocess.TimeoutExpired:
                    result = {"case": case, "complete": False, "error": "timed out"}
                results.append(result)
                print(json.dumps(result), flush=True)
                (out / "results.json").write_text(json.dumps(results, indent=2), encoding="utf8")
    if not args.prepare_only and not results:
        parser.error("No benchmark fixtures found")
    return int(any(not result["complete"] for result in results))


if __name__ == "__main__":
    sys.exit(main())
