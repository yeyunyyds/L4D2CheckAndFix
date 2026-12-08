"""OFFLINE ONLY: exact x86 DrawMultiBoneDecals pre-cache guarded clone.

One private-function dispatch at 0x5037, BEFORE SetBodyModelMesh / cache-index
reads. Guard callback is not installed or implemented by this Python script.
Normal path reuses all original native cache operations. Direct path joins the
original transform and MeshBuilder code with 16-byte-aligned local scratch.

Never modifies, loads, or patches a game process or executable.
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
SITE = 0x5037
CACHE_RESUME = 0x503F
DIRECT_RESUME = 0x50C5
ORIGINAL_WINDOW = bytes.fromhex("0fb74b360fb74334")
PROLOGUE_STACK_IMMEDIATE = 0x4FA5  # sub esp, 0x10 -> sub esp, 0x40
CALLS = {0x504D: 0x40B0, 0x50B5: 0x13F0, 0x50C0: 0x1170,
         0x50D7: 0x2520, 0x50F8: 0x25F0}
ABSOLUTE_FIXUP = 0x5105
ABSOLUTE_RVA = 0x7E294
# Hypothetical guard ABI:
# __stdcall int guard(CStudioRender* renderer, mstudiomesh_t* mesh,
#                     const DecalVertex_t* packed_vertex);
# Returns 1 ONLY if every cache precondition is valid; 0 for safe direct path.
# All malformed model/material vertices MUST already be rejected by the
# separate DrawMultiBoneDecals-entry preflight, BEFORE this clone executes.


def u32(b, i):
    return struct.unpack_from("<I", b, i)[0]


def rel32(buf, pos, op, src, dest):
    buf[pos] = op
    struct.pack_into("<I", buf, pos + 1, (dest - src - 5) & 0xFFFFFFFF)


def verify_original(body):
    if len(body) != LENGTH or hashlib.sha256(body).hexdigest() != BODY_SHA256:
        raise ValueError("unexpected_entire_function")
    if body[PROLOGUE_STACK_IMMEDIATE - BEGIN] != 0x10:
        raise ValueError("unexpected_stack_frame")
    if body[SITE - BEGIN:CACHE_RESUME - BEGIN] != ORIGINAL_WINDOW:
        raise ValueError("unexpected_pre_cache_window")
    if u32(body, ABSOLUTE_FIXUP - BEGIN) != 0x10000000 + ABSOLUTE_RVA:
        raise ValueError("unexpected_absolute_reference")
    for site, target in CALLS.items():
        i = site - BEGIN
        if body[i] != 0xE8 or (site + 5 + u32(body, i + 1)) & 0xFFFFFFFF != target:
            raise ValueError("unexpected_original_call_%x" % site)


def clone_plan(body, module_va, clone_va, guard_va):
    """Generate offline relocated bytes only. No executable installation."""
    verify_original(body)
    if not all(0 < x <= 0xFFFFFFFF for x in (module_va, clone_va, guard_va)):
        raise ValueError("invalid_x86_address")
    if clone_va > 0xFFFFFFFF - (LENGTH + 128) or module_va > 0xFFFFFFFF - ABSOLUTE_RVA:
        raise ValueError("address_overflow")
    code = bytearray(body)
    code[PROLOGUE_STACK_IMMEDIATE - BEGIN] = 0x40
    # Reserve 0x30 additional bytes; the aligned 32-byte position/normal slot
    # fits within [ebp-0x40, ebp-0x11] and cannot overwrite existing locals.
    struct.pack_into("<I", code, ABSOLUTE_FIXUP - BEGIN, module_va + ABSOLUTE_RVA)
    for site, target in CALLS.items():
        rel32(code, site - BEGIN, 0xE8, clone_va + site - BEGIN, module_va + target)

    stub = bytearray()
    def emit(hexbytes):
        stub.extend(bytes.fromhex(hexbytes))
    def call(dest):
        pos = len(stub)
        emit("e800000000")
        rel32(stub, pos, 0xE8, clone_va + LENGTH + pos, dest)
    def jump(dest):
        pos = len(stub)
        emit("e900000000")
        rel32(stub, pos, 0xE9, clone_va + LENGTH + pos, dest)

    # Guard BEFORE SetBodyModelMesh. At site ESI still holds the mesh index;
    # EDX contains body index but is caller-saved, so reload on normal route.
    # push vertex=EBX; push mesh=[ebp-8]; push renderer=[ebp-4]
    emit("53ff75f8ff75fc")
    call(guard_va)
    emit("85c07400")             # test eax,eax; jz direct
    jz_at = len(stub) - 1
    # Native cache continuation restores all caller-saved tuple registers.
    emit("0fb753320fb74b360fb74334")  # EDX body, ECX mesh, EAX model
    jump(clone_va + CACHE_RESUME - BEGIN)
    direct_at = len(stub)
    # 16-byte-align scratch even if EBP is only 4-byte aligned on Win32.
    emit("8d45c083c00f83e0f0")
    jump(clone_va + DIRECT_RESUME - BEGIN)
    short_disp = direct_at - (jz_at + 1)
    if not 0 <= short_disp <= 127:
        raise ValueError("branch_out_of_range")
    stub[jz_at] = short_disp

    # Only 8 complete instructions' bytes are redirected; the intact cache
    # and CreateWorldVertex paths remain at their original clone offsets.
    patch = SITE - BEGIN
    code[patch:patch + len(ORIGINAL_WINDOW)] = b"\x90" * len(ORIGINAL_WINDOW)
    rel32(code, patch, 0xE9, clone_va + patch, clone_va + LENGTH)
    code.extend(stub)
    return bytes(code)


def inspect(data, *, module_va=0x10000000, clone_va=0x20000000,
            guard_va=0x30000000):
    sha = hashlib.sha256(data).hexdigest()
    if sha not in KNOWN_SAMPLES:
        raise ValueError("unknown_module_sha256")
    text_rva, raw_at, raw_size = text_span(data)
    start = BEGIN - text_rva
    if start < 0 or start + LENGTH > raw_size:
        raise ValueError("missing_function_extent")
    raw = data[raw_at + start:raw_at + start + LENGTH]
    clone = clone_plan(raw, module_va, clone_va, guard_va)
    return {
        "module_sha256": sha,
        "function_sha256": hashlib.sha256(raw).hexdigest(),
        "native_function_bytes": LENGTH,
        "prototype_bytes": len(clone),
        "guard_entry_rva": hex(SITE),
        "normal_cache_resumes_rva": hex(CACHE_RESUME),
        "direct_transform_resumes_rva": hex(DIRECT_RESUME),
        "aligned_stack_scratch": "32 bytes within [ebp-0x40,ebp-0x11]",
        "one_inner_dispatch": True,
        "whole_material_preflight_required": True,
        "live_installation_authorized": False
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dll", type=Path)
    args = parser.parse_args()
    print(json.dumps(inspect(args.dll.read_bytes()), indent=2))


if __name__ == "__main__":
    main()
