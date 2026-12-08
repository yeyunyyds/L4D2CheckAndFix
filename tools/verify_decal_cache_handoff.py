"""Read-only verification of the exact L4D2 Decal cache-failure handoff.

This is an offline fingerprint/evidence utility, NOT a detour installer. It
intentionally rejects unknown module hashes even if individual opcodes match.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
from pathlib import Path

# Previously supplied, known-research-only x86 DLLs. NOT a release allowlist.
KNOWN_SAMPLES = {
    "a7efe8304d0e0bb5cfa87193d234670ea59ead1323d43a10da60b2fbd6f65d14": "crash sample",
    "3f5f5b0f539e8ad22bcfc4381be41571257c0c29e8061057682f9b8525ca7b85": "earlier modified sample",
}

# Engine RVAs, verified by disassembling the crash sample. Exact bytes are
# intentionally narrower than whole-function matching; no patch is authorized.
ANCHORS = {
    "cache_tuple_assignment": (0x40BD, "8981b83538008991bc35380089b1c0353800"),
    "body_negative_to_clear": (0x40CF, "85c07878"),
    "body_count_to_clear": (0x40D3, "3b81ac3538007d70"),
    "model_count_to_clear": (0x40ED, "3b500c7d59"),
    "mesh_count_to_clear": (0x40FB, "3b74900c8d04907d47"),
    "clear_world_cache": (0x415F, "c781cc35380000000000"),
    "world_cache_null_to_miss": (0x5052, "8b86cc35380085c07451"),
    "miss_to_unguarded_setup": (0x50AD, "8b55f86a00528bcee836c3ffff"),
    "setup_nested_model_pointer": (0x1409, "8b14968bb1c03538008d04808b0482"),
    "post_setup_create_world_vertex": (0x50BA, "8b45f4508bcee8abc0ffff"),
}


def _u16(data: bytes, off: int) -> int:
    return struct.unpack_from("<H", data, off)[0]


def _u32(data: bytes, off: int) -> int:
    return struct.unpack_from("<I", data, off)[0]


def text_span(data: bytes) -> tuple[int, int, int]:
    """Return .text virtual RVA, raw file offset, raw byte count for x86 PE."""
    if len(data) < 0x100 or data[:2] != b"MZ":
        raise ValueError("not_mz")
    pe = _u32(data, 0x3C)
    if pe > len(data) - 24 or data[pe:pe + 4] != b"PE\0\0":
        raise ValueError("not_pe")
    coff = pe + 4
    if _u16(data, coff) != 0x014C:
        raise ValueError("not_x86")
    section_count = _u16(data, coff + 2)
    optional_size = _u16(data, coff + 16)
    opt = coff + 20
    if opt + optional_size > len(data) or _u16(data, opt) != 0x10B:
        raise ValueError("not_pe32")
    first_section = opt + optional_size
    if first_section + section_count * 40 > len(data):
        raise ValueError("bad_sections")
    for i in range(section_count):
        section = first_section + i * 40
        if data[section:section + 8].rstrip(b"\0") == b".text":
            rva = _u32(data, section + 12)
            raw_size = _u32(data, section + 16)
            raw_offset = _u32(data, section + 20)
            if raw_offset > len(data) or raw_size > len(data) - raw_offset:
                raise ValueError("bad_text_extent")
            return rva, raw_offset, raw_size
    raise ValueError("missing_text")


def inspect(data: bytes, *, require_known_identity: bool = True) -> dict:
    sha = hashlib.sha256(data).hexdigest()
    result = {
        "sha256": sha,
        "sample": KNOWN_SAMPLES.get(sha),
        "identity_verified": sha in KNOWN_SAMPLES,
        "instruction_contract_verified": False,
        "read_only": True,
        "runtime_patch_authorized": False,
        "errors": [],
    }
    try:
        rva, offset, raw_size = text_span(data)
    except (ValueError, struct.error) as e:
        result["errors"].append(str(e))
        return result
    if require_known_identity and sha not in KNOWN_SAMPLES:
        result["errors"].append("unknown_sha256")
    failed = []
    for name, (at, opcodes) in ANCHORS.items():
        want = bytes.fromhex(opcodes)
        pos = at - rva
        if pos < 0 or pos + len(want) > raw_size or data[offset + pos:offset + pos + len(want)] != want:
            failed.append(name)
    result["failed_anchors"] = failed
    if failed:
        result["errors"].append("opcode_contract_mismatch")
    result["instruction_contract_verified"] = not failed
    result["handoff"] = {
        "set_body_model_mesh_rva": "0x40B0",
        "invalid_tuple_clears_cache_rva": "0x414B",
        "null_world_index_branch_rva": "0x505A",
        "cache_miss_target_rva": "0x50AD",
        "setup_call_rva": "0x50B5",
        "setup_target_rva": "0x13F0",
        "faulting_null_read_rva": "0x1415",
        "unsafe_to_return_from_setup_alone": True,
    }
    result["accepted_as_historical_evidence"] = not result["errors"]
    return result


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dll", type=Path, help="Unmodified x86 studiorender.dll sample")
    args = parser.parse_args()
    print(json.dumps(inspect(args.dll.read_bytes()), indent=2))


if __name__ == "__main__":
    main()
