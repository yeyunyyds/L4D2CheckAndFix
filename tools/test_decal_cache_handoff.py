"""Synthetic tests; never require or distribute game DLL bytes."""
import struct
import unittest

from verify_decal_cache_handoff import ANCHORS, inspect


def mock_pe() -> bytes:
    # Minimal synthetic PE32 with raw .text covering all audited RVAs.
    section_rva, section_file, section_size = 0x1000, 0x400, 0x70000
    data = bytearray(section_file + section_size)
    data[:2] = b"MZ"
    struct.pack_into("<I", data, 0x3C, 0x80)
    data[0x80:0x84] = b"PE\0\0"
    coff = 0x84
    struct.pack_into("<HH", data, coff, 0x14C, 1)
    struct.pack_into("<H", data, coff + 16, 0xE0)
    optional = coff + 20
    struct.pack_into("<H", data, optional, 0x10B)
    section = optional + 0xE0
    data[section:section+8] = b".text\0\0\0"
    struct.pack_into("<III", data, section+12, section_rva, section_size, section_file)
    for rva, opcodes in ANCHORS.values():
        b = bytes.fromhex(opcodes)
        i = section_file + rva - section_rva
        data[i:i+len(b)] = b
    return bytes(data)


class HandoffTest(unittest.TestCase):
    def test_synthetic_path_but_not_verified_module(self):
        data = mock_pe()
        path = inspect(data, require_known_identity=False)
        self.assertTrue(path["instruction_contract_verified"])
        self.assertTrue(path["accepted_as_historical_evidence"])
        self.assertFalse(path["runtime_patch_authorized"])
        self.assertFalse(path["identity_verified"])
        self.assertEqual(path["handoff"]["setup_target_rva"], "0x13F0")
        self.assertEqual(inspect(data)["errors"], ["unknown_sha256"])

    def test_each_opcode_guard_fails_closed(self):
        original = mock_pe()
        for name, (rva, _) in ANCHORS.items():
            altered = bytearray(original)
            altered[0x400 + rva - 0x1000] ^= 0x1
            result = inspect(bytes(altered), require_known_identity=False)
            self.assertEqual(result["failed_anchors"], [name])
            self.assertFalse(result["accepted_as_historical_evidence"])
            self.assertFalse(result["runtime_patch_authorized"])

    def test_bad_file_and_architecture_rejected(self):
        self.assertEqual(inspect(b"bad")["errors"], ["not_mz"])
        data = bytearray(mock_pe())
        struct.pack_into("<H", data, 0x84, 0x8664)
        self.assertEqual(inspect(bytes(data))["errors"], ["not_x86"])
        data = bytearray(mock_pe())
        struct.pack_into("<I", data, 0x80 + 4 + 20 + 0xE0 + 20, len(data))
        self.assertEqual(inspect(bytes(data))["errors"], ["bad_text_extent"])


if __name__ == "__main__":
    unittest.main()
