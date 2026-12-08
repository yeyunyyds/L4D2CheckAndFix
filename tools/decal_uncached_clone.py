"""OFFLINE ONLY: exact x86 DrawMultiBoneDecals clone plan with local uncached fallback.

Never writes to a running process, installs hooks, or exports executable code.
The proposed guard is intentionally an UNIMPLEMENTED runtime dependency. This
tool only proves relocation/stack/branch feasibility for known game DLLs.
"""
import argparse
import hashlib
import json
import struct
from pathlib import Path

from verify_decal_cache_handoff import KNOWN_SAMPLES, text_span

BEGIN = 0x4FA0
END = 0x51F8
LENGTH = END - BEGIN
BODY_SHA256 = "da88f859bd737da2ea6d55916eb692a75344169e48014faffdedc190e957800c"
# The original instructions at 0x50AD..0x50B9 are replaced with a jump.
SITE = 0x50AD
RESUME = 0x50C5
PROLOGUE_STACK_IMMEDIATE = 0x4FA5  # sub esp, 0x10 -> sub esp, 0x40
# Original external calls that remain in the clone.
CALLS = {0x504D: 0x40B0, 0x50C0: 0x1170,
         0x50D7: 0x2520, 0x50F8: 0x25F0}
# Only HIGHLOW relocation located in the 600-byte function.
ABSOLUTE_FIXUP = 0x5105
ABSOLUTE_RVA = 0x7E294
# A guard callback at 'guard_va' must use __stdcall(cache*, mesh*, meshVertexIndex)
# and return 1 for cache path or 0 for direct uncached transform. This tool
# does NOT implement the safety policy or claim installation is safe.


def u32(b, i):
    return struct.unpack_from("<I", b, i)[0]


def rel32(buf, op_at, opcode, source_va, dest_va):
    buf[op_at] = opcode
    struct.pack_into("<I", buf, op_at+1, (dest_va-source_va-5) & 0xFFFFFFFF)


def verify_original(body):
    if len(body) != LENGTH or hashlib.sha256(body).hexdigest() != BODY_SHA256:
        raise ValueError("unexpected_entire_function")
    if body[PROLOGUE_STACK_IMMEDIATE-BEGIN] != 0x10:
        raise ValueError("unexpected_stack_frame")
    if body[SITE-BEGIN:0x50BA-BEGIN] != bytes.fromhex(
            "8b55f86a00528bcee836c3ffff"):
        raise ValueError("unexpected_cache_miss_window")
    if u32(body, ABSOLUTE_FIXUP-BEGIN) != 0x10000000+ABSOLUTE_RVA:
        raise ValueError("unexpected_absolute_reference")
    for site, target in CALLS.items():
        i = site-BEGIN
        if body[i] != 0xE8 or (site+5+u32(body, i+1))&0xFFFFFFFF != target:
            raise ValueError("unexpected_original_call_%x" % site)


def clone_plan(body, module_va, clone_va, guard_va):
    """Return a relocated code bytearray, never a live binary modification."""
    verify_original(body)
    if not all(x <= 0xFFFFFFFF for x in (module_va, clone_va, guard_va)):
        raise ValueError("not_x86_address")
    if any(x == 0 for x in (module_va, clone_va, guard_va)):
        raise ValueError("null_address")
    if clone_va > 0xFFFFFFFF-(LENGTH+128) or module_va > 0xFFFFFFFF-ABSOLUTE_RVA:
        raise ValueError("address_overflow")
    b = bytearray(body)
    b[PROLOGUE_STACK_IMMEDIATE-BEGIN] = 0x40
    # Reserve 0x30 extra stack bytes (total local frame 0x40). The 16-byte-
    # aligned 32-byte position+normal slot lies within [ebp-0x40, ebp-0x11],
    # leaving previous locals [ebp-0x10, ebp-1] untouched. EBP need not be
    # 16-byte aligned under 32-bit Windows; never assume it is.
    # The untouched x86 engine transform writes three floats to each vec4.
    struct.pack_into("<I", b, ABSOLUTE_FIXUP-BEGIN, module_va+ABSOLUTE_RVA)
    for site, target in CALLS.items():
        rel32(b, site-BEGIN, 0xE8, clone_va+site-BEGIN, module_va+target)

    stub = bytearray()
    def emit(v):
        stub.extend(bytes.fromhex(v))
    def call(va):
        pos = len(stub)
        emit("e800000000")
        rel32(stub, pos, 0xE8, clone_va+LENGTH+pos, va)
    def jmp(va):
        pos = len(stub)
        emit("e900000000")
        rel32(stub, pos, 0xE9, clone_va+LENGTH+pos, va)

    # stdcall guard(cache=ESI, mesh=[ebp-8], vertexIndex=[ebp-0xc])
    emit("ff75f4ff75f856")
    call(guard_va)
    emit("85c07400")  # test eax,eax; jz direct (short, patched below)
    jz = len(stub)-1
    # Original cache setup & create world vertex sequence, two native calls.
    emit("8b55f86a00528bce")
    call(module_va+0x13F0)
    emit("8b45f4508bce")
    call(module_va+0x1170)
    jmp(clone_va+RESUME-BEGIN)
    direct = len(stub)
    # lea eax,[ebp-0x40]; add eax,0xf; and eax,-16.
    # The aligned 32-byte result always fits within 48 reserved bytes.
    emit("8d45c083c00f83e0f0")
    jmp(clone_va+RESUME-BEGIN)
    if not 0 <= direct-(jz+1) <= 127:
        raise ValueError("direct_branch_too_far")
    stub[jz] = direct-(jz+1)

    # Entire 13-byte cache-miss window is overwritten; rest stays intact.
    at = SITE-BEGIN
    b[at:at+13] = b"\x90"*13
    rel32(b, at, 0xE9, clone_va+at, clone_va+LENGTH)
    b.extend(stub)
    return bytes(b)


def inspect(data, *, module_va=0x10000000, clone_va=0x20000000,
            guard_va=0x30000000):
    sha = hashlib.sha256(data).hexdigest()
    if sha not in KNOWN_SAMPLES:
        raise ValueError("unknown_module_sha256")
    text_rva, raw_at, raw_size = text_span(data)
    start = BEGIN-text_rva
    if start < 0 or start+LENGTH > raw_size:
        raise ValueError("missing_function_extent")
    raw = data[raw_at+start:raw_at+start+LENGTH]
    code = clone_plan(raw, module_va, clone_va, guard_va)
    return {
        "module_sha256": sha,
        "function_sha256": hashlib.sha256(raw).hexdigest(),
        "source_bytes": LENGTH,
        "prototype_bytes": len(code),
        "guard_runtime_implemented": False,
        "installation_authorized": False,
        "scratch_slot": "align16([ebp-0x40]) through [ebp-0x11]",
        "cache_miss_dispatch_rva": hex(SITE),
        "join_rva": hex(RESUME),
        "retains_native_transform_rvas": ["0x2520", "0x25F0"],
        "runtime_risk": "No validation for guard ABI, cache safety, reentrancy or entry hook",
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dll", type=Path)
    args = parser.parse_args()
    print(json.dumps(inspect(args.dll.read_bytes()), indent=2))


if __name__ == "__main__":
    main()
