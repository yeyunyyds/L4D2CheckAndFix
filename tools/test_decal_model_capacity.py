"""Synthetic only: verify Source MDL traversal and VPK bounds without game data."""
import struct
import unittest

from decal_model_capacity import analyze_mdl, files_from_vpk


def synthetic_pair(mesh_sizes):
    n = len(mesh_sizes)
    data = bytearray(320 + n * (16 + 148 + 116))
    data[:4] = b"IDST"
    struct.pack_into("<II", data, 4, 49, 0x12345678)
    data[12:16] = b"test"
    struct.pack_into("<I", data, 76, len(data))
    struct.pack_into("<II", data, 232, n, 320)
    body_table = 320
    model_table = body_table + n * 16
    mesh_table = model_table + n * 148
    for i, vertices in enumerate(mesh_sizes):
        body = body_table + i * 16
        model = model_table + i * 148
        mesh = mesh_table + i * 116
        struct.pack_into("<IIII", data, body, 0, 1, 1, model-body)
        struct.pack_into("<ii", data, model+72, 1, mesh-model)
        struct.pack_into("<i", data, model+80, vertices)
        struct.pack_into("<i", data, mesh+8, vertices)
    vvd = bytearray(64)
    vvd[:4] = b"IDSV"
    struct.pack_into("<III", vvd, 4, 4, 0x12345678, 1)
    struct.pack_into("<I", vvd, 16, sum(mesh_sizes))
    return bytes(data), bytes(vvd)


def fake_vpk():
    payload = b"model!"
    tree = (b"mdl\0models/survivors\0test\0" +
            struct.pack("<IHHIIH", 0, 0, 0x7FFF, 0, len(payload), 0xFFFF) +
            b"\0\0\0")
    return struct.pack("<III", 0x55AA1234, 1, len(tree)) + tree + payload


class CapacityTest(unittest.TestCase):
    def test_crossing_is_potential_not_runtime_usage(self):
        mdl, vvd = synthetic_pair([30000, 40000])
        result = analyze_mdl(mdl, vvd)
        self.assertEqual(result["mesh_count"], 2)
        self.assertEqual(result["max_single_mesh_vertices"], 40000)
        self.assertEqual(result["default_body_selected_mesh_vertex_sum"], 70000)
        self.assertEqual(result["first_potential_cumulative_crossing"], {
            "body": 1, "model": 0, "mesh": 0, "before": 30000,
            "after": 70000, "vertex_count": 40000})
        self.assertIsNone(result["measured_runtime_cache_usage"])

    def test_small_model_not_over_capacity(self):
        mdl, vvd = synthetic_pair([1, 0, 2000])
        result = analyze_mdl(mdl, vvd)
        self.assertIsNone(result["first_potential_cumulative_crossing"])
        self.assertEqual(result["mesh_count"], 3)

    def test_reject_mismatched_and_invalid_model(self):
        mdl, vvd = synthetic_pair([90000])
        damaged = bytearray(vvd)
        struct.pack_into("<I", damaged, 8, 0xDEADBEEF)
        with self.assertRaisesRegex(ValueError, "checksum"):
            analyze_mdl(mdl, damaged)
        with self.assertRaisesRegex(ValueError, "unsupported_mdl"):
            analyze_mdl(b"bad", vvd)

    def test_vpk_content_and_directory_rejection(self):
        self.assertEqual(files_from_vpk(fake_vpk()),
                         {"models/survivors/test.mdl": b"model!"})
        with self.assertRaisesRegex(ValueError, "unsupported_vpk"):
            files_from_vpk(b"MZ")
        broken = bytearray(fake_vpk())
        struct.pack_into("<I", broken, 8, 2 ** 31)
        with self.assertRaisesRegex(ValueError, "bad_tree_extent"):
            files_from_vpk(broken)


if __name__ == "__main__":
    unittest.main()
