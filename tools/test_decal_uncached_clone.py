"""Synthetic relocation and control-flow tests; NO game DLL or hook required."""
import hashlib
import struct
import unittest
from unittest.mock import patch

import decal_uncached_clone as c


def fake_function():
    b = bytearray(c.LENGTH)
    b[c.PROLOGUE_STACK_IMMEDIATE-c.BEGIN] = 0x10
    b[c.SITE-c.BEGIN:0x50BA-c.BEGIN] = bytes.fromhex(
        "8b55f86a00528bcee836c3ffff")
    struct.pack_into("<I", b, c.ABSOLUTE_FIXUP-c.BEGIN,
                     0x10000000+c.ABSOLUTE_RVA)
    for at, dest in c.CALLS.items():
        b[at-c.BEGIN] = 0xE8
        struct.pack_into("<I", b, at-c.BEGIN+1,
                         (dest-at-5) & 0xFFFFFFFF)
    # Internal control flow is deliberately not relocated.
    b[0x50A8-c.BEGIN:0x50AD-c.BEGIN] = bytes.fromhex("e9bd000000")
    b[0x51E7-c.BEGIN:0x51ED-c.BEGIN] = bytes.fromhex("0f85d7fdffff")
    return bytes(b)


def destination(buf, pos, source_va):
    displacement = struct.unpack_from("<i", buf, pos+1)[0]
    return (source_va+pos+5+displacement) & 0xFFFFFFFF


class CloneTest(unittest.TestCase):
    def test_dispatch_preserves_original_engine_transform_and_builder(self):
        source = fake_function()
        with patch.object(c, "BODY_SHA256", hashlib.sha256(source).hexdigest()):
            clone = c.clone_plan(source, 0x10000000, 0x20000000, 0x30000000)
        self.assertGreater(len(clone), c.LENGTH)
        self.assertLess(len(clone), c.LENGTH+128)
        self.assertEqual(clone[c.PROLOGUE_STACK_IMMEDIATE-c.BEGIN], 0x40)
        self.assertEqual(struct.unpack_from("<I", clone,
                         c.ABSOLUTE_FIXUP-c.BEGIN)[0], 0x1007E294)
        for site, dest in c.CALLS.items():
            self.assertEqual(destination(clone,site-c.BEGIN,
                             0x20000000), 0x10000000+dest)
        self.assertEqual(destination(clone,c.SITE-c.BEGIN,
                         0x20000000), 0x20000000+c.LENGTH)
        # The core of the original transform/output path is unmodified.
        self.assertEqual(clone[0x50C5-c.BEGIN:0x50D7-c.BEGIN],
                         source[0x50C5-c.BEGIN:0x50D7-c.BEGIN])
        self.assertEqual(clone[0x516A-c.BEGIN:0x51F8-c.BEGIN],
                         source[0x516A-c.BEGIN:0x51F8-c.BEGIN])
        self.assertEqual(clone[0x50A8-c.BEGIN:0x50AD-c.BEGIN],
                         source[0x50A8-c.BEGIN:0x50AD-c.BEGIN])
        self.assertEqual(clone[0x51E7-c.BEGIN:0x51ED-c.BEGIN],
                         source[0x51E7-c.BEGIN:0x51ED-c.BEGIN])
        stub=clone[c.LENGTH:]
        self.assertEqual(stub[:7], bytes.fromhex("ff75f4ff75f856"))
        self.assertEqual(stub[-15:-5], bytes.fromhex("8d45c083c00f83e0f0"))
        for ebp in range(0x1000, 0x1010):
            scratch = (ebp-0x40+15) & ~15
            self.assertEqual(scratch % 16, 0)
            self.assertGreaterEqual(scratch, ebp-0x40)
            self.assertLessEqual(scratch+32, ebp-0x10)
        self.assertEqual(stub[-5], 0xE9)
        self.assertEqual(destination(stub,len(stub)-5,
                         0x20000000+c.LENGTH), 0x20000000+c.RESUME-c.BEGIN)
        # Both routes join before the unchanged engine transform and
        # before the native builder's one-vertex advance.
        self.assertIn(bytes.fromhex("8b45f4508bce"), stub)

    def test_unknown_body_and_opcodes_reject(self):
        source=fake_function()
        with self.assertRaisesRegex(ValueError,"unexpected_entire_function"):
            c.clone_plan(source,0x10000000,0x20000000,0x30000000)
        with patch.object(c,"BODY_SHA256",hashlib.sha256(source).hexdigest()):
            b=bytearray(source)
            b[c.PROLOGUE_STACK_IMMEDIATE-c.BEGIN]=0x50
            with patch.object(c,"BODY_SHA256",hashlib.sha256(b).hexdigest()):
                with self.assertRaisesRegex(ValueError,"unexpected_stack_frame"):
                    c.clone_plan(bytes(b),0x10000000,0x20000000,0x30000000)
            with self.assertRaisesRegex(ValueError,"address_overflow"):
                c.clone_plan(source,0x10000000,0xFFFFFF00,0x30000000)
            with self.assertRaisesRegex(ValueError,"null_address"):
                c.clone_plan(source,0x10000000,0x20000000,0)

    def test_preflight_never_claims_runtime_authorization(self):
        source=fake_function()
        # The production inspect requires the whole known-DLL SHA. Never
        # allow synthetic opcodes to count as a validated game binary.
        synthetic=bytearray(0x70000)
        self.assertRaises(ValueError, c.inspect, bytes(synthetic))


if __name__ == "__main__":
    unittest.main()
