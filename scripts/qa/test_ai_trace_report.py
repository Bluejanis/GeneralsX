"""Regression checks for compact diagnostics and replay suite."""
import unittest

from ai_trace_report import analyze, markdown, metric, query
from run_ai_suite import synthetic, verify_recorded
from run_ai_1v1 import FIXTURES, expected_frame


class TraceReportTest(unittest.TestCase):
    def test_damage_is_not_double_counted_and_interceptions_are_attributed(self):
        lines = [
            "GX_TRACE_SCHEMA 10 2 1 1",
            "GX_PROJECTILE 12 3 50 51 230 Missile Projectile 1 2",
            "GX_PDL 13 2 200 51 Chinook Projectile",
            "GX_DAMAGE 13 4 201 3 51 Quad Projectile 1 100 10 10 0 0 10",
            "GX_PROJECTILE_END 14 3 51 50",
            "GX_PROJECTILE 15 3 50 52 230 Missile Projectile 1 2",
            "GX_PDL 16 2 200 52 Chinook Projectile",
            "GX_PROJECTILE_END 16 3 52 50",
            "GX_DAMAGE 16 2 200 3 52 Chinook Projectile 1 100 10 10 0 0 10",
            "GX_PROJECTILE 20 2 70 71 91 Missile Projectile 1 2",
            "GX_PROJECTILE_END 21 2 71 70",
            "GX_IMPACT 21 2 71 70 Missile 1 2 3 1",
            "GX_DAMAGE 21 2 70 3 91 Jet Tank 1 100 70 50 0 0 50",
            "GX_HIT 21 2 71 70 91 100 50 0",
        ]
        result = analyze(lines)
        self.assertEqual(metric(result, "2", "actual_damage"), 60)
        self.assertEqual(metric(result, "2", "pdl_target_kills"), 1)
        self.assertEqual(metric(result, "3", "confirmed_intercepted_launches"), 1)
        self.assertEqual(result["top_intercepted_targets"][0]["key"], [3, 230, "Missile"])
        self.assertEqual(metric(result, "4", "pdl_target_kills"), 0)
        self.assertEqual(metric(result, "3", "projectile_ends_without_detonation"), 2)
        self.assertEqual(result["unresolved_projectile_launches"], 0)
        self.assertEqual(result["malformed_known_events"], 0)
        self.assertEqual(metric(result, "2", "projectile_damaging_hits"), 1)

    def test_follow_orders_and_damage_can_precede_actual_impact(self):
        result = analyze([
            "GX_TRACE_SCHEMA 10 2 1 1",
            "GX_BUSTER_STAGE 10 2 91 70 71 72 100 200",
            "GX_BUSTER_LEAD 100 2 70 91 100 200 600",
            "GX_BUSTER_FOLLOW 160 2 71 91 160",
            "GX_BUSTER_FOLLOW 160 2 72 91 160",
            "GX_DAMAGE 170 2 70 3 91 StealthFighter Tunnel 1 100 10 10 0 100 110",
            "GX_DAMAGE 190 2 71 3 91 Raptor Tunnel 1 100 70 50 0 50 100",
            "GX_BUSTER_IMPACT 200 2 91 70",
            "GX_DAMAGE 260 2 72 3 91 Raptor Tunnel 1 100 70 50 0 0 100",
        ])
        self.assertEqual(metric(result, "2", "buster_follow_hits"), 2)
        self.assertEqual(metric(result, "2", "buster_follow_before_impact"), 1)
        self.assertEqual(metric(result, "2", "buster_follow_one_to_three_seconds"), 1)
        self.assertEqual(metric(result, "2", "mean_buster_order_gap_seconds"), 2)
        self.assertEqual(metric(result, "2", "mean_buster_follow_seconds"), .83)
        self.assertEqual(metric(result, "2", "mean_buster_weapon_gap_seconds"), 1.83)

    def test_raid_and_bus_recruiting_summary(self):
        result = analyze([
            "GX_RAID_FLANK_CHECK 100 2 12 1600 1 0 0",
            "GX_RAID_FLANK 100 2 12 800 900",
            "GX_RAID_DROP 250 2 12 2 3",
            "GX_BUS_RECRUIT 400 2 16 1 2 0 2",
        ])
        self.assertEqual(metric(result, "2", "flanked_vehicles_dropped"), 1)
        self.assertEqual(metric(result, "2", "bus_rocket_orders"), 2)
        self.assertEqual(metric(result, "2", "bus_peak_barracks"), 2)

    def test_actual_boarding_and_handoff_summary(self):
        lines = ["GX_RAID_LOAD 10 2 51 Terrorist 12",
                 "GX_RAID_LOAD 20 2 52 Terrorist 12",
                 "GX_RAID_BOARD_ACTUAL 40 2 12 51 1",
                 "GX_RAID_BOARD_ACTUAL 80 2 12 52 2",
                 "GX_RAID_MUSTER_RELOCATE 50 2 12 560 550 150",
                 "GX_RAID_ABORT_RESERVED 320 2 13",
                 "GX_RAID_ABORT_HOME 400 2 13",
                 "GX_RAID_GO 100 2 12 3 2 500 500",
                 "GX_RAID_HANDOFF_PLAN 130 2 12 80 500 500 800 800 2",
                 "GX_RAID_HANDOFF_STATE 160 2 12 80 600 600 1 0 0",
                 "GX_RAID_HANDOFF_STATE 190 2 12 80 900 900 1 1 0",
                 "GX_RAID_HANDOFF_RELEASE 190 2 12 80 60 1",
                 "GX_RAID_HOME 300 2 12 170"]
        result = analyze(lines)
        self.assertEqual(metric(result, "2", "raid_boarded_before_launch"), 2)
        self.assertEqual(metric(result, "2", "raid_muster_relocations"), 1)
        self.assertEqual(metric(result, "2", "raid_abort_reserved"), 1)
        self.assertEqual(metric(result, "2", "raid_abort_home"), 1)
        self.assertEqual(metric(result, "2", "mean_raid_muster_span_seconds"), 1.33)
        self.assertEqual(metric(result, "2", "mean_raid_entry_wait_seconds"), 1.5)
        self.assertEqual(metric(result, "2", "raid_handoff_release_clear"), 1)
        self.assertEqual(metric(result, "2", "raid_vehicles_blast_clear"), 1)
        self.assertEqual(metric(result, "2", "raid_vehicles_home"), 1)

    def test_hijack_actual_source_attribution(self):
        lines = ["GX_FOOT_HIJACK_RECRUIT 300 2",
                 "GX_FOOT_HIJACK_START 600 2 50",
                 "GX_FOOT_HIJACK_WALK 630 2 50 800 900",
                 "GX_FOOT_HIJACK_STATE 650 2 50 100 100 800 900 1 0",
                 "GX_FOOT_HIJACK_UNBLOCK 660 2 50 200 200",
                 "GX_FOOT_HIJACK_STATE 800 2 50 210 100 800 900 1 0",
                 "GX_RAID_BATCH_EXTEND 810 2 11 InfantryTunnelDefender 2",
                 "GX_FOOT_HIJACK_ATTEMPT 900 2 50 61 ChinaVehicleDozer",
                 "GX_HIJACK_ACTUAL 930 2 50 61 ChinaVehicleDozer",
                 "GX_HIJACK_ACTUAL 960 2 70 62 ChinaVehicleDozer",
                 "GX_RAID_CARGO 1000 2 12 72 80",
                 "GX_HIJACK_ACTUAL 1010 2 72 63 ChinaVehicleSupplyTruck",
                 "GX_TECH_DEFENSE_AVOID 1020 2 12 1 300 400"]
        result = analyze(lines)
        self.assertEqual(metric(result, "2", "foot_hijack_actual"), 1)
        self.assertEqual(metric(result, "2", "foot_hijack_unblock"), 1)
        self.assertEqual(metric(result, "2", "raid_batch_extend_units"), 2)
        self.assertEqual(metric(result, "2", "foot_hijack_first_observed_progress_seconds"), 26.67)
        self.assertEqual(metric(result, "2", "foot_hijack_dozers"), 1)
        self.assertEqual(metric(result, "2", "foot_hijack_first_capture_seconds"), 31)
        self.assertEqual(metric(result, "2", "hijack_actual"), 3)
        self.assertEqual(metric(result, "2", "raid_crew_hijacks"), 1)
        self.assertEqual(metric(result, "2", "tech_defense_avoid"), 1)

    def test_actual_raid_crew_damage_and_loss(self):
        lines = ["GX_RAID_GO 100 2 12 3 3 500 500",
                 "GX_RAID_GO 120 2 12 3 3 600 600",
                 "GX_RAID_CARGO 130 2 12 51 80",
                 "GX_RAID_DROP 130 2 12 3 1",
                 "GX_DAMAGE 140 2 51 3 80 Terrorist Plant 0 500 500 400 0 0 800",
                 "GX_DAMAGE 140 2 52 3 80 Terrorist Plant 0 500 500 100 0 0 800",
                 "GX_DEATH 140 3 80 51 2 Plant",
                 "GX_DEATH 140 2 12 51 2 Technical"]
        result = analyze(lines)
        self.assertEqual(metric(result, "2", "raid_vehicles_dispatched"), 1)
        self.assertEqual(metric(result, "2", "raid_vehicles_dropped"), 1)
        self.assertEqual(metric(result, "2", "raid_crew_damage"), 400)
        self.assertEqual(metric(result, "2", "raid_crew_kills"), 1)
        self.assertEqual(metric(result, "2", "raid_transport_lost_to_own_player"), 1)

    def test_raid_recon_and_exposure_summary(self):
        lines = ["GX_RAID_SITE 100 2 12 0 600 700 100 20",
                 "GX_RAID_STATE 130 2 12 500 600 200 3 600 700 1 1",
                 "GX_RAID_SITE 160 2 12 51 800 900 100 10",
                 "GX_RAID_STATE 160 2 12 600 700 180 3 800 900 0 0"]
        result = analyze(lines)
        self.assertEqual(metric(result, "2", "raid_recon_site"), 1)
        self.assertEqual(metric(result, "2", "raid_target_site"), 1)
        self.assertEqual(metric(result, "2", "raid_exposed_samples"), 1)
        self.assertEqual(metric(result, "2", "raid_unsafe_samples"), 1)
        self.assertEqual(query(lines, object_id=51)[1], 1)

    def test_buster_success_uses_surviving_ejected_units_not_tunnel_damage(self):
        result = analyze([
            "GX_BUSTER_LEAD 100 2 70 91 100 200 600",
            "GX_BUSTER_FOLLOW 139 2 71 91 139",
            "GX_BUSTER_EJECTED 200 2 91 70 110",
            "GX_BUSTER_EJECTED 200 2 91 70 111",
            "GX_BUSTER_CARGO 200 2 91 70 3 2",
            "GX_BUSTER_CARGO 201 2 91 70 0 0",
            "GX_DAMAGE 220 2 71 3 110 Raptor Tank 1 100 10 10 0 100 110",
            "GX_DAMAGE 221 2 99 3 111 Raptor Tank 1 100 10 10 0 100 110",
            "GX_DAMAGE 400 2 71 3 111 Raptor Tank 1 100 10 10 0 90 110",
            "GX_BUSTER_LEAD 500 2 70 92 100 200 600",
            "GX_BUSTER_FOLLOW 539 2 71 92 539",
            "GX_BUSTER_EJECTED 600 2 92 70 112",
            "GX_BUSTER_CARGO 600 2 92 70 1 1",
            "GX_BUSTER_LEAD 700 2 70 93 100 200 600",
            "GX_BUSTER_CARGO 800 2 93 70 0 0",
            "GX_BUSTER_LEAD 900 2 70 94 100 200 600",
            "GX_BUSTER_CARGO 1000 2 94 70 2 0",
        ])
        self.assertEqual(metric(result, "2", "buster_empty_groups"), 1)
        self.assertEqual(metric(result, "2", "buster_occupied_groups"), 3)
        self.assertEqual(metric(result, "2", "buster_all_killed_by_buster"), 1)
        self.assertEqual(metric(result, "2", "buster_groups_with_survivors"), 2)
        self.assertEqual(metric(result, "2", "buster_ejected_hit_by_escort"), 1)
        self.assertEqual(metric(result, "2", "buster_occupied_hit_rate_pct"), 50)

    def test_bus_muster_and_first_full_sample(self):
        result = analyze(["GX_BUS_OCCUPANCY 100 2 12 0 0", "GX_BUS_MUSTER 100 2 12 0 500 600",
                          "GX_BUS_DETAIL 100 2 12 0 1 0 0 2 3 100 0", "GX_BUS_OCCUPANCY 400 2 12 8 0",
                          "GX_BUS_OCCUPANCY 500 2 12 8 0"])
        self.assertEqual(metric(result, "2", "buses_ever_full"), 1)
        self.assertEqual(metric(result, "2", "mean_bus_time_to_full_seconds"), 10)
        self.assertEqual(metric(result, "2", "bus_muster"), 1)
        self.assertEqual(metric(result, "2", "bus_idle_away_samples"), 1)

    def test_recovery_jet_counts_only_if_it_hits_an_ejected_unit(self):
        result = analyze(["GX_BUSTER_LEAD 100 2 70 91 100 200 600",
                          "GX_BUSTER_EJECTED 200 2 91 70 110", "GX_BUSTER_CARGO 200 2 91 70 1 1",
                          "GX_BUSTER_RETARGET 200 2 91 70 74 110", "GX_DAMAGE 220 2 74 3 110 Raptor Tank 1 100 10 10 0 100 110"])
        self.assertEqual(metric(result, "2", "buster_retarget"), 1)
        self.assertEqual(metric(result, "2", "buster_occupied_hit_rate_pct"), 100)

    def test_cutoff_does_not_treat_pending_recovery_as_failed(self):
        lines = ["GX_BUSTER_LEAD 100 2 70 91 100 200 600",
                 "GX_BUSTER_EJECTED 200 2 91 70 110", "GX_BUSTER_CARGO 200 2 91 70 1 1",
                 "GX_BUSTER_RETARGET 200 2 91 70 74 110",
                 "GX_DAMAGE 250 2 74 3 110 Raptor Tank 1 100 10 10 0 100 110"]
        partial = analyze(lines, end_frame=240)
        self.assertEqual(metric(partial, "2", "buster_pending_groups"), 1)
        self.assertIsNone(metric(partial, "2", "buster_occupied_hit_rate_pct"))
        self.assertEqual(metric(analyze(lines), "2", "buster_occupied_hit_rate_pct"), 100)

    def test_split_delivery_and_real_crates(self):
        result = analyze(["GX_RAID_SPLIT_PLAN 100 2 12 33 2 2",
                          "GX_RAID_SPLIT_CONTINUE 150 2 12 33 2",
                          "GX_RAID_BLAST_HOLD 155 2 12 33",
                          "GX_FOOT_AMBUSH_PLAN 160 2 11 34 200 300",
                          "GX_FOOT_AMBUSH_WAIT 170 2 11 34 200 300",
                          "GX_FOOT_HIJACK_BLOCKED 180 2 11 12 0 0",
                          "GX_DEMO_HARASS 200 2 12 40",
                          "GX_DEMO_SALVAGE 300 2 12 45",
                          "GX_SALVAGE_ACTUAL 301 2 12 45 0 1",
                          "GX_SALVAGE_ACTUAL 302 2 13 46 0 1"])
        self.assertEqual(metric(result, "2", "raid_split_confirmed"), 1)
        self.assertEqual(metric(result, "2", "raid_blast_hold_samples"), 1)
        self.assertEqual(metric(result, "2", "raid_split_remaining_passengers"), 2)
        self.assertEqual(metric(result, "2", "foot_ambush_plans"), 1)
        self.assertEqual(metric(result, "2", "foot_blocked_no_quick_route"), 1)
        self.assertEqual(metric(result, "2", "demo_actual_weapon_upgrades"), 1)

    def test_hijack_diagnostics_count_samples_not_captures(self):
        result = analyze(["GX_FOOT_HIJACK_EVAL 100 2 12 20 150 hidden",
                          "GX_FOOT_HIJACK_EVAL 130 2 12 20 100 path",
                          "GX_FOOT_HIJACK_CANCEL 130 2 12 20 no-eligible-target",
                          "GX_FOOT_HIJACK_EXIT 130 2 12 20 1",
                          "GX_FOOT_HIJACK_TRACK 131 2 12 20 100 200 30",
                          "GX_FOOT_HIJACK_DIRECTION 132 2 12 20 100 200 450 600 90",
                          "GX_FOOT_HIJACK_SITE 132 2 12 21 200 300"])
        self.assertEqual(metric(result, "2", "foot_hijack_eval_hidden"), 1)
        self.assertEqual(metric(result, "2", "foot_hijack_eval_path"), 1)
        self.assertEqual(metric(result, "2", "foot_hijack_no_target_samples"), 1)
        self.assertEqual(metric(result, "2", "foot_hijack_enter_exits"), 1)
        self.assertEqual(metric(result, "2", "foot_hijack_track_orders"), 1)
        self.assertEqual(metric(result, "2", "foot_hijack_direction_max_distance"), 600.0)
        self.assertEqual(metric(result, "2", "foot_hijack_direction_max_age_seconds"), 15.0)
        self.assertEqual(metric(result, "2", "foot_hijack_site_orders"), 1)

    def test_captured_dozer_death_is_attributed_to_captor_not_death_owner(self):
        result = analyze(["GX_FOOT_HIJACK_START 100 2 12 100 100",
                          "GX_HIJACK_ACTUAL 160 2 12 20 Tank_ChinaVehicleDozer",
                          "GX_DEATH 200 3 20 99 2 Tank_ChinaVehicleDozer"])
        self.assertEqual(metric(result, "2", "foot_hijack_dozers"), 1)
        self.assertEqual(metric(result, "2", "foot_hijack_dozers_destroyed_after_capture"), 1)
        self.assertEqual(metric(result, "2", "foot_hijack_dozers_no_death_recorded"), 0)

    def test_detector_route_evidence_does_not_count_as_a_capture(self):
        result = analyze(["GX_FOOT_HIJACK_DETECTOR 100 2 12 19 200 215.1",
                          "GX_FOOT_HIJACK_DETOUR 101 2 12 20 100 300 500.0",
                          "GX_FOOT_HIJACK_RISK 102 2 12 20 74.1",
                          "GX_FOOT_HIJACK_FRESH_SITE 103 2 12 21 100 200"])
        self.assertEqual(metric(result, "2", "foot_hijack_detector_samples"), 1)
        self.assertEqual(metric(result, "2", "foot_hijack_detour_orders"), 1)
        self.assertEqual(metric(result, "2", "foot_hijack_risk_orders"), 1)
        self.assertEqual(metric(result, "2", "foot_hijack_max_risk_distance"), 74.1)
        self.assertEqual(metric(result, "2", "foot_hijack_fresh_site_orders"), 1)
        self.assertEqual(metric(result, "2", "foot_hijack_dozers"), 0)

    def test_old_trace_unknown_and_current_zero(self):
        old = analyze(["GX_ECON 900 2 9000 5 10 old"])
        current = analyze(["GX_TRACE_SCHEMA 10 2 1 0", "GX_ECON 900 2 9000 5 10 new"])
        self.assertIsNone(metric(old, "2", "ability_cancels"))
        self.assertEqual(metric(current, "2", "ability_cancels"), 0)
        self.assertIsNone(metric(current, "2", "actual_damage"))
        self.assertIn("1 (+0)", markdown(current, "economy", old))

    def test_query_does_not_confuse_frame_and_object_ids(self):
        lines = ["GX_CAPTURE 180 2 3 100 123 34 Tower",
                 "GX_ABILITY_CANCEL 181 2 123 100 4 replaced 30 0 0 0 60 10"]
        rows, count = query(lines, object_id=123, limit=1)
        self.assertEqual(count, 1)
        self.assertIn("L2", rows[0])
        self.assertEqual(query(lines, contains=["tower", "GX_CAPTURE"])[1], 1)

    def test_synthetic_tail_and_recorded_crc(self):
        data = next(FIXTURES.glob("*.rep")).read_bytes()
        case = synthetic(data, 194, 18000, seed=76543220)
        self.assertEqual(expected_frame(case), 18000)
        self.assertIn(b"GX=194;", case)
        self.assertIn(b"SD=76543220;", case)
        with self.assertRaises(ValueError):
            synthetic(data, 194, seed=-1)
        self.assertTrue(verify_recorded(["REPLAY_CRC_VERIFIED comparisons=123"], 0))
        self.assertFalse(verify_recorded(["REPLAY_CRC_NOT_VERIFIED"], 1))
        self.assertFalse(verify_recorded(iter(["REPLAY_CRC_MISMATCH", "REPLAY_CRC_VERIFIED comparisons=2"]), 0))
        self.assertFalse(verify_recorded(["REPLAY_CRC_VERIFIED comparisons=0"], 0))


if __name__ == "__main__":
    unittest.main()
