#!/usr/bin/env python3
"""Validate hard-coded AI object, unit suffix/substring and upgrade names.

Usage: python scripts/qa/check_ai_names.py --asset-path <Zero Hour install>
Reads installed BIG archives and loose INI files; no game assets are copied.
"""
import argparse
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
AI = ROOT / "GeneralsMD/Code/GameEngine/Source/GameLogic/AI"
DEFINITION = re.compile(r"^\s*(Object(?:Reskin)?|Upgrade)\s+(\w+)\b", re.M | re.I)
STRING = re.compile(r'"([A-Za-z0-9_]+)"')
# Retain references required for deterministic playback of older rules.
LEGACY = {
    "AIPlayerAdaptiveEconomy.cpp": {
        "Upgrade_AirForceLaserMissiles", "Upgrade_AmericaStealthComanche",
        "Upgrade_GLAAnthraxGamma", "Upgrade_GLADemolitions",
    },
    "AIPlayerRush.cpp": {"VehicleGattlingTank"},
    # Science classifier and mod spelling, not stock object identifiers.
    "AIPlayer.cpp": {"paradrop"},
    "AIPlayerRaptorTargeting.cpp": {"Battlemaster"},
}


def ini_entries(path):
    with path.open("rb") as file:
        header = file.read(16)
        if header[:4] not in (b"BIGF", b"BIG4"):
            raise ValueError(f"Not a BIG archive: {path}")
        count = struct.unpack_from(">I", header, 8)[0]
        for _ in range(count):
            offset, size = struct.unpack(">II", file.read(8))
            name = bytearray()
            while (char := file.read(1)) != b"\0":
                if not char:
                    raise ValueError(f"Truncated directory: {path}")
                name.extend(char)
            if name.lower().endswith(b".ini"):
                position = file.tell()
                file.seek(offset)
                yield file.read(size).decode("latin1")
                file.seek(position)


def definitions(asset_paths):
    objects, upgrades = set(), set()
    for root in asset_paths:
        for path in sorted(root.iterdir()):
            if path.is_file() and path.suffix.lower() == ".big":
                for text in ini_entries(path):
                    for kind, name in DEFINITION.findall(text):
                        (upgrades if kind.lower() == "upgrade" else objects).add(name)
        for path in root.rglob("*.ini"):
            if path.is_file():
                for kind, name in DEFINITION.findall(path.read_text(encoding="latin1")):
                    (upgrades if kind.lower() == "upgrade" else objects).add(name)
    return objects, upgrades


def call_arguments(source, name):
    """Yield balanced C++ parenthesized arguments and source line numbers."""
    for match in re.finditer(r"\b" + name + r"\s*\(", source):
        depth = 1
        start = match.end()
        for token in re.finditer(r'"(?:\\.|[^"\\])*"|[()]', source[start:]):
            if token[0] == "(":
                depth += 1
            elif token[0] == ")":
                depth -= 1
                if not depth:
                    yield source[start:start + token.start()], source[:match.start()].count("\n") + 1
                    break


def references(source):
    # Remove comments (including quoted example names); preserve line numbers.
    source = re.sub(r"/\*.*?\*/|//[^\n]*", lambda m: "\n" * m[0].count("\n"), source, flags=re.S)
    for match in STRING.finditer(source):
        name = match[1]
        if re.match(r"(?:[A-Za-z0-9]+_)?Upgrade_", name):
            yield "upgrade", name, source[:match.start()].count("\n") + 1
    for name, kind in (("findTemplate", "exact"), ("queueRushUnit", "suffix"), ("buildableUnit", "part"), ("findUpgrade", "upgrade"), ("buildUpgrade", "upgrade")):
        for args, line in call_arguments(source, name):
            # Exclude side names in the conditional selecting a unit suffix.
            args = re.sub(r'startsWith\("[^"]+"\)', "", args)
            if kind == "part":
                args = args.split(",", 1)[0]
            for literal in STRING.findall(args):
                yield kind, literal, line
    for match in re.finditer(r'getTemplate\(\)->getName\(\)\s*[!=]=\s*"([A-Za-z0-9_]+)"', source):
        yield "exact", match[1], source[:match.start()].count("\n") + 1
    # Unit classification in the AI commonly uses name fragments via these functions.
    for function in ("strstr", "named"):
        for args, line in call_arguments(source, function):
            match = re.search(r',\s*"([A-Za-z0-9_]+)"\s*$', args)
            if match:
                yield "part", match[1], line
    # The Technical raid has a data table for buildableUnit(parts[k]).
    for match in re.finditer(r'\bparts\s*\[\s*\d*\s*\]\s*=\s*\{([^}]+)\}', source):
        for name in STRING.findall(match[1]):
            yield "part", name, source[:match.start()].count("\n") + 1


def validate(ai, objects, upgrades):
    errors = []
    count = 0
    for path in sorted([*ai.glob("*.cpp"), *ai.glob("*.h")]):
        for kind, name, line in references(path.read_text(encoding="utf-8", errors="replace")):
            count += 1
            if name in LEGACY.get(path.name, set()):
                continue
            valid = (name in upgrades if kind == "upgrade" else
                     name in objects if kind == "exact" else
                     any(obj.endswith(name) for obj in objects) if kind == "suffix" else
                     any(name in obj for obj in objects))
            if not valid:
                errors.append(f"{path.name}:{line}: unknown {kind} {name}")
    return count, errors


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--asset-path", type=Path, action="append", required=True)
    parser.add_argument("--ai-source", type=Path, default=AI)
    args = parser.parse_args()
    objects, upgrades = definitions(args.asset_path)
    if not objects or not upgrades:
        parser.error("No object or upgrade definitions found in the supplied game data")
    count, errors = validate(args.ai_source, objects, upgrades)
    print(f"Checked {count} references (including explicitly exempted legacy names) against {len(objects)} objects and {len(upgrades)} upgrades.")
    for error in errors:
        print(error, file=sys.stderr)
    return bool(errors)


if __name__ == "__main__":
    sys.exit(main())
