"""Offline VPK1/MDL49/VVD4 decal cache-capacity risk audit; never loads game code.

Only embedded-data VPKs are supported; unsupported layouts fail closed.
Counts are potential distinct cache mesh reservations, not observed cache use.
"""
import argparse
import json
import struct
import zipfile
from pathlib import Path

CACHE_INDEX_SLOTS = 65536  # uint16 m_FirstIndex/VertexIndex, MAXSTUDIOVERTS
MODEL_SIZE = 148
MESH_SIZE = 116


def u32(data, offset):
    if offset < 0 or offset + 4 > len(data):
        raise ValueError("field_out_of_bounds")
    return struct.unpack_from("<I", data, offset)[0]


def i32(data, offset):
    n = u32(data, offset)
    return n if n < 0x80000000 else n - 0x100000000


def files_from_vpk(data):
    if len(data) < 12 or u32(data, 0) != 0x55AA1234 or u32(data, 4) != 1:
        raise ValueError("unsupported_vpk")
    tree_end = 12 + u32(data, 8)
    if tree_end > len(data):
        raise ValueError("bad_tree_extent")
    offset = 12
    output = {}

    def read_name():
        nonlocal offset
        at = data.find(b"\0", offset, tree_end)
        if at < 0:
            raise ValueError("invalid_vpk_name")
        s = data[offset:at].decode("utf-8", "replace")
        offset = at + 1
        return s

    while offset < tree_end:
        ext = read_name()
        if not ext:
            break
        while True:
            folder = read_name()
            if not folder:
                break
            while True:
                stem = read_name()
                if not stem:
                    break
                if offset + 18 > tree_end:
                    raise ValueError("bad_tree_entry")
                _, preload, archive, start, count, term = struct.unpack_from("<IHHIIH", data, offset)
                offset += 18
                if term != 0xFFFF or archive != 0x7FFF:
                    raise ValueError("unsupported_vpk_storage")
                if offset + preload > tree_end:
                    raise ValueError("invalid_preload")
                first = data[offset:offset+preload]
                offset += preload
                begin = tree_end + start
                if begin < tree_end or begin + count > len(data):
                    raise ValueError("bad_vpk_file_extent")
                output[f"{folder}/{stem}.{ext}"] = first + data[begin:begin + count]
    if offset != tree_end:
        raise ValueError("incomplete_vpk_directory")
    return output


def analyze_mdl(mdl, vvd):
    if mdl[:4] != b"IDST" or u32(mdl, 4) != 49:
        raise ValueError("unsupported_mdl")
    if vvd[:4] != b"IDSV" or u32(vvd, 4) != 4:
        raise ValueError("unsupported_vvd")
    if u32(mdl, 8) != u32(vvd, 8):
        raise ValueError("model_checksum_mismatch")
    if u32(mdl, 76) != len(mdl):
        raise ValueError("invalid_mdl_length")
    nbody = u32(mdl, 232)
    body_at = u32(mdl, 236)
    if nbody == 0 or nbody > 1024 or body_at + nbody * 16 > len(mdl):
        raise ValueError("invalid_bodyparts")
    lods = u32(vvd, 12)
    if lods < 1 or lods > 8:
        raise ValueError("invalid_vvd_lods")
    lod_vertices = [u32(vvd, 16 + i * 4) for i in range(lods)]
    running, max_mesh, mesh_count, flex_meshes = 0, 0, 0, 0
    crossing = None
    variants = []
    for body in range(nbody):
        part = body_at + body * 16
        nmodels, model_relative = u32(mdl, part+4), i32(mdl, part+12)
        if nmodels < 1 or nmodels > 1024:
            raise ValueError("invalid_models")
        if nmodels != 1:
            variants.append(body)
        # Default body=0 selects model index 0 in the Source setup logic.
        model = part + model_relative
        if model < 0 or model + MODEL_SIZE > len(mdl):
            raise ValueError("bad_model_extent")
        meshes, mesh_relative = u32(mdl, model+72), i32(mdl, model+76)
        if meshes > 4096:
            raise ValueError("invalid_meshes")
        mesh_begin = model + mesh_relative
        if mesh_begin < 0 or mesh_begin + meshes * MESH_SIZE > len(mdl):
            raise ValueError("bad_mesh_extent")
        for mesh_id in range(meshes):
            mesh = mesh_begin + mesh_id*MESH_SIZE
            count, flex_count = u32(mdl, mesh+8), u32(mdl, mesh+16)
            before = running
            running += count
            max_mesh = max(max_mesh, count)
            mesh_count += 1
            flex_meshes += int(flex_count != 0)
            if crossing is None and running > CACHE_INDEX_SLOTS:
                crossing = {"body": body, "model": 0, "mesh": mesh_id,
                            "before": before, "after": running,
                            "vertex_count": count}
    return {
        "model_name": mdl[12:76].split(b"\0")[0].decode("utf-8", "replace"),
        "bodyparts": nbody, "selected_models": nbody, "mesh_count": mesh_count,
        "meshes_with_flex": flex_meshes, "max_single_mesh_vertices": max_mesh,
        "default_body_selected_mesh_vertex_sum": running,
        "vvd_lod_vertex_counts": lod_vertices,
        "cache_index_slots": CACHE_INDEX_SLOTS,
        "first_potential_cumulative_crossing": crossing,
        "multiple_model_bodyparts": variants,
        "measured_runtime_cache_usage": None,
        "warning": ("Potential maximum mesh reservations, NOT observed per-draw reservations; "
                    "SetupComputation reserves only meshes reached in that draw. "
                    "Each bodypart with multiple model choices is evaluated at model 0."),
    }


def analyze_vpk(vpk):
    contents = files_from_vpk(vpk)
    output = {}
    for name, mdl in contents.items():
        if not name.startswith("models/survivors/") or not name.endswith(".mdl"):
            continue
        partner = name[:-4] + ".vvd"
        if partner not in contents:
            raise ValueError("missing_vvd_for_" + name)
        output[name] = analyze_mdl(mdl, contents[partner])
    if not output:
        raise ValueError("missing_survivor_model")
    return output


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("file", type=Path, help="VPK1 or ZIP containing one VPK1")
    args = parser.parse_args()
    if args.file.suffix.lower() == ".zip":
        with zipfile.ZipFile(args.file) as z:
            choices = [n for n in z.namelist() if n.lower().endswith(".vpk")]
            if len(choices) != 1:
                raise ValueError("expected_one_vpk_in_zip")
            data = z.read(choices[0])
    else:
        data = args.file.read_bytes()
    print(json.dumps(analyze_vpk(data), indent=2))


if __name__ == "__main__":
    main()
