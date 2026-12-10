# SPDX-License-Identifier: Apache-2.0
"""Offline unit/fixture checks; no downloads, compiler or device access."""
import json
from pathlib import Path
import unittest

import measure_mcc_v3 as mcc


class MCCMeasurementTests(unittest.TestCase):
    MAP='''"program" Memory  [Origin = 0x8800, Length = 0x23f8]
.text 0x8800 0x812 0xc1b (3099)
Total "program" memory used (bytes): 0xc1b (3099)
"data" Memory [Origin = 0x800, Length = 0x1ffa]
Total "data" memory used (bytes): 0x28 (40)
'''

    def test_map_units_are_not_physical_bytes(self):
        result=mcc.parse_map(self.MAP)
        self.assertEqual(result['pc_units'],2066)
        self.assertEqual(result['physical_bytes'],3099)
        self.assertEqual(result['static_ram_bytes'],40)
        self.assertEqual(result['occupied_span_pc'],2066)

    def test_incomplete_or_inconsistent_maps_fail(self):
        for text in ('',self.MAP.replace('0x812','0x800'),self.MAP.replace('(3099)','(3100)')):
            with self.subTest(text=text),self.assertRaises(ValueError):mcc.parse_map(text)

    def test_fixed_region_and_page_tradeoffs(self):
        one,two,three=mcc.allocation(2066)
        self.assertEqual((one['code_budget_pc'],one['code_deficit_pc']),(1016,1050))
        self.assertFalse(one['requires_app_repartition'])
        self.assertEqual((two['loader_start'],two['app_entry'],two['code_deficit_pc']),(0xA400,0xA3FC,26))
        self.assertEqual(two['app_capacity_loss_pc'],1024)
        self.assertEqual(two['app_margin_estimate_pc'],378)
        self.assertEqual((three['loader_start'],three['app_entry'],three['code_budget_pc']),(0xA000,0x9FFC,3064))
        self.assertEqual(three['app_shrink_estimate_pc'],646)
        self.assertEqual(three['app_shrink_estimate_range_pc'],[626,666])
        self.assertEqual(three['app_shrink_estimate_physical_bytes'],969)
        self.assertTrue(three['exact_app_shrink_requires_current_application_map'])

    def test_stock_page_alignment_has_additional_app_cost(self):
        one,two,three=mcc.allocation(2066,app_low=0x400)
        self.assertEqual(one['app_capacity_loss_pc'],512)
        self.assertEqual(two['app_shrink_estimate_pc'],134)
        self.assertEqual(three['app_shrink_estimate_pc'],1158)

    def test_inlined_core_only_fits_after_repartition(self):
        one,two,three=mcc.allocation(2032)
        self.assertEqual(one['code_deficit_pc'],1016)
        self.assertEqual(two['code_deficit_pc'],0)
        self.assertEqual(two['code_headroom_pc'],8)
        self.assertTrue(two['requires_app_repartition'])
        self.assertTrue(two['additional_board_reset_IVT_integration_cost_not_included'])

    def test_committed_measurement_preserves_fit_gate(self):
        path=Path(__file__).with_name('fixtures')/'mcc_v3_fit.json'
        report=json.loads(path.read_text())
        self.assertEqual(report['existing_budget_pc'],1016)
        self.assertEqual(report['existing_budget_physical_bytes'],1524)
        self.assertTrue(report['P24QP_untouched'])
        self.assertFalse(report['production_loader_or_app_partition_changed'])
        self.assertFalse(report['Python_host_deleted'])
        self.assertFalse(report['PR_text_updated'])
        self.assertEqual(report['GitHub_revision'],mcc.LAB_REV)
        self.assertEqual(report['host']['revision'],mcc.HOST_REV)
        self.assertEqual(report['host']['license'],'MIT')
        self.assertTrue(report['firmware_license']['Microchip_products_only'])
        self.assertTrue(all(d['supported'] for d in report['official_device_checker']))
        eligible=[c for c in report['cases'] if not c['restricted_optimization_request']]
        best=min(eligible,key=lambda c:c['pc_units'])
        self.assertEqual(best['pc_units'],report['best_pc'])
        self.assertGreater(best['pc_units'],1016)
        self.assertEqual(report['best_gap_physical_bytes'],(report['best_pc']-1016)*3//2)
        self.assertTrue(all(c['strict_capacity_rejection'] and not c['fits_existing_region'] for c in report['cases']))


if __name__=='__main__':unittest.main()
