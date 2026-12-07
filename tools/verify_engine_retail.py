#!/usr/bin/env python3
"""Offline exact retail sample verification. Does not execute or change DLLs."""
import argparse
import hashlib
import json
import struct
from pathlib import Path

PROFILES = json.loads(Path(__file__).with_name("engine_retail_profiles.json").read_text(encoding="utf-8"))

def inspect(path, name):
    data = path.read_bytes()
    profile = PROFILES[name]
    digest = hashlib.sha256(data).hexdigest()
    if digest != profile["sha256"] or len(data) != profile["size"]:
        raise ValueError(f"{name}: unknown exact file identity {digest}")
    pe = struct.unpack_from("<I", data, 0x3c)[0]
    if data[:2] != b"MZ" or data[pe:pe+4] != b"PE\x00\x00":
        raise ValueError("invalid PE")
    machine, count, stamp = struct.unpack_from("<HHI", data, pe+4)
    optional_size = struct.unpack_from("<H", data, pe+20)[0]
    opt = pe+24
    magic = struct.unpack_from("<H", data, opt)[0]
    base = struct.unpack_from("<I", data, opt+28)[0]
    size = struct.unpack_from("<I", data, opt+56)[0]
    if (machine, stamp, magic, base, size) != (0x14c, profile["timestamp"], 0x10b, 0x10000000, profile["image_size"]):
        raise ValueError(f"{name}: PE identity mismatch")
    sections = []
    for i in range(count):
        pos = opt+optional_size+i*40
        sec = data[pos:pos+8].rstrip(b"\x00")
        virt, rva, raw, off = struct.unpack_from("<IIII", data, pos+8)
        sections.append((sec, rva, min(virt,raw), off))
    checks = []
    for label, rva, signature in profile["sites"]:
        expected = bytes.fromhex(signature)
        offsets = [off+rva-start for sec,start,size,off in sections
                   if sec == b".text" and start <= rva and rva+len(expected) <= start+size]
        if len(offsets) != 1 or data[offsets[0]:offsets[0]+len(expected)] != expected:
            raise ValueError(f"{name}: {label} evidence mismatch")
        checks.append({"name":label,"rva":hex(rva),"bytes":len(expected)})
    return {"module":name,"sha256":digest,"size":len(data),"checks":checks}

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in PROFILES:
        parser.add_argument("--"+name,type=Path,required=name in ("shader", "studio"))
    args = parser.parse_args()
    print(json.dumps({"mode":"offline_exact_sample_only","modules":[inspect(getattr(args,n),n) for n in PROFILES if getattr(args,n)]},indent=2))

if __name__ == "__main__":
    main()
