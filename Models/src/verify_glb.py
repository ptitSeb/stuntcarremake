"""Verify car.glb against StuntCarRacer shader contracts."""

import json
import os
import struct
import sys


GLB_PATH = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "car.glb")	# Models/car.glb

VALID_PREFIXES = (
    "paint",
    "chrome",
    "exhaust",
    "brushed",
    "cast",
    "tyre",
    "carbon",
    "padding",
    "rubber",
    "frame",
    "glow",
    "visor",
    "display",
    "plain",
)


def read_glb(path):
    with open(path, "rb") as f:
        data = f.read()
    magic, version, length = struct.unpack_from("<III", data, 0)
    assert magic == 0x46546C67 and version == 2, "Not a valid glTF 2.0 binary"
    offset = 12
    gltf_json = None
    bin_chunk = b""
    while offset < len(data):
        chunk_len, chunk_type = struct.unpack_from("<II", data, offset)
        offset += 8
        chunk_data = data[offset : offset + chunk_len]
        offset += chunk_len
        if chunk_type == 0x4E4F534A:
            gltf_json = json.loads(chunk_data.decode("utf-8"))
        elif chunk_type == 0x004E4942:
            bin_chunk = chunk_data
    return gltf_json, bin_chunk


def read_accessor(gltf, bin_chunk, acc_idx):
    acc = gltf["accessors"][acc_idx]
    bv = gltf["bufferViews"][acc["bufferView"]]
    base = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    stride = bv.get("byteStride", 0)

    comp_map = {5126: ("f", 4), 5123: ("H", 2), 5125: ("I", 4), 5121: ("B", 1)}
    type_counts = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}
    fmt_char, comp_size = comp_map[acc["componentType"]]
    n_comp = type_counts[acc["type"]]
    elem_size = comp_size * n_comp
    step = stride if stride else elem_size

    out = []
    for i in range(acc["count"]):
        vals = struct.unpack_from(f"<{n_comp}{fmt_char}", bin_chunk, base + i * step)
        out.append(vals[0] if n_comp == 1 else vals)
    return out


def main():
    gltf, bin_chunk = read_glb(GLB_PATH)
    nodes = {n.get("name", f"node_{i}"): n for i, n in enumerate(gltf.get("nodes", []))}

    assert not gltf.get("cameras"), f"Unexpected cameras: {gltf.get('cameras')}"
    assert not gltf.get("extensionsUsed", []) or "KHR_lights_punctual" not in gltf.get("extensionsUsed", []), "Unexpected lights"

    for req in ["wheel_front", "wheel_rear", "car_body"] + [f"flame_{i}" for i in range(1, 9)]:
        assert req in nodes, f"Missing required node: {req}"

    def check_wheel(name, expected_t, expected_r):
        n = nodes[name]
        t = n.get("translation", [0.0, 0.0, 0.0])
        assert all(abs(a - b) < 1e-4 for a, b in zip(t, expected_t)), f"{name} translation {t} != {expected_t}"
        r = n.get("extras", {}).get("scr_radius")
        assert r is not None and abs(r - expected_r) < 1e-4, f"{name} scr_radius {r} != {expected_r}"
        mesh = gltf["meshes"][n["mesh"]]
        ys = []
        for prim in mesh["primitives"]:
            pos = read_accessor(gltf, bin_chunk, prim["attributes"]["POSITION"])
            ys.extend(p[1] for p in pos)
        bottom_y = min(ys) + t[1]
        assert abs(bottom_y - (-0.405)) < 0.003, f"{name} bottom Y {bottom_y:.4f} != -0.405"
        print(f"  {name}: translation={t}, scr_radius={r}, bottom_y={bottom_y:.4f} m")

    print("Checking wheels:")
    check_wheel("wheel_front", [0.56, -0.165, 1.28], 0.24)
    check_wheel("wheel_rear", [0.59, -0.055, -1.28], 0.35)

    print("Checking flame empties:")
    for i in range(1, 9):
        n = nodes[f"flame_{i}"]
        r = n.get("extras", {}).get("scr_radius")
        assert r is not None and abs(r - 0.025) < 1e-4, f"flame_{i} scr_radius {r} != 0.025"
    print("  flame_1..flame_8 present with scr_radius=0.025")

    total_tris = 0
    exhaust_vs = []
    tyre_us, tyre_vs = [], []
    mats = gltf.get("materials", [])
    for m in mats:
        mname = m["name"]
        assert any(mname.startswith(p) for p in VALID_PREFIXES), f"Invalid material prefix: {mname}"

    for mesh in gltf.get("meshes", []):
        for prim in mesh["primitives"]:
            idx_acc = prim.get("indices")
            if idx_acc is not None:
                total_tris += gltf["accessors"][idx_acc]["count"] // 3
            else:
                total_tris += gltf["accessors"][prim["attributes"]["POSITION"]]["count"] // 3
            mat_name = mats[prim["material"]]["name"] if "material" in prim else ""
            if "TEXCOORD_0" in prim["attributes"]:
                uvs = read_accessor(gltf, bin_chunk, prim["attributes"]["TEXCOORD_0"])
                if mat_name.startswith("exhaust"):
                    exhaust_vs.extend(uv[1] for uv in uvs)
                elif mat_name.startswith("tyre"):
                    tyre_us.extend(uv[0] for uv in uvs)
                    tyre_vs.extend(uv[1] for uv in uvs)

    assert total_tris <= 150000, f"Triangle budget exceeded: {total_tris}"
    print(f"Total triangles (body + front wheel + rear wheel): {total_tris:,} / 150,000")
    print(f"Materials ({len(mats)}): {[m['name'] for m in mats]}")
    if exhaust_vs:
        print(f"Exhaust glTF UV V range: [{min(exhaust_vs):.3f}, {max(exhaust_vs):.3f}] (expected ~[0.0, >1.0])")
    if tyre_vs:
        print(f"Tyre glTF UV U range: [{min(tyre_us):.3f}, {max(tyre_us):.3f}], V range: [{min(tyre_vs):.3f}, {max(tyre_vs):.3f}]")
    print("ALL CHECKS PASSED")


if __name__ == "__main__":
    main()
