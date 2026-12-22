"""Regression tests for the installed-data AI identifier checker."""
import struct
import tempfile
import unittest
from pathlib import Path

from check_ai_names import definitions, references, validate


class IdentifierTest(unittest.TestCase):
    def test_reads_big_and_loose_definitions(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            name = b"Data\\INI\\Object\\units.ini\0"
            content = b"Object TestTank\nEnd\nUpgrade Upgrade_Real\nEnd\n"
            offset = 16 + 8 + len(name)
            data = b"BIGF" + struct.pack(">III", offset + len(content), 1, offset)
            data += struct.pack(">II", offset, len(content)) + name + content
            (root / "fixture.big").write_bytes(data)
            (root / "loose.ini").write_text("Object ExtraTank\nEnd\n", encoding="utf8")
            self.assertEqual(definitions([root]), ({"TestTank", "ExtraTank"}, {"Upgrade_Real"}))

    def test_checks_conditional_suffixes_and_prefixed_upgrade_names(self):
        source = """
        queueRushUnit(side.startsWith("GLA") ? "VehicleTechnical" : "TankGattling");
        const char *upgrades[] = { "Chem_Upgrade_GLAAnthraxGamma" };
        // findTemplate("Commented");
        auto p = TheThingFactory->findTemplate("Missing");
        auto b = strstr(name.str(), "Helix");
        """
        result = {(kind, name) for kind, name, _ in references(source)}
        self.assertEqual(result, {
            ("suffix", "VehicleTechnical"), ("suffix", "TankGattling"),
            ("upgrade", "Chem_Upgrade_GLAAnthraxGamma"), ("exact", "Missing"),
            ("part", "Helix"),
        })

    def test_typo_is_not_silently_accepted(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "Example.cpp").write_text('buildUpgrade("Upgrade_Misspelled");')
            count, errors = validate(root, set(), {"Upgrade_Real"})
            self.assertGreaterEqual(count, 1)
            self.assertTrue(all("Upgrade_Misspelled" in error for error in errors))
            self.assertTrue(errors)


if __name__ == "__main__":
    unittest.main()
