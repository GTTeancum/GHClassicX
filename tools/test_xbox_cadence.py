"""Check in-memory frame records across trace revisions."""

import unittest

from xbox_cadence import runs, segment


class ShaderTraceTests(unittest.TestCase):
    def test_repeated_scanout_does_not_count_as_an_upload(self):
        run, = runs([
            "GXR 1 build scenario 0",
            "GXF 1 100 1 64 1 0 2 1 100 0 0 0 0 0 0 1 2 3 4 0 0 0 0 4 12 4 2",
            "GXF 2 200 1 64 1 0 2 1 100 0 0 1 0 1 0 1 2 3 4 0 0 0 0 4 12 4 2",
            "GXF 3 300 2 128 1 0 2 1 200 0 0 2 0 0 4 5 6 7 8 0 0 0 0 2 6 2 0",
            "GXZ 1",
        ])
        stats = segment(run.frames, 60, 6000)
        self.assertFalse(stats["errors"])
        self.assertTrue(stats["cadence_failure"])
        self.assertEqual(stats["shader_uploads"]["mean"], 3)
        self.assertEqual(stats["shader_overlap_evictions"]["mean"], 1)

    def test_legacy_counts_are_unknown(self):
        frame = "GXF 1 100 1 64 1 0 2 1 100 0 0 0 0 0 0 1 2 3 4 0 0 0 0 4 12"
        run, = runs(["GXR 1 build scenario 0", frame])
        self.assertIsNone(segment(run.frames, 60, 6000)["shader_uploads"])
        with self.assertRaises(ValueError):
            list(runs(["GXR 1 build scenario 0", frame + " 4"]))
