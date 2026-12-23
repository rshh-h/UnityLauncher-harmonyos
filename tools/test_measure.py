"""Run with python3 -m unittest discover -s tools."""
import unittest
from unittest.mock import patch

import measure


def sample(memory):
    return memory + """
order:30 fps=3
order:31 fpsJitters=8333333;;16666667
order:46 refreshrate=120
order:51 timestamp=123456
"""


class MeasurementTests(unittest.TestCase):
    def test_partial_memory_preserves_frames(self):
        data = measure.parse(sample("order:19 childPss=NA37555:63000|\norder:45 pss=NA"))
        self.assertIsNone(data[0]['pss'])
        self.assertEqual(data[0]['children_pss_kib'], {'37555': 63000})
        result = measure.summary(data)
        self.assertEqual(result['missing_pss_samples'], 1)
        self.assertEqual(result['incomplete_child_pss_samples'], 1)
        self.assertEqual(result['p99_ms'], 16.667)
        self.assertNotIn('peak_pss_mib', result)

    def test_memory_is_not_mixed_across_samples(self):
        data = measure.parse(sample("order:19 childPss=1:1024|\norder:45 pss=2048") +
                             sample("order:19 childPss=1:2048|\norder:45 pss=1024"))
        self.assertEqual(measure.summary(data)['peak_pss_mib'], 3)
        self.assertNotIn('peak_pss_mib', measure.summary(measure.parse(sample(""))))

    def test_missing_frame_rate_is_an_error(self):
        with self.assertRaises(ValueError):
            measure.parse(sample("").replace("order:30 fps=3", ""))

    @patch('measure.subprocess.check_output')
    def test_gl_is_included_in_process_total(self, shell):
        shell.return_value = """123 com.example.player
           GL 2048 0
        Total 32768 0
124 com.example.player:Native_libplayer1
           GL 60000 0
        Total 65536 0
"""
        rows = measure.process_memory('com.example.player')
        self.assertEqual(rows['124']['gl_kib'], 60000)
        self.assertEqual(sum(r['pss_kib'] for r in rows.values()), 98304)
        shell.return_value = '125 com.example.player\nGL 256 0'
        with self.assertRaises(ValueError):
            measure.process_memory('com.example.player')
