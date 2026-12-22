import unittest
from run_ai_focused import parse_buster, parse_bus, parse_demo, summary_buster


class FocusedScenarioTests(unittest.TestCase):
    def test_two_release_orders_and_duplicate_empty_buster(self):
        rows = [
            "GX_QA_CASE 90 3 0 39 500 0 149 2 1 72",
            "GX_BUSTER_LEAD 180 3 155 149 997 1881 398",
            "GX_BUSTER_FOLLOW 219 3 156 149 219",
            "GX_BUSTER_FOLLOW 252 3 157 149 252",
            "GX_DAMAGE 279 3 155 2 149 AirF_AmericaJetStealthFighter GLATunnelNetwork 28 100 100 100 0 900 1000",
            "GX_DAMAGE 290 3 156 2 149 AirF_AmericaJetRaptor GLATunnelNetwork 27 125 125 125 0 775 1000",
            "GX_BUSTER_EJECTED 339 3 149 155 150",
            "GX_BUSTER_EJECTED 339 3 149 155 151",
            "GX_BUSTER_CARGO 339 3 149 155 2 2",
            "GX_BUSTER_CARGO 343 3 149 155 0 0",
            "GX_DAMAGE 350 3 157 2 150 AirF_AmericaJetRaptor GLATankScorpion 27 125 125 125 0 145 370",
            "GX_DAMAGE 352 3 157 2 151 AirF_AmericaJetRaptor GLATankScorpion 27 125 125 125 0 145 370",
            "GX_QA_END 988 3 0 0",
        ]
        c = parse_buster(rows)[0]
        self.assertEqual(c["actual_order_frames"], 39)
        self.assertEqual(c["actual_second_order_frames"], 72)
        self.assertEqual(c["actual_cargo"], 2)
        self.assertEqual(c["impact_delay_frames"], 11)
        self.assertEqual(c["first_ejected_damage_frames"], 11)
        self.assertTrue(c["all_ejected_hit"])
        self.assertEqual(c["escorts"][1]["first_damage_frame"], 350)
        self.assertIn("1/1", summary_buster([c]))

    def test_bus_reclaim_distinguishes_empty_and_reload(self):
        rows = [
            "GX_QA_BUS 90 2 sniped 149",
            "GX_QA_BUS 150 2 reclaimed 149",
            "GX_BUS_BOARD 160 2 151 Slth_GLAInfantryTunnelDefender 149",
            "GX_BUS_OCCUPANCY 180 2 149 4 3",
            "GX_BUS_OCCUPANCY 240 2 149 7 0",
            "GX_BUS_TARGET 250 2 149 123 AirF_AmericaVehicleHumvee 7",
        ]
        report = parse_bus(rows)
        self.assertEqual(report["phases"][0]["peak_aboard"], 0)
        self.assertEqual(report["phases"][1]["peak_aboard"], 7)
        self.assertEqual(report["phases"][1]["first_four_seconds"], 1)
        self.assertEqual(report["mobile_targets"][0]["aboard"], 7)

    def test_demo_source_linked_salvage_and_actual_continuation(self):
        d = parse_demo(["GX_QA_DEMO_SETUP 90 2 149 154 155 156 157 4",
                        "GX_RAID_SPLIT_PLAN 600 2 149 154 2 2",
                        "GX_RAID_SPLIT_CONTINUE 700 2 149 154 2",
                        "GX_SALVAGE_ACTUAL 800 2 149 177 0 1",
                        "GX_SALVAGE_ACTUAL 801 2 150 178 0 1",
                        "GX_DEATH 900 3 154 152 2 AirF_AmericaPowerPlant",
                        "GX_QA_DEMO_STATE 1000 2 149 1 2 0 1 1"])
        self.assertEqual(d["confirmed_continuations"][0][-1], 2)
        self.assertEqual(len(d["actual_salvages"]), 1)
        self.assertEqual(len(d["target_deaths"]), 1)
        self.assertEqual(d["max_weapon_level"], 1)
        self.assertFalse(d["objective_success"])

    def test_demo_salvage_requires_two_source_linked_kills_and_weapon_upgrades(self):
        rows = ["GX_QA_DEMO_SETUP 90 2 149 0 0 156 157 0",
                "GX_DEATH 300 3 156 149 2 Tank_ChinaVehicleSupplyTruck",
                "GX_DEATH 400 3 157 149 2 Tank_ChinaVehicleSupplyTruck",
                "GX_SALVAGE_ACTUAL 330 2 149 177 0 1",
                "GX_SALVAGE_ACTUAL 430 2 149 178 1 2",
                "GX_QA_DEMO_STATE 1000 2 149 1 0 0 0 2"]
        self.assertTrue(parse_demo(rows)["objective_success"])
        rows[2] = "GX_DEATH 400 3 157 150 2 Tank_ChinaVehicleSupplyTruck"
        self.assertFalse(parse_demo(rows)["objective_success"])


if __name__ == "__main__":
    unittest.main()
