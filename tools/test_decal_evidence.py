import unittest
from decal_evidence import report


def line(message, pid=10, tid=20):
    return f"[CAF] utc=2026-12-08T01:18:29.179Z pid={pid} tid={tid} {message}"


class EvidenceTest(unittest.TestCase):
    def test_observed(self):
        r = report([
            line("decal_preflight event=game_launch version=0.5.1"),
            line("decal_scope status=verified"),
            line("decal_fix status=installed"),
            line("decal_fix event=allocation route=heap vertices=174593 bytes=2095120 cleanup=ok"),
            line("decal_fix event=summary calls=201 large_heap=1 cleanup_fail=0"),
            line("decal_fix event=summary calls=200 large_heap=0 cleanup_fail=0"),
            line("decal_fix event=allocation route=heap vertices=2 bytes=32 cleanup=failed")
        ])["sessions"][0]
        self.assertEqual(r["install"], "installed")
        self.assertEqual(r["summary_max"]["calls"], 201)
        self.assertTrue(r["large_heap_observed"])
        self.assertTrue(r["cleanup_failure_observed"])
        self.assertEqual(r["large_heap_sample_count"], 1)

    def test_pid_reuse_and_interleaving(self):
        r = report([line("decal_preflight event=game_launch"),
                    line("decal_preflight event=game_launch", pid=11),
                    line("decal_fix status=installed"),
                    line("decal_preflight event=game_launch"),
                    line("decal_fix status=rejected")])["sessions"]
        self.assertEqual([s["pid"] for s in r], [10, 11, 10])
        self.assertEqual([s["install"] for s in r], ["installed", None, "rejected"])

    def test_bad_data_and_no_evidence(self):
        r = report(["broken", line("decal_fix event=allocation route=heap bytes=bad"),
                    line("decal_fix event=summary large_heap=-1")])
        self.assertEqual(r["ignored_lines"], 1)
        self.assertEqual(r["sessions"][0]["malformed_events"], 2)
        self.assertFalse(r["sessions"][0]["large_heap_observed"])

    def test_bounded_samples(self):
        r = report([line("decal_fix event=allocation route=heap vertices=20000 bytes=240000 cleanup=ok")] * 40)["sessions"][0]
        self.assertEqual(r["large_heap_sample_count"], 40)
        self.assertEqual(len(r["large_heap_samples"]), 32)


if __name__ == "__main__":
    unittest.main()
