"""Offline guarded clone tests; no game DLL bytes or hooks required."""
import hashlib
import struct
import unittest
from unittest.mock import patch

import decal_uncached_clone as c


def fake_function():
    b = bytearray(c.LENGTH)
    b[c.PROLOGUE_STACK_IMMEDIATE-c.BEGIN] = 0x10
    b[c.SITE-c.BEGIN:c.CACHE_RESUME-c.BEGIN] = c.ORIGINAL_WINDOW
    struct.pack_into("<I", b, c.ABSOLUTE_FIXUP-c.BEGIN,
                     0x10000000+c.ABSOLUTE_RVA)
    for at, dest in c.CALLS.items():
        b[at-c.BEGIN] = 0xE8
        struct.pack_into("<I", b, at-c.BEGIN+1, (dest-at-5) & 0xFFFFFFFF)
    # Preserve original backward loop and cached-hit branch.
    b[0x502E-c.BEGIN:0x5030-c.BEGIN] = bytes.fromhex("eb07")
    b[0x50A8-c.BEGIN:0x50AD-c.BEGIN] = bytes.fromhex("e9bd000000")
    b[0x51E7-c.BEGIN:0x51ED-c.BEGIN] = bytes.fromhex("0f85d7fdffff")
    return bytes(b)


def dest(buf, pos, source_va):
    displacement = struct.unpack_from("<i", buf, pos+1)[0]
    return (source_va+pos+5+displacement) & 0xFFFFFFFF


class CloneTest(unittest.TestCase):
    def clone(self, source):
        with patch.object(c, "BODY_SHA256", hashlib.sha256(source).hexdigest()):
            return c.clone_plan(source,0x10000000,0x20000000,0x30000000)

    def test_pre_cache_dispatch_and_relocated_native_calls(self):
        source = fake_function()
        clone = self.clone(source)
        self.assertEqual(len(clone), c.LENGTH+47)
        self.assertEqual(clone[c.PROLOGUE_STACK_IMMEDIATE-c.BEGIN], 0x40)
        self.assertEqual(struct.unpack_from("<I", clone,
                         c.ABSOLUTE_FIXUP-c.BEGIN)[0], 0x1007E294)
        for site, target in c.CALLS.items():
            self.assertEqual(clone[site-c.BEGIN],0xE8)
            self.assertEqual(dest(clone,site-c.BEGIN,0x20000000),
                             0x10000000+target)
        self.assertIn(0x50B5,c.CALLS) # native SetupComputation MUST relocate
        self.assertEqual(dest(clone,c.SITE-c.BEGIN,0x20000000),
                         0x20000000+c.LENGTH)
        self.assertEqual(clone[c.SITE-c.BEGIN+5:c.CACHE_RESUME-c.BEGIN],
                         b"\x90"*3)
        stub=clone[c.LENGTH:]
        self.assertEqual(stub[:7], bytes.fromhex("53ff75f8ff75fc"))
        self.assertEqual(dest(stub,7,0x20000000+c.LENGTH),0x30000000)
        self.assertEqual(stub[12:16],bytes.fromhex("85c07411"))
        self.assertEqual(stub[16:28],bytes.fromhex(
            "0fb753320fb74b360fb74334"))
        self.assertEqual(dest(stub,28,0x20000000+c.LENGTH),
                         0x20000000+c.CACHE_RESUME-c.BEGIN)
        self.assertEqual(stub[33:42],bytes.fromhex("8d45c083c00f83e0f0"))
        self.assertEqual(dest(stub,42,0x20000000+c.LENGTH),
                         0x20000000+c.DIRECT_RESUME-c.BEGIN)
        # Both paths preserve unchanged original native transform/output
        # instructions except for their own relocated call immediates.
        self.assertEqual(clone[0x503F-c.BEGIN:0x504D-c.BEGIN],
                         source[0x503F-c.BEGIN:0x504D-c.BEGIN])
        self.assertEqual(clone[0x50C5-c.BEGIN:0x50D7-c.BEGIN],
                         source[0x50C5-c.BEGIN:0x50D7-c.BEGIN])
        self.assertEqual(clone[0x516A-c.BEGIN:0x51F8-c.BEGIN],
                         source[0x516A-c.BEGIN:0x51F8-c.BEGIN])
        self.assertEqual(clone[0x502E-c.BEGIN:0x5030-c.BEGIN],
                         source[0x502E-c.BEGIN:0x5030-c.BEGIN])
        for ebp in range(0x1000,0x1010):
            scratch=(ebp-0x40+15)&~15
            self.assertEqual(scratch&15,0)
            self.assertGreaterEqual(scratch,ebp-0x40)
            self.assertLessEqual(scratch+32,ebp-0x10)

    def test_mutations_and_invalid_address_fail_closed(self):
        source=fake_function()
        with self.assertRaisesRegex(ValueError,"unexpected_entire_function"):
            c.clone_plan(source,0x10000000,0x20000000,0x30000000)
        for location in (c.SITE,c.PROLOGUE_STACK_IMMEDIATE,0x50B5,0x50C0):
            mutated=bytearray(source)
            mutated[location-c.BEGIN]^=1
            with patch.object(c,"BODY_SHA256",hashlib.sha256(mutated).hexdigest()):
                with self.assertRaises(ValueError):
                    c.clone_plan(bytes(mutated),0x10000000,0x20000000,0x30000000)
        with patch.object(c,"BODY_SHA256",hashlib.sha256(source).hexdigest()):
            for args in ((0x10000000,0xFFFFFF00,0x30000000),
                         (0x10000000,0x20000000,0)):
                with self.assertRaises(ValueError):
                    c.clone_plan(source,*args)

    def test_unknown_file_not_accepted_as_runtime_fix(self):
        with self.assertRaises(ValueError):
            c.inspect(bytes(0x70000))


if __name__ == "__main__":
    unittest.main()
