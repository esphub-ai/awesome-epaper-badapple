import json
import unittest
from tools.measure import summaries


class Measure(unittest.TestCase):
    progress = 'motion.progress {"frames":60,"skipped":2,"scans":80,"ms":2000}'

    def test_frames_and_panel_scans(self):
        value = {"records": [{"text": self.progress}, {"text": "motion.complete {}"}]}
        self.assertEqual(list(summaries(json.dumps(value))), [
            dict(frames=60, skipped=2, scans=80, ms=2000,
                 video_fps=29.0, scan_hz=40.0, drop_pct=3.333)
        ])

    def test_aborted_run_has_no_result(self):
        self.assertEqual(list(summaries(self.progress + "\nmotion.error {}\nmotion.complete {}")), [])

    def test_only_completed_playbacks(self):
        text = self.progress + "\nmotion.complete {}\n"
        self.assertEqual(len(list(summaries(text * 2 + self.progress))), 2)
