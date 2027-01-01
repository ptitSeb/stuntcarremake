"""Verify cockpit.glb against StuntCarRacer shader contracts."""

import json
import math
import os
import struct


GLB_PATH = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "cockpit.glb")	# Models/cockpit.glb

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
    magic, version, _ = struct.unpack_from("<III", data, 0)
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
    step = stride if stride else comp_size * n_comp
    out = []
    for i in range(acc["count"]):
        vals = struct.unpack_from(f"<{n_comp}{fmt_char}", bin_chunk, base + i * step)
        out.append(vals[0] if n_comp == 1 else vals)
    return out


def dist3(a, b):
    return math.sqrt(sum((x - y) ** 2 for x, y in zip(a, b)))


def main():
    gltf, bin_chunk = read_glb(GLB_PATH)
    nodes = {n.get("name", f"node_{i}"): n for i, n in enumerate(gltf.get("nodes", []))}

    assert not gltf.get("cameras"), f"Unexpected cameras: {gltf.get('cameras')}"
    assert not gltf.get("extensionsUsed", []) or "KHR_lights_punctual" not in gltf.get("extensionsUsed", []), "Unexpected lights"

    for req in ["frame_top", "display", "cockpit_wheel", "cockpit_arms", "cockpit_body", "steering_wheel", "speed_needle", "revs_needle", "height_needle"] + [f"flame_{i}" for i in range(1, 9)]:
        assert req in nodes, f"Missing required node: {req}"

    # 1. Check display 4:1 aspect ratio and glTF UVs
    disp_prim = gltf["meshes"][nodes["display"]["mesh"]]["primitives"][0]
    disp_pos = read_accessor(gltf, bin_chunk, disp_prim["attributes"]["POSITION"])
    disp_uv = read_accessor(gltf, bin_chunk, disp_prim["attributes"]["TEXCOORD_0"])
    xs = [p[0] for p in disp_pos]
    width = max(xs) - min(xs)
    # (the instruments texture's top half: v 0 to 0.5; the lap-time display has the bottom half)
    top_pts = [p for p, uv in zip(disp_pos, disp_uv) if uv[1] < 0.25]
    bot_pts = [p for p, uv in zip(disp_pos, disp_uv) if uv[1] > 0.25]
    height = dist3(top_pts[0], [p for p in bot_pts if abs(p[0] - top_pts[0][0]) < 1e-4][0])
    aspect = width / height
    assert abs(aspect - 4.0) < 0.01, f"Display aspect ratio {aspect:.4f} != 4.0"
    u_vals = [uv[0] for uv in disp_uv]
    v_vals = [uv[1] for uv in disp_uv]
    assert abs(min(u_vals)) < 1e-4 and abs(max(u_vals) - 1.0) < 1e-4
    assert abs(min(v_vals)) < 1e-4 and abs(max(v_vals) - 0.5) < 1e-4
    print(f"Display: width={width:.4f}m, height={height:.4f}m, aspect={aspect:.4f}:1, UVs=[0..1] by [0..0.5]")

    # 2. Check frame_top UVs: U around (0..1), V along left->right (0..1)
    ft_prim = gltf["meshes"][nodes["frame_top"]["mesh"]]["primitives"][0]
    ft_uv = read_accessor(gltf, bin_chunk, ft_prim["attributes"]["TEXCOORD_0"])
    ft_u = [uv[0] for uv in ft_uv]
    ft_v = [uv[1] for uv in ft_uv]
    assert abs(min(ft_v)) < 1e-4 and abs(max(ft_v) - 1.0) < 1e-4, f"frame_top V range {[min(ft_v), max(ft_v)]}"
    print(f"frame_top: U=[{min(ft_u):.3f}, {max(ft_u):.3f}], V=[{min(ft_v):.3f}, {max(ft_v):.3f}]")

    # 3. Check cockpit_wheel & cockpit_arms
    cw = nodes["cockpit_wheel"]
    ca = nodes["cockpit_arms"]
    assert abs(cw.get("extras", {}).get("scr_radius", 0.0) - 0.13) < 1e-4
    assert abs(ca.get("extras", {}).get("scr_hub_inset", 0.0) - 0.08) < 1e-4
    print(f"cockpit_wheel: translation={cw.get('translation')}, scr_radius={cw['extras']['scr_radius']}")
    print(f"cockpit_arms: translation={ca.get('translation')}, scr_hub_inset={ca['extras']['scr_hub_inset']}")

    # 4. Check flames, materials, triangle count
    for i in range(1, 9):
        assert abs(nodes[f"flame_{i}"].get("extras", {}).get("scr_radius", 0.0) - 0.029) < 1e-4
    print("flame_1..flame_8 present with scr_radius=0.029")

    mats = gltf.get("materials", [])
    for m in mats:
        assert any(m["name"].startswith(p) for p in VALID_PREFIXES), f"Invalid material prefix: {m['name']}"

    total_tris = 0
    exhaust_vs = []
    for mesh in gltf.get("meshes", []):
        for prim in mesh["primitives"]:
            idx_acc = prim.get("indices")
            total_tris += (gltf["accessors"][idx_acc]["count"] if idx_acc is not None else gltf["accessors"][prim["attributes"]["POSITION"]]["count"]) // 3
            mat_name = mats[prim["material"]]["name"] if "material" in prim else ""
            if mat_name.startswith("exhaust") and "TEXCOORD_0" in prim["attributes"]:
                uvs = read_accessor(gltf, bin_chunk, prim["attributes"]["TEXCOORD_0"])
                exhaust_vs.extend(uv[1] for uv in uvs)

    assert total_tris <= 300000, f"Cockpit triangle budget exceeded: {total_tris}"
    print(f"Total triangles: {total_tris:,} / 300,000")
    print(f"Materials ({len(mats)}): {[m['name'] for m in mats]}")
    if exhaust_vs:
        print(f"Exhaust glTF UV V range: [{min(exhaust_vs):.3f}, {max(exhaust_vs):.3f}]")
    print("ALL COCKPIT CHECKS PASSED")


if __name__ == "__main__":
    main()
