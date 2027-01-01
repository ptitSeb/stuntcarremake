"""Build a rugged 80s/90s tubular V8 stunt car (car.blend + car.glb) and render previews."""

import math
import os
import bpy
import bmesh
from mathutils import Vector, Matrix
from mathutils.bvhtree import BVHTree


# Models/src holds this script and the .blend; the game's .glb goes in Models, the renders in Models/previews
OUT_DIR = os.path.dirname(os.path.abspath(__file__))
MODELS_DIR = os.path.dirname(OUT_DIR)
PREVIEW_DIR = os.path.join(MODELS_DIR, "previews")
BLEND_PATH = os.path.join(OUT_DIR, "car.blend")
GLB_PATH = os.path.join(MODELS_DIR, "car.glb")

# The rear end, in game units (cm). The axle, brakes, differential and spoiler all follow the wheel.
GROUND = -40.5          # where the tyres stand; the game relies on it
HIGH_RAKE = 2.4         # degrees the whole body leans nose down, about the front axle, which lifts its tail
REAR = {
    "radius": 35.0,     # of the tyre
    "width": 40.0,
    "gap": 12.0,        # from the top of the tyre to the spoiler
    "lead": -112.0,     # the spoiler's leading edge, along the car (further back is more negative)
    "chord": 34.0,      # the spoiler, front to back
    "span": 81.0,       # half its width
    "tilt": 0.22,       # how far its trailing edge is raised (radians)
    "plate_up": 5.5,    # its end plates: how far above the wing's plane (through both its edges),
    "plate_down": 5.0,  # how far below it,
    "plate_corner": 3.5,    # and how round their corners are
    "strut": 3.4,       # the thickness of its supports, seen from the back
    "strut_fillet": 4.0,    # how far they flare out where they meet the wing and the tail
}


FRONT = {
    "radius": 24.0,
    "width": 24.0,
    "inside": 44.0,     # from the middle of the car to the tyre's inside face, which stays put
}


# The mouth of the nose cone: the outside of its lip
NOSE = {
    "front": 174.0,     # where the lip starts, along the car
    "half_width": 17.5,
    "bottom": -26.0,
    "top": -12.0,
    "lip": 1.5,         # the radius the edge is rolled to
    "grille": 4.5,      # how far back the grille is
    "spacing": 1.7,     # between its wires
    "wire": 0.22,       # their radius
    "oval": 2.6,        # 2 is an ellipse, more is squarer
    "rake": 10.0,       # degrees the face leans forward, the body's own lean included: its top edge is in front of its bottom one
    "band": 7.5,        # the width of the white band round the mouth,
    "stripe": 4.0,      # half the width of the white stripe from it along the red top,
    "deck": 119.0,      # where the stripe opens out into the white deck,
    "deck_back": -41.0, # where the deck closes in again to a stripe, behind the cockpit,
    "tail": -152.0,     # the tail, which has a band round it too,
    "sweep": 9.0,       # and the radius of the curves where they meet
}


# The cockpit's opening, and the dashboard in front of it
COCKPIT = {
    "half_width": 26.5,
    "back": -30.0,
    "front": 35.0,
    "corner": 10.0,
    "floor": -2.0,
    "bar": 36.0,        # the height of the cage's cross bar, with the dashboard under it
}


def front_hub(side=1):
    return (side * (FRONT["inside"] + FRONT["width"] * 0.5), GROUND + FRONT["radius"], 128.0)


def rear_axle_y():
    return GROUND + REAR["radius"]

# Game coordinate (cm) -> Blender (m): X_bl = X_g/100, Y_bl = -Z_g/100, Z_bl = Y_g/100
def g2b(xg, yg, zg):
    return Vector((xg / 100.0, -zg / 100.0, yg / 100.0))


def srgb_to_linear(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def hex_rgba(hex_rgb):
    r = srgb_to_linear(((hex_rgb >> 16) & 0xFF) / 255.0)
    g = srgb_to_linear(((hex_rgb >> 8) & 0xFF) / 255.0)
    b = srgb_to_linear((hex_rgb & 0xFF) / 255.0)
    return (r, g, b, 1.0)


def make_material(name, hex_rgb, metallic=0.0, roughness=0.5, fixed_colour=False):
    mat = bpy.data.materials.new(name=name)
    if mat.node_tree is None:
        mat.use_nodes = True
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links
    nodes.clear()

    out = nodes.new("ShaderNodeOutputMaterial")
    out.location = (280, 0)
    bsdf = nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.location = (0, 0)
    bsdf.inputs["Base Color"].default_value = hex_rgba(hex_rgb)
    bsdf.inputs["Metallic"].default_value = metallic
    bsdf.inputs["Roughness"].default_value = roughness
    links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    if fixed_colour:
        mat["scr_fixed_colour"] = 1
    return mat


def ensure_material_slot(obj, mat):
    for idx, m in enumerate(obj.data.materials):
        if m == mat:
            return idx
    obj.data.materials.append(mat)
    return len(obj.data.materials) - 1


def create_mesh_object(name, bm, mat, location=(0.0, 0.0, 0.0), smooth=True):
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    for f in bm.faces:
        f.smooth = smooth
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    obj.location = location
    bpy.context.collection.objects.link(obj)
    if mat is not None:
        obj.data.materials.append(mat)
    return obj


def join_into_target(target_obj, part_objs):
    """Join part_objs into target_obj without modifying target_obj's origin/location."""
    bpy.ops.object.select_all(action="DESELECT")
    target_obj.select_set(True)
    for p in part_objs:
        p.select_set(True)
    bpy.context.view_layer.objects.active = target_obj
    bpy.ops.object.join()


def add_lathe_x_to_bm(bm, uv_layer, profile_rx, segments, mat_index=0, uv_mode="standard"):
    """Revolve profile [(r, x_offset), ...] around local X axis into bm with clean UVs."""
    m = len(profile_rx)
    if m < 2:
        return

    # Compute normalized v coordinates along profile
    if uv_mode == "tyre":
        dists = [0.0]
        for j in range(1, m):
            dr = profile_rx[j][0] - profile_rx[j - 1][0]
            dx = profile_rx[j][1] - profile_rx[j - 1][1]
            dists.append(dists[-1] + math.hypot(dr, dx))
        total = max(dists[-1], 1e-6)
        # Blender's glTF export flips V (v_gltf = 1 - v_blender): set it reversed here so that in the
        # .glb V = 0 is the inner sidewall (-X) and V = 1 the outer (+X), as the game requires
        v_vals = [1.0 - d / total for d in dists]
    else:
        v_vals = [j / (m - 1) for j in range(m)]

    rings = []
    for r, x in profile_rx:
        if r <= 1e-5:
            rings.append([bm.verts.new((x, 0.0, 0.0))])
        else:
            ring = []
            for i in range(segments):
                a = 2.0 * math.pi * i / segments
                ring.append(bm.verts.new((x, r * math.cos(a), r * math.sin(a))))
            rings.append(ring)

    for j in range(m - 1):
        r0, r1 = rings[j], rings[j + 1]
        v0, v1 = v_vals[j], v_vals[j + 1]
        if len(r0) == 1 and len(r1) == 1:
            continue
        elif len(r0) == 1:
            pole = r0[0]
            for i in range(segments):
                i_next = (i + 1) % segments
                u0, u1 = i / segments, (i + 1) / segments
                f = bm.faces.new((pole, r1[i], r1[i_next]))
                f.material_index = mat_index
                f.loops[0][uv_layer].uv = ((u0 + u1) * 0.5, v0)
                f.loops[1][uv_layer].uv = (u0, v1)
                f.loops[2][uv_layer].uv = (u1, v1)
        elif len(r1) == 1:
            pole = r1[0]
            for i in range(segments):
                i_next = (i + 1) % segments
                u0, u1 = i / segments, (i + 1) / segments
                f = bm.faces.new((r0[i], pole, r0[i_next]))
                f.material_index = mat_index
                f.loops[0][uv_layer].uv = (u0, v0)
                f.loops[1][uv_layer].uv = ((u0 + u1) * 0.5, v1)
                f.loops[2][uv_layer].uv = (u1, v0)
        else:
            for i in range(segments):
                i_next = (i + 1) % segments
                u0, u1 = i / segments, (i + 1) / segments
                f = bm.faces.new((r0[i], r1[i], r1[i_next], r0[i_next]))
                f.material_index = mat_index
                f.loops[0][uv_layer].uv = (u0, v0)
                f.loops[1][uv_layer].uv = (u0, v1)
                f.loops[2][uv_layer].uv = (u1, v1)
                f.loops[3][uv_layer].uv = (u1, v0)


def create_lathe_axis(name, profile_ra, origin, axis, segments, mat, uv_mode="standard"):
    """Revolve [(r, along_axis), ...] around arbitrary axis through origin."""
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.verify()
    add_lathe_x_to_bm(bm, uv_layer, profile_ra, segments, mat_index=0, uv_mode=uv_mode)

    ax = Vector(axis).normalized()
    quat = Vector((1.0, 0.0, 0.0)).rotation_difference(ax)
    rot_m = quat.to_matrix().to_4x4()
    bmesh.ops.transform(bm, matrix=Matrix.Translation(origin) @ rot_m, verts=bm.verts[:])
    return create_mesh_object(name, bm, mat, smooth=True)


def catmull_rom(points, steps_per_seg):
    n = len(points)
    if n < 3 or steps_per_seg <= 1:
        return [Vector(p) for p in points]
    pts = [Vector(p) for p in points]
    out = []
    for i in range(n - 1):
        p1 = pts[i]
        p2 = pts[i + 1]
        p0 = (2.0 * p1 - p2) if i == 0 else pts[i - 1]
        p3 = (2.0 * p2 - p1) if (i + 2 >= n) else pts[i + 2]
        for s in range(steps_per_seg):
            t = s / steps_per_seg
            t2 = t * t
            t3 = t2 * t
            val = 0.5 * (
                (2.0 * p1)
                + (-p0 + p2) * t
                + (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3) * t2
                + (-p0 + 3.0 * p1 - 3.0 * p2 + p3) * t3
            )
            out.append(val)
    out.append(pts[-1])
    return out


def any_perp(d):
    ref = Vector((0.0, 0.0, 1.0)) if abs(d.z) < 0.9 else Vector((1.0, 0.0, 0.0))
    return d.cross(ref).normalized()


def create_swept_tube(
    name,
    points,
    r_start,
    r_end=None,
    sides=14,
    mat=None,
    smooth_steps=0,
    cap_start=False,
    cap_end=False,
    uv_mode="standard",
    bevel_end=False,
):
    """Parallel-transport swept tube with clean UVs (no twist)."""
    if r_end is None:
        r_end = r_start
    path = catmull_rom(points, smooth_steps) if smooth_steps > 1 else [Vector(p) for p in points]
    n = len(path)
    if n < 2:
        return None

    tangents = []
    along = [0.0]
    for i in range(n):
        if i == 0:
            d = path[1] - path[0]
        elif i == n - 1:
            d = path[-1] - path[-2]
        else:
            d = path[i + 1] - path[i - 1]
        tangents.append(d.normalized() if d.length > 1e-8 else Vector((0, 0, 1)))
        if i > 0:
            along.append(along[-1] + (path[i] - path[i - 1]).length)

    total = max(along[-1], 1e-6)
    sides_vec = [any_perp(tangents[0])]
    for i in range(1, n):
        proj = sides_vec[-1] - tangents[i] * sides_vec[-1].dot(tangents[i])
        sides_vec.append(proj.normalized() if proj.length > 1e-6 else any_perp(tangents[i]))
    ups = [tangents[i].cross(sides_vec[i]).normalized() for i in range(n)]

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.verify()

    rings = []
    for i in range(n):
        t = along[i] / total
        r = r_start + (r_end - r_start) * t
        if bevel_end and i == n - 1:
            r *= 1.08
        ring = []
        for s in range(sides):
            a = 2.0 * math.pi * s / sides
            pos = path[i] + (sides_vec[i] * math.cos(a) + ups[i] * math.sin(a)) * r
            ring.append(bm.verts.new(pos))
        rings.append(ring)

    for i in range(n - 1):
        if uv_mode == "exhaust":
            # Blender glTF exporter flips V (v_gltf = 1 - v_blender).
            # Setting v_blender = 1 - along_m * 10 gives v_gltf = along_m * 10 (0 at engine, +len*10 at outlet).
            v0 = 1.0 - along[i] * 10.0
            v1 = 1.0 - along[i + 1] * 10.0
        else:
            v0 = along[i] / 0.14
            v1 = along[i + 1] / 0.14

        for s in range(sides):
            s_next = (s + 1) % sides
            u0, u1 = s / sides, (s + 1) / sides
            f = bm.faces.new((rings[i][s], rings[i + 1][s], rings[i + 1][s_next], rings[i][s_next]))
            f.loops[0][uv_layer].uv = (u0, v0)
            f.loops[1][uv_layer].uv = (u0, v1)
            f.loops[2][uv_layer].uv = (u1, v1)
            f.loops[3][uv_layer].uv = (u1, v0)

    if cap_start:
        f = bm.faces.new(list(reversed(rings[0])))
        for lp in f.loops:
            lp[uv_layer].uv = (0.5, 0.5)
    if cap_end:
        f = bm.faces.new(rings[-1])
        for lp in f.loops:
            lp[uv_layer].uv = (0.5, 0.5)

    return create_mesh_object(name, bm, mat, smooth=True)


def create_rounded_box(name, center, half_size, radius, mat, segments=3, rot_euler=(0.0, 0.0, 0.0), uv_scale=0.14):
    """Create a bevelled box with smooth shading and triplanar UVs."""
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=2.0)
    sx, sy, sz = half_size
    r = min(radius, sx * 0.9, sy * 0.9, sz * 0.9)
    for v in bm.verts:
        v.co.x *= sx
        v.co.y *= sy
        v.co.z *= sz
    if r > 1e-4:
        bmesh.ops.bevel(
            bm,
            geom=bm.edges[:],
            offset=r,
            offset_type="OFFSET",
            segments=segments,
            profile=0.5,
            affect="EDGES",
            clamp_overlap=True,
        )
    if any(abs(a) > 1e-6 for a in rot_euler):
        from mathutils import Euler
        bmesh.ops.rotate(bm, cent=(0, 0, 0), matrix=Euler(rot_euler, "XYZ").to_matrix(), verts=bm.verts[:])
    bmesh.ops.translate(bm, vec=center, verts=bm.verts[:])

    uv_layer = bm.loops.layers.uv.verify()
    for f in bm.faces:
        n = f.normal
        ax, ay, az = abs(n.x), abs(n.y), abs(n.z)
        for lp in f.loops:
            co = lp.vert.co
            if az >= ax and az >= ay:
                lp[uv_layer].uv = (co.x / uv_scale, co.y / uv_scale)
            elif ax >= ay:
                lp[uv_layer].uv = (co.y / uv_scale, co.z / uv_scale)
            else:
                lp[uv_layer].uv = (co.x / uv_scale, co.z / uv_scale)

    return create_mesh_object(name, bm, mat, smooth=True)


def create_ellipsoid(name, center, radii, mat, u_seg=24, v_seg=14, rot_euler=(0.0, 0.0, 0.0)):
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=u_seg, v_segments=v_seg, radius=1.0)
    rx, ry, rz = radii
    for v in bm.verts:
        v.co.x *= rx
        v.co.y *= ry
        v.co.z *= rz
    if any(abs(a) > 1e-6 for a in rot_euler):
        from mathutils import Euler
        bmesh.ops.rotate(bm, cent=(0, 0, 0), matrix=Euler(rot_euler, "XYZ").to_matrix(), verts=bm.verts[:])
    bmesh.ops.translate(bm, vec=center, verts=bm.verts[:])
    uv_layer = bm.loops.layers.uv.verify()
    for f in bm.faces:
        for lp in f.loops:
            lp[uv_layer].uv = (lp.vert.co.x / 0.2, lp.vert.co.y / 0.2)
    return create_mesh_object(name, bm, mat, smooth=True)


def build_wheel(name, radius, width, location, mats):
    """Build a rugged 80s/90s slot-mag wheel with chunky tyre, dish, spokes, lug nuts & brake disc."""
    hw = width * 0.5
    rim = radius * 0.62

    root_bm = bmesh.new()
    uv_layer = root_bm.loops.layers.uv.verify()

    # Empty mesh container first so we can attach multiple materials cleanly
    wheel_obj = create_mesh_object(name, root_bm, mats["tyre"], location=location, smooth=True)
    wheel_obj["scr_radius"] = float(radius)

    m_tyre = ensure_material_slot(wheel_obj, mats["tyre"])
    m_chrome = ensure_material_slot(wheel_obj, mats["chrome"])
    m_dark = ensure_material_slot(wheel_obj, mats["cast_dark"])
    m_disc = ensure_material_slot(wheel_obj, mats["brushed_alloy"])

    # 1. Chunky tyre profile (inner -X to outer +X, symmetric so v=0.5 is exact tread center)
    # In proportion to the tyre, so small tyres (the cockpit's) keep the same shape as big ones:
    # h is the sidewall's height; the radius only grows from the bead to the tread, the sidewall
    # bulges just past the tread's edge, and the tread is flat across its middle 62%
    h = radius - rim
    inner = [
        (rim + 0.04 * h, -0.92 * hw),
        (rim + 0.18 * h, -1.00 * hw),
        (rim + 0.50 * h, -1.03 * hw),
        (rim + 0.80 * h, -0.99 * hw),
        (radius - 0.05 * h, -0.90 * hw),
        (radius - 0.01 * h, -0.78 * hw),
        (radius, -0.62 * hw),
    ]
    tyre_profile = inner + [(radius, 0.0)] + [(r, -x) for r, x in reversed(inner)]
    bm_tyre = bmesh.new()
    uv_t = bm_tyre.loops.layers.uv.verify()
    add_lathe_x_to_bm(bm_tyre, uv_t, tyre_profile, segments=64, mat_index=0, uv_mode="tyre")
    tyre_part = create_mesh_object(f"{name}_tyre_tmp", bm_tyre, mats["tyre"], location=location, smooth=True)

    # 2. Inner barrel + stepped outer dish + backing disc
    bm_barrel = bmesh.new()
    uv_b = bm_barrel.loops.layers.uv.verify()
    barrel_profile = [
        (rim + 0.006, -hw + 0.010),
        (rim - 0.002, -hw + 0.020),
        (rim - 0.008, 0.0),
        (rim - 0.004, hw - 0.032),
        (rim * 0.28, hw - 0.038),
        (0.0, hw - 0.038),
    ]
    add_lathe_x_to_bm(bm_barrel, uv_b, barrel_profile, segments=48, mat_index=0)
    barrel_part = create_mesh_object(f"{name}_barrel_tmp", bm_barrel, mats["cast_dark"], location=location, smooth=True)

    # 3. Polished outer rim lip & stepped dish
    bm_lip = bmesh.new()
    uv_l = bm_lip.loops.layers.uv.verify()
    lip_profile = [
        (rim * 0.88, hw - 0.032),
        (rim * 0.94, hw - 0.020),
        (rim + 0.004, hw - 0.015),
        (rim + 0.008, hw - 0.006),
        (rim + 0.004, hw - 0.002),
        (rim - 0.008, hw - 0.006),
        (rim - 0.012, hw - 0.018),
    ]
    add_lathe_x_to_bm(bm_lip, uv_l, lip_profile, segments=48, mat_index=0)
    # Domed center hub cap
    # (its dome finishes just inside the tyre's sidewall, not standing out past it)
    cap_profile = [
        (0.0, hw - 0.004),
        (rim * 0.14, hw - 0.006),
        (rim * 0.22, hw - 0.013),
        (rim * 0.27, hw - 0.024),
        (rim * 0.30, hw - 0.032),
    ]
    add_lathe_x_to_bm(bm_lip, uv_l, cap_profile, segments=32, mat_index=0)
    lip_part = create_mesh_object(f"{name}_lip_tmp", bm_lip, mats["chrome"], location=location, smooth=True)

    # 4. Brake disc behind spokes
    bm_disc = bmesh.new()
    uv_d = bm_disc.loops.layers.uv.verify()
    disc_profile = [
        (rim * 0.34, -0.016),
        (rim * 0.80, -0.016),
        (rim * 0.80, 0.014),
        (rim * 0.34, 0.014),
    ]
    add_lathe_x_to_bm(bm_disc, uv_d, disc_profile, segments=40, mat_index=0)
    disc_part = create_mesh_object(f"{name}_disc_tmp", bm_disc, mats["brushed_alloy"], location=location, smooth=True)

    parts = [tyre_part, barrel_part, lip_part, disc_part]

    # 5. 5 sculpted radial slot-mag spokes + 5 lug nuts
    face_x = hw - 0.025
    for s in range(5):
        a = s * 2.0 * math.pi / 5.0
        spoke_c = Vector(location) + Vector((face_x - 0.004, math.cos(a) * rim * 0.58, math.sin(a) * rim * 0.58))
        spoke = create_rounded_box(
            f"{name}_spoke_{s}",
            spoke_c,
            (0.011, rim * 0.34, rim * 0.135),
            0.008,
            mats["chrome"],
            segments=2,
            rot_euler=(a, 0.0, 0.0),
        )
        parts.append(spoke)

        na = a + math.pi / 5.0
        nut_c = Vector(location) + Vector((face_x - 0.001, math.cos(na) * rim * 0.19, math.sin(na) * rim * 0.19))
        nut = create_rounded_box(
            f"{name}_nut_{s}",
            nut_c,
            (0.008, 0.009, 0.009),
            0.004,
            mats["chrome"],
            segments=1,
            rot_euler=(na, 0.0, 0.0),
        )
        parts.append(nut)

    join_into_target(wheel_obj, parts)
    return wheel_obj


def cut_along(bm, outside):
    """Cuts the faces where outside(point) goes through 0, so that a shape's edge follows its line."""
    value = {v: outside(v.co) for v in bm.verts}
    edge = {v for v, d in value.items() if abs(d) < 1e-3}
    for e in list(bm.edges):
        a, b = e.verts
        if a in edge or b in edge or value[a] * value[b] > 0.0:
            continue
        low, high = 0.0, 1.0                    # find where the edge crosses the line
        pa, pb = a.co.copy(), b.co.copy()
        for _ in range(24):
            mid = (low + high) * 0.5
            if outside(pa.lerp(pb, mid)) * value[a] > 0.0:
                low = mid
            else:
                high = mid
        _, v = bmesh.utils.edge_split(e, a, low)
        v.co = pa.lerp(pb, low)
        value[v] = 0.0
        edge.add(v)
    for f in list(bm.faces):
        on = [v for v in f.verts if v in edge]
        if len(on) == 2 and bm.edges.get(on) is None:
            bmesh.utils.face_split(f, on[0], on[1])


def joined(a, b, r):
    """Two shapes as one, with inside corners rounded to the radius r. Less than 0 is inside."""
    return max(r, min(a, b)) - math.hypot(max(r - a, 0.0), max(r - b, 0.0))


def opening_outline():
    """The cockpit's opening from above, as (x, z) points, starting in the middle of its back edge."""
    hw, front, back, c = COCKPIT["half_width"], COCKPIT["front"], COCKPIT["back"], COCKPIT["corner"]
    points = [(0.0, back)]
    for cx, cz, first in ((hw - c, back + c, -90.0), (hw - c, front - c, 0.0), (-hw + c, front - c, 90.0), (-hw + c, back + c, 180.0)):
        for k in range(9):
            a = math.radians(first + 90.0 * k / 8)
            points.append((cx + c * math.cos(a), cz + c * math.sin(a)))
    return points


def cut_opening(bm, m_dark):
    """Cuts the cockpit's opening in the tub's top, and gives it walls and a floor."""
    hw, front, back, c = COCKPIT["half_width"], COCKPIT["front"], COCKPIT["back"], COCKPIT["corner"]

    def outside(co):
        if co.z < 0.05:
            return 100.0                        # the underside stays whole
        qx = abs(co.x * 100.0) - hw + c
        qz = abs(-co.y * 100.0 - (front + back) * 0.5) - (front - back) * 0.5 + c
        return math.hypot(max(qx, 0.0), max(qz, 0.0)) + min(max(qx, qz), 0.0) - c

    cut_along(bm, outside)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if outside(f.calc_center_median()) < 0.0], context="FACES")
    rim = [e for e in bm.edges if len(e.link_faces) == 1 and all(v.co.z > 0.05 and abs(outside(v.co)) < 0.05 for v in e.verts)]
    walls = bmesh.ops.extrude_edge_only(bm, edges=rim)["geom"]
    for v in walls:
        if isinstance(v, bmesh.types.BMVert):
            v.co.z = COCKPIT["floor"] / 100.0
    floor = bmesh.ops.contextual_create(bm, geom=[e for e in walls if isinstance(e, bmesh.types.BMEdge)])["faces"]
    for f in [f for f in walls if isinstance(f, bmesh.types.BMFace)] + floor:
        f.material_index = m_dark


def paint_body(bm, m_body, m_deck):
    """Paints the nose red, with a white band round the mouth and a white stripe from it along the top, which
    opens out into the white deck; and the same behind the cockpit, back to a band round the tail. The faces
    are cut along the edges, so that the curves are clean."""
    lean = math.tan(math.radians(NOSE["rake"] - HIGH_RAKE))
    middle = (NOSE["top"] + NOSE["bottom"]) * 0.5
    r = NOSE["sweep"]

    def band(co):
        front = NOSE["front"] + (co.z * 100.0 - middle) * lean + co.y * 100.0
        return min(front, -co.y * 100.0 - NOSE["tail"]) - NOSE["band"]

    def outside(co):
        """How far a point is outside the white, in cm: less than 0 inside it."""
        stripe = abs(co.x) * 100.0 - NOSE["stripe"] + max(middle - co.z * 100.0, 0.0) * 10.0     # only along the top
        z = -co.y * 100.0
        return joined(joined(band(co), stripe, r), max(z - NOSE["deck"], NOSE["deck_back"] - z), r)

    cut_along(bm, outside)
    for f in bm.faces:
        at = f.calc_center_median()
        white = outside(at) < 0.0 if f.material_index == m_deck else band(at) < 0.0
        f.material_index = m_deck if white else m_body


def build_dashboard(whole, mats):
    """The dashboard under the cage's cross bar, as in the game's cockpit: a screen with two dials on each
    side, and in front of it a painted cowl that comes down onto the body. whole: the tub's BVHTree."""
    parts = []
    z0, z1, top = 41.0, 59.0, COCKPIT["bar"] - 2.0
    across, along = 28, 10

    def cowl(i, j):
        u = math.sin((i / across - 0.5) * math.pi)      # closer together at the sides, where it's steep
        k = j / along
        z = z0 + (z1 - z0) * k
        x = u * (28.5 - 7.0 * k)
        low = on_top(whole, x, z, 0.4)[1]
        rise = 0.5 * (1.0 + math.cos(math.pi * k))
        return x, low + (top - low) * rise * (1.0 - abs(u) ** 6), z

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.verify()
    grid = [[bm.verts.new(g2b(*cowl(i, j))) for i in range(across + 1)] for j in range(along + 1)]
    for j in range(along):
        for i in range(across):
            f = bm.faces.new((grid[j][i], grid[j + 1][i], grid[j + 1][i + 1], grid[j][i + 1]))
            for loop in f.loops:
                loop[uv_layer].uv = (loop.vert.co.x / 0.14, loop.vert.co.y / 0.14)
    obj = create_mesh_object("DashCowl", bm, mats["paint_body"], smooth=True)
    if sum(p.normal.z for p in obj.data.polygons) < 0.0:
        obj.data.flip_normals()
    parts.append(obj)

    # The panel: from the cowl's edge down and back towards the driver, into the opening
    bottom, z_bottom = 13.0, 35.5
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.verify()
    edge = [cowl(i, 0) for i in range(across + 1)]
    high = [bm.verts.new(g2b(*p)) for p in edge]
    lean = (z0 - z_bottom) / (top - bottom)
    low = [bm.verts.new(g2b(x * 0.9, bottom, z_bottom)) for x, y, z in edge]
    for i in range(across):
        f = bm.faces.new((high[i], low[i], low[i + 1], high[i + 1]))
        for loop in f.loops:
            loop[uv_layer].uv = (loop.vert.co.x / 0.14, loop.vert.co.z / 0.14)
    obj = create_mesh_object("DashPanel", bm, mats["carbon_aero"], smooth=False)
    if sum(p.normal.y for p in obj.data.polygons) < 0.0:
        obj.data.flip_normals()                         # it faces the driver
    parts.append(obj)

    tilt = math.atan(lean)
    facing = Vector((0.0, math.cos(tilt), math.sin(tilt)))

    def on_panel(x, down, out=0.0):
        """A point on the panel, down from its top edge (cm), standing out from it."""
        y = top - down * math.cos(tilt)
        z = z0 - down * math.sin(tilt)
        return g2b(x, y, z) + facing * (out / 100.0)

    parts.append(create_rounded_box("DashScreenFrame", on_panel(0, 6.3, 0.2), (0.142, 0.005, 0.041), 0.003, mats["chrome"], segments=1, rot_euler=(-tilt, 0.0, 0.0)))
    parts.append(create_rounded_box("DashScreen", on_panel(0, 6.3, 0.5), (0.135, 0.005, 0.034), 0.002, mats["visor_dark"], segments=1, rot_euler=(-tilt, 0.0, 0.0)))
    ring = [(0.024, 0.0), (0.024, 0.007), (0.020, 0.009), (0.019, 0.006)]
    for s in (-1, 1):
        for k, x in enumerate((17.2, 22.4)):
            at = on_panel(s * x, 6.6)
            parts.append(create_lathe_axis(f"DashDial_{s}_{k}", ring, at, facing, 20, mats["chrome"]))
            parts.append(create_lathe_axis(f"DashDialFace_{s}_{k}", [(0.0, 0.005), (0.020, 0.005)], at, facing, 20, mats["visor_dark"]))
            parts.append(create_swept_tube(f"DashNeedle_{s}_{k}", [at + facing * 0.0065, on_panel(s * x + 0.8, 5.4, 0.65)], 0.0012, 0.0012, 5, mats["glow"]))
        for k in range(3):
            at = on_panel(s * (17.0 + k * 2.7), 11.2)
            parts.append(create_swept_tube(f"DashSwitch_{s}_{k}", [at, at + facing * 0.014], 0.0035, 0.0045, 8, mats["chrome"], cap_end=True))
    return parts


def build_grille(mats):
    """A wire mesh across the nose's mouth, a little way in, each wire ending in the duct's wall."""
    parts = []
    inset = NOSE["lip"] * 2.0 + 0.2
    hy = (NOSE["top"] - NOSE["bottom"]) * 0.5
    cy = (NOSE["top"] + NOSE["bottom"]) * 0.5
    hw, hy = NOSE["half_width"] - inset, hy - inset
    z = NOSE["front"] - NOSE["grille"]
    lean = math.tan(math.radians(NOSE["rake"] - HIGH_RAKE))

    def reach(at, half_across, half_along):
        """How far a wire goes to each side of the middle, in the mouth's oval."""
        return half_along * (1.0 - abs(at / half_across) ** NOSE["oval"]) ** (1.0 / NOSE["oval"])

    def wires(half_across):
        n = int((half_across - 0.6) / NOSE["spacing"])
        return [k * NOSE["spacing"] for k in range(-n, n + 1)]

    wire = NOSE["wire"] / 100.0
    for k, x in enumerate(wires(hw)):
        y = reach(x, hw, hy) + 0.3
        parts.append(create_swept_tube(f"GrilleUp_{k}", [g2b(x, cy - y, z - y * lean), g2b(x, cy + y, z + y * lean)], wire, wire, 6, mats["brushed_alloy"]))
    for k, y in enumerate(wires(hy)):
        x = reach(y, hy, hw) + 0.3
        ahead = z + y * lean + NOSE["wire"] * 1.5
        parts.append(create_swept_tube(f"GrilleAcross_{k}", [g2b(-x, cy + y, ahead), g2b(x, cy + y, ahead)], wire, wire, 6, mats["brushed_alloy"]))
    return parts


def tub_surface():
    """The finished tub, for finding where its surface is (build_tub comes first)."""
    tub = bpy.data.objects["Tub"]
    return BVHTree.FromPolygons([tub.matrix_world @ v.co for v in tub.data.vertices], [p.vertices[:] for p in tub.data.polygons])


def lean_matrix():
    """The body's lean, in Blender's space: everything but the wheels, the suspension and the wing has it."""
    at = g2b(*front_hub())
    at.x = 0.0
    return Matrix.Translation(at) @ Matrix.Rotation(math.radians(HIGH_RAKE), 4, "X") @ Matrix.Translation(-at)


def leaned(xg, yg, zg):
    """Where a point of the body (in game units) is once the body leans."""
    v = lean_matrix() @ g2b(xg, yg, zg)
    return v.x * 100.0, v.z * 100.0, -v.y * 100.0


def lean(objects):
    """Gives parts of the body its lean: meshes in their vertices, the flames' empties in their place."""
    m = lean_matrix()
    for o in objects:
        if o.type == "MESH":
            o.data.transform(o.matrix_basis.inverted() @ m @ o.matrix_basis)
            o.data.update()
        else:
            o.location = m @ o.location
            o.rotation_quaternion = m.to_quaternion() @ o.rotation_quaternion
    return objects


def on_side(tub, s, yg, zg, depth=1.5):
    """A point in game units on the tub's side (s: 1 right, -1 left), depth inside its surface."""
    hit = tub.ray_cast(g2b(s * 90.0, yg, zg), Vector((-s, 0.0, 0.0)))[0]
    return s * (abs(hit.x) * 100.0 - depth), yg, zg


def on_top(tub, xg, zg, depth=1.5):
    hit = tub.ray_cast(g2b(xg, 60.0, zg), Vector((0.0, 0.0, -1.0)))[0]
    return xg, hit.z * 100.0 - depth, zg


def build_tub(mats):
    """Lofted stunt-car tub (two-tone red body + white top deck) with an open nose, its grille & the cockpit opening."""
    # Where along the car, half the width, bottom, top, how oval it is (0: a rounded box), and how much of the
    # nose's rake it has
    sections = [
        (-152.0, 20.0, -24.0, -2.0),
        (-128.0, 27.0, -27.0, 6.0),
        (-85.0, 31.0, -29.0, 14.0),
        (-35.0, 33.0, -30.0, 18.0),
        (20.0, 33.0, -30.0, 23.0),
        (58.0, 30.0, -30.0, 18.0),
        (100.0, 25.0, -29.0, 10.0),
        (145.0, 19.0, -27.8, -2.5, 0.45),
        (162.0, 17.0, -27.0, -8.6, 0.85, 0.5),
        (NOSE["front"], NOSE["half_width"], NOSE["bottom"], NOSE["top"], 1.0, 1.0),
    ]

    # Round each ring: which corner, the angle there, how far along the flat after it (top and bottom
    # only), and the angle of the same point of the oval
    corner, top_flat, bottom_flat = 9, 9, 4
    around = []
    for c, first, last in ((0, 5.0, 65.0), (1, 115.0, 175.0), (2, 185.0, 245.0), (3, 295.0, 355.0)):
        for s in range(corner + 1):
            around.append((c, (c + s / corner) * 90.0, 0.0, first + (last - first) * s / corner))
        flat = {0: top_flat, 2: bottom_flat}.get(c, 0)
        for s in range(1, flat + 1):
            along = s / (flat + 1)
            around.append((c, (c + 1) * 90.0, along, last + 50.0 * along))
    ring_len = len(around)

    def make_ring(zg, hw, bot, top, oval=0.0, rake=0.0, inset=0.0):
        lean = rake * math.tan(math.radians(NOSE["rake"] - HIGH_RAKE))
        hy = (top - bot) * 0.5
        cy = (top + bot) * 0.5
        rad = min(min(hw, hy) * 0.9, 11.0) - inset
        hw, hy = hw - inset, hy - inset
        cx = [hw - rad, -(hw - rad), -(hw - rad), hw - rad]
        cy_arr = [hy - rad, hy - rad, -(hy - rad), -(hy - rad)]
        ring = []
        power = 2.0 / NOSE["oval"]
        for c, angle, along, oval_angle in around:
            a, b = math.radians(angle), math.radians(oval_angle)
            xg = cx[c] + rad * math.cos(a) + along * (cx[(c + 1) % 4] - cx[c])
            yg = cy_arr[c] + rad * math.sin(a)
            xo = hw * math.copysign(abs(math.cos(b)) ** power, math.cos(b))
            yo = hy * math.copysign(abs(math.sin(b)) ** power, math.sin(b))
            y = yg + (yo - yg) * oval
            ring.append(g2b(xg + (xo - xg) * oval, cy + y, zg + y * lean))
        return ring

    raw_rings = [make_ring(*sec) for sec in sections]
    # Catmull-Rom smooth along the length
    steps = 8
    smoothed_lines = [catmull_rom([r[k] for r in raw_rings], steps) for k in range(ring_len)]
    n_along = len(smoothed_lines[0])

    # The white deck: the top, down to 40 degrees round the corners, the same on both sides
    deck_start = 4
    deck_end = 2 * (corner + 1) + top_flat - 1 - deck_start

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.verify()

    tub_obj = create_mesh_object("Tub", bm, mats["paint_body"], smooth=True)
    m_body = ensure_material_slot(tub_obj, mats["paint_body"])
    m_deck = ensure_material_slot(tub_obj, mats["paint_deck"])

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.verify()
    grid = [[bm.verts.new(smoothed_lines[k][j]) for k in range(ring_len)] for j in range(n_along)]

    for j in range(n_along - 1):
        v0 = j / (n_along - 1)
        v1 = (j + 1) / (n_along - 1)
        for k in range(ring_len):
            k_next = (k + 1) % ring_len
            u0 = k / ring_len
            u1 = (k + 1) / ring_len
            f = bm.faces.new((grid[j][k], grid[j + 1][k], grid[j + 1][k_next], grid[j][k_next]))
            is_deck = deck_start <= k < deck_end
            f.material_index = m_deck if is_deck else m_body
            f.loops[0][uv_layer].uv = (u0, v0)
            f.loops[1][uv_layer].uv = (u0, v1)
            f.loops[2][uv_layer].uv = (u1, v1)
            f.loops[3][uv_layer].uv = (u1, v0)

    m_duct = ensure_material_slot(tub_obj, mats["plain_soot"])
    paint_body(bm, m_body, m_deck)
    whole = BVHTree.FromBMesh(bm)               # before the opening is cut
    cut_opening(bm, m_duct)

    # The nose's mouth: its edge rolled inwards, then a dark duct going back, closed at its end
    mouth = (NOSE["half_width"], NOSE["bottom"], NOSE["top"], 1.0, 1.0)
    lip = NOSE["lip"]
    inner = [(NOSE["front"] + lip * math.sin(a), lip * (1.0 - math.cos(a)), m_body) for a in [math.pi * k / 8 for k in range(1, 9)]]
    inner += [(NOSE["front"] - 1.5, lip * 2.0 + 0.1, m_body), (NOSE["front"] - 2.0, lip * 2.0 + 0.2, m_duct), (NOSE["front"] - 14.0, lip * 2.0 + 0.8, m_duct)]
    previous = grid[-1]
    for zg, inset, m in inner:
        ring = [bm.verts.new(p) for p in make_ring(zg, *mouth, inset=inset)]
        for k in range(ring_len):
            k_next = (k + 1) % ring_len
            f = bm.faces.new((previous[k], ring[k], ring[k_next], previous[k_next]))
            f.material_index = m
            for lp in f.loops:
                lp[uv_layer].uv = (lp.vert.co.x / 0.14, lp.vert.co.z / 0.14)
        previous = ring

    # Cap the rear end & the back of the duct
    for end_ring, rev, m in ((grid[0], True, m_body), (previous, False, m_duct)):
        verts = list(reversed(end_ring)) if rev else end_ring
        f = bm.faces.new(verts)
        f.material_index = m
        for lp in f.loops:
            lp[uv_layer].uv = (0.5, 0.5)

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    for f in bm.faces:
        f.smooth = True
    bm.to_mesh(tub_obj.data)
    bm.free()

    parts = [tub_obj]

    # A padded coaming round the opening's edge; its ends overlap, so there's no seam
    outline = opening_outline()
    rim_pts = []
    for (xa, za), (xb, zb) in zip(outline, outline[1:] + outline[:1]):
        count = max(1, round(math.hypot(xb - xa, zb - za) / 2.5))
        for k in range(count):
            x, z = xa + (xb - xa) * k / count, za + (zb - za) * k / count
            rim_pts.append(g2b(x, on_top(whole, x, z, -0.6)[1], z))
    rim_pts += rim_pts[:2]
    parts.append(create_swept_tube("CockpitCoaming", rim_pts, 0.020, 0.020, sides=10, mat=mats["padding_vinyl"], cap_start=True, cap_end=True))

    # Carbon seat back & headrest
    parts.append(create_rounded_box("SeatBack", g2b(0, 30, -26), (0.17, 0.03, 0.14), 0.025, mats["carbon_aero"]))
    parts.append(create_rounded_box("SeatLower", g2b(0, 9, -25.5), (0.17, 0.025, 0.11), 0.020, mats["carbon_aero"]))
    parts.append(create_rounded_box("SeatCushion", g2b(0, 1, -10), (0.17, 0.15, 0.03), 0.020, mats["padding_vinyl"]))

    # Side carbon aero panels
    for s in (-1, 1):
        parts.append(
            create_rounded_box(
                f"SidePanel_{s}",
                g2b(s * 33.4, -3.0, -25.0),
                (0.008, 0.35, 0.11),
                0.005,
                mats["carbon_aero"],
                segments=1,
            )
        )

    # Steering wheel & column
    sw_pts = []
    for i in range(37):
        a = i * 2.0 * math.pi / 36.0
        sw_pts.append(g2b(8.5 * math.cos(a), 31.0 + 8.5 * math.sin(a) * 0.91, 18.0 + 8.5 * math.sin(a) * 0.42))
    parts.append(create_swept_tube("SteeringWheel", sw_pts, 0.013, 0.013, sides=10, mat=mats["rubber_black"]))
    parts.append(create_swept_tube("SteeringColumn", [g2b(0, 31.0, 17.6), g2b(0, 21.6, 38.6)], 0.013, 0.013, sides=10, mat=mats["brushed_steel"]))
    parts.append(create_ellipsoid("SteeringHub", g2b(0, 31.0, 17.6), (0.020, 0.010, 0.020), mats["brushed_steel"], 14, 8))
    for k, a in enumerate((0.0, math.pi, math.pi * 1.5)):
        parts.append(create_swept_tube(f"SteeringSpoke_{k}", [g2b(0, 31.0, 18.0), g2b(8.5 * math.cos(a), 31.0 + 8.5 * math.sin(a) * 0.91, 18.0 + 8.5 * math.sin(a) * 0.42)], 0.006, 0.006, 8, mats["brushed_steel"]))
    parts.extend(build_dashboard(whole, mats))

    # Propshaft tunnel
    parts.append(create_swept_tube("Propshaft", [g2b(0, 7, 64), g2b(0, -16, -110)], 0.030, 0.030, sides=12, mat=mats["brushed_steel"]))

    parts.extend(build_grille(mats))
    return lean(parts)


def build_helmet(mats):
    """A full-face helmet, longer than it's wide, with a chin bar, a visor that wraps round it, and the car's
    own stripe and band."""
    middle, size = (0.0, 48.0, -7.0), 0.95
    # height, half the width, how far it reaches forwards and back
    shape = [(12.8, -5.4, -5.6, -6.2), (13.5, 0.0, 0.0, 0.0), (12.8, 5.4, 5.6, 6.2), (11.0, 8.7, 9.4, 10.2), (8.0, 11.1, 12.5, 13.3),
             (4.0, 12.3, 14.3, 14.8), (-1.0, 12.4, 15.4, 14.6), (-5.0, 12.0, 16.2, 13.0), (-8.5, 11.2, 16.0, 11.0), (-11.0, 10.2, 14.6, 9.4),
             (-12.4, 9.2, 13.0, 8.4), (-13.2, 8.2, 11.6, 7.4)]
    rows = catmull_rom([Vector((a, b, c)) for a, b, c, d in shape], 4)[4:]
    backs = catmull_rom([Vector((a, b, d)) for a, b, c, d in shape], 4)[4:]
    around = 72

    def place(x, y, z):
        return g2b(middle[0] + x * size, middle[1] + y * size, middle[2] + z * size)

    def local(co):
        return (co.x * 100.0 - middle[0]) / size, (co.z * 100.0 - middle[1]) / size, (-co.y * 100.0 - middle[2]) / size

    def outside_visor(co):
        x, y, z = local(co)
        u = abs(math.atan2(x, z)) * 13.5                # how far round from the front
        half_u, corner = 24.0, 2.0
        half_y = 4.3 - 2.2 * min(u / half_u, 1.1) ** 2
        qu, qy = u - half_u + corner, abs(y - 2.0) - half_y + corner
        return math.hypot(max(qu, 0.0), max(qy, 0.0)) + min(max(qu, qy), 0.0) - corner

    def outside_stripe(co):
        x, y, z = local(co)
        return joined(abs(x) - 1.9, y + 9.6, 3.5)

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.verify()
    rings = []
    for (y, w, front), (_, _, back) in zip(rows[1:], backs[1:]):
        ring = []
        for k in range(around):
            a = 2.0 * math.pi * k / around
            s, c = math.sin(a), math.cos(a)
            ring.append(bm.verts.new(place(w * math.copysign(abs(s) ** 0.94, s), y, (front if c > 0.0 else back) * c)))
        rings.append(ring)
    top = bm.verts.new(place(0.0, rows[0][0], 0.0))
    for k in range(around):
        bm.faces.new((top, rings[0][k], rings[0][(k + 1) % around]))
    for a, b in zip(rings, rings[1:]):
        for k in range(around):
            bm.faces.new((a[k], b[k], b[(k + 1) % around], a[(k + 1) % around]))
    bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    cut_along(bm, outside_visor)

    # The visor: the shell's own surface there, a little outside it, with an edge going back into it
    glass = bm.copy()
    bmesh.ops.delete(glass, geom=[f for f in glass.faces if outside_visor(f.calc_center_median()) > 0.0], context="FACES")
    glass.normal_update()
    for v, n in [(v, v.normal.copy()) for v in glass.verts]:
        v.co += n * 0.0035
    edge = bmesh.ops.extrude_edge_only(glass, edges=[e for e in glass.edges if len(e.link_faces) == 1])["geom"]
    centre = place(0.0, 2.0, 0.0)
    for v in [v for v in edge if isinstance(v, bmesh.types.BMVert)]:
        v.co += (centre - v.co).normalized() * 0.008
    parts = [create_mesh_object("DriverVisor", glass, mats["visor_dark"], smooth=True)]

    cut_along(bm, outside_stripe)
    painted = [(f, outside_stripe(f.calc_center_median()) < 0.0) for f in bm.faces]
    shell = create_mesh_object("DriverHelmet", bmesh.new(), mats["paint_helmet"], smooth=True)
    m_shell, m_stripe = ensure_material_slot(shell, mats["paint_helmet"]), ensure_material_slot(shell, mats["paint_helmet_stripe"])
    for f, stripe in painted:
        f.smooth = True
        f.material_index = m_stripe if stripe else m_shell
        for loop in f.loops:
            loop[uv_layer].uv = (0.5, 0.5)
    bm.to_mesh(shell.data)
    bm.free()
    parts.insert(0, shell)

    # The padded edge round the neck, the visor's pivots, and the slots in the chin bar
    y, w, front, back = -13.0, 8.5, 12.0, 7.7
    rim = []
    for k in range(around + 2):
        a = 2.0 * math.pi * k / around
        rim.append(place(w * math.sin(a), y, (front if math.cos(a) > 0.0 else back) * math.cos(a)))
    parts.append(create_swept_tube("DriverHelmetRim", rim, 0.007, 0.007, 8, mats["rubber_black"]))
    for s in (-1, 1):
        parts.append(create_lathe_axis(f"DriverVisorPivot_{s}", [(0.0, 0.008), (0.009, 0.008), (0.012, 0.005), (0.012, -0.006)],
                                       place(s * 12.35, 2.0, -0.6), Vector((s, 0.0, 0.0)), 18, mats["brushed_steel"]))
        parts.append(create_rounded_box(f"DriverVent_{s}", place(s * 4.4, -6.2, 14.75), (0.016, 0.010, 0.0035), 0.003, mats["rubber_black"],
                                        segments=1, rot_euler=(0.0, 0.0, s * 0.30)))
    return parts


def build_driver(mats):
    parts = build_helmet(mats)
    parts.append(create_swept_tube("DriverNeck", [g2b(0, 30, -12), g2b(0, 42, -8)], 0.058, 0.056, sides=14, mat=mats["rubber_black"]))

    # Torso, legs (under the dashboard), arms, gloves
    parts.append(create_rounded_box("DriverWaist", g2b(0, 12, -14), (0.135, 0.085, 0.11), 0.06, mats["padding_suit"]))
    for s in (-1, 1):
        leg = [g2b(s * 7, 8, -12), g2b(s * 9, 13, 10), g2b(s * 9.5, 10, 26), g2b(s * 9, 4, 36)]
        parts.append(create_swept_tube(f"DriverLeg_{s}", leg, 0.062, 0.048, sides=14, mat=mats["padding_suit"], smooth_steps=4))
    parts.append(create_rounded_box("DriverTorso", g2b(0, 26, -14), (0.15, 0.09, 0.08), 0.06, mats["padding_suit"]))
    for s in (-1, 1):
        arm_pts = [g2b(s * 13, 29, -12), g2b(s * 17, 22, 0), g2b(s * 12, 27, 12), g2b(s * 8, 31, 17)]
        parts.append(
            create_swept_tube(
                f"DriverArm_{s}", arm_pts, 0.034, 0.028, sides=12, mat=mats["padding_suit"], smooth_steps=4
            )
        )
        parts.append(create_ellipsoid(f"DriverGlove_{s}", g2b(s * 8, 31, 17), (0.028, 0.032, 0.028), mats["rubber_black"], 12, 8))

    return lean(parts)


def build_rollcage_and_bumpers(mats):
    parts = []
    cage_r = 0.022
    # Main rear hoop & front hoop
    rear_hoop = [g2b(-30, 16, -33), g2b(-29, 52, -35), g2b(-22, 70, -36), g2b(22, 70, -36), g2b(29, 52, -35), g2b(30, 16, -33)]
    front_hoop = [g2b(-29.5, 12, 40), g2b(-31.5, 24, 40), g2b(-30, 50, 41), g2b(-23, 69, 42), g2b(23, 69, 42), g2b(30, 50, 41), g2b(31.5, 24, 40), g2b(29.5, 12, 40)]
    parts.append(create_swept_tube("CageRearHoop", rear_hoop, cage_r, cage_r, sides=12, mat=mats["paint_cage"], smooth_steps=8))
    parts.append(create_swept_tube("CageFrontHoop", front_hoop, cage_r, cage_r, sides=12, mat=mats["paint_cage"], smooth_steps=8))

    bar = COCKPIT["bar"]
    parts.append(create_swept_tube("CageCrossBar", [g2b(-30.6, bar, 40.5), g2b(30.6, bar, 40.5)], cage_r * 0.9, cage_r * 0.9, 12, mats["paint_cage"]))
    for s in (-1, 1):
        parts.append(create_swept_tube(f"CageTopRail_{s}", [g2b(s * 23.5, 69.6, -36), g2b(s * 23.5, 69.2, 42)], cage_r, cage_r, 12, mats["paint_cage"]))
        parts.append(create_swept_tube(f"CageRearStay_{s}", [g2b(s * 24, 66, -37), g2b(s * 21, 7, -120)], cage_r * 0.9, cage_r * 0.9, 12, mats["paint_cage"]))
        parts.append(create_swept_tube(f"CageFrontStay_{s}", [g2b(s * 31.5, 22, 41), g2b(s * 28.5, 8, 62), g2b(s * 26.0, -6, 98), g2b(s * 18.0, -8, 116)], cage_r * 0.9, cage_r * 0.9, 12, mats["paint_cage"], cap_start=True, cap_end=True))
        nerf = [g2b(s * 31, -10, -100), g2b(s * 37, -7, -84), g2b(s * 37.5, -6, 0), g2b(s * 37, -7, 50), g2b(s * 30.5, -10, 64)]
        parts.append(create_swept_tube(f"NerfBar_{s}", nerf, 0.020, 0.020, 12, mats["chrome"], smooth_steps=6))

    parts.append(create_swept_tube("CageDiagonal", [g2b(-28, 20, -33.5), g2b(23, 68, -36)], cage_r * 0.9, cage_r * 0.9, 12, mats["paint_cage"]))
    parts.append(create_swept_tube("HeadrestPad", [g2b(-14, 69.5, -36), g2b(14, 69.5, -36)], 0.040, 0.040, 14, mats["padding_vinyl"], cap_start=True, cap_end=True))

    # Rear tubular chrome stunt bumper
    rear_bumper = [g2b(-22, -14, -146), g2b(-20, -10, -160), g2b(0, -9, -164), g2b(20, -10, -160), g2b(22, -14, -146)]
    parts.append(create_swept_tube("RearBumper", rear_bumper, 0.018, 0.018, 12, mats["chrome"], smooth_steps=6, cap_start=True, cap_end=True))

    # Glowing tail lights
    for s in (-1, 1):
        parts.append(create_ellipsoid(f"TailLight_{s}", g2b(s * 10, -4, -151.5), (0.032, 0.012, 0.020), mats["glow"], 12, 8))

    return lean(parts)


def build_pylon(name, xg, base, tail, mat):
    """A streamlined strut between the tail and the wing. Each end flares out in a rounded fillet that
    follows the surface it meets, however high or tilted the wing is. tail: the tub's BVHTree."""
    chord, lead, tilt = REAR["chord"], REAR["lead"], REAR["tilt"]
    length, edge, fillet = 16.0, 0.5, REAR["strut_fillet"]
    half_thick = REAR["strut"] * 0.5 - edge
    front = lead - chord * math.cos(tilt) * 0.5 + length * 0.5

    def wing_underside(z):
        along = min(max((lead - z) / math.cos(tilt), 0.0), chord)
        c = along / chord
        thick = 5.0 * 0.13 * chord * (0.2969 * math.sqrt(c) - 0.126 * c - 0.3516 * c * c + 0.2843 * c ** 3 - 0.1036 * c ** 4)
        return base + along * math.sin(tilt) - 0.2 * chord * c * (1.0 - c) - thick

    def tail_top(x, z):
        hit = tail.ray_cast(g2b(x, 60.0, z), Vector((0.0, 0.0, -1.0)))[0]
        return hit.z * 100.0 if hit else 0.0

    # The outline seen from above: points and which way is out, in (x, z). The back edge is rounded
    n = 24
    side = []
    for k in range(n + 1):
        s = 0.5 * (1.0 - math.cos(math.pi * k / n))     # 0 at the front, 1 at the back
        w = half_thick * (2.969 * math.sqrt(s) - 1.26 * s - 3.516 * s * s + 2.843 * s ** 3 - 1.036 * s ** 4)
        side.append((max(w, 0.0), front - edge - s * (length - 2.0 * edge)))
    outline = []
    for k, (w, z) in enumerate(side):
        a, b = side[max(k - 1, 0)], side[min(k + 1, n)]
        out = (1.0, 0.0) if k else (0.0, 1.0)
        if 0 < k:
            dx, dz = b[0] - a[0], b[1] - a[1]
            size = math.hypot(dx, dz)
            out = (-dz / size, dx / size)
        outline.append((w, z, out[0], out[1]))
    w, z, ox, oz = outline[-1]
    start = math.atan2(oz, ox)
    for k in range(1, 9):                               # round the back edge to straight back
        a = start + (-math.pi / 2.0 - start) * k / 8.0
        outline.append((0.0, z, math.cos(a), math.sin(a)))
    outline += [(-w, z, -ox, oz) for w, z, ox, oz in reversed(outline[1:-1])]

    # Rings from the foot to the wing: how far out, and how far from which surface. The fillet meets
    # the surface at a slight angle and carries on into it, so that the join is a clean line
    steps, meet = 9, math.radians(22.0)
    radius = fillet / (1.0 - math.sin(meet))
    arc = []
    for k in range(steps + 1):
        a = meet + (math.pi / 2.0 - meet) * k / steps
        arc.append((radius * (1.0 - math.sin(a)), radius * (math.cos(meet) - math.cos(a))))
    skirt = (fillet + 1.6, -1.6 * math.tan(meet))
    rings = [(o, h, "tail") for o, h in [skirt] + arc] + [(o, h, "wing") for o, h in reversed([skirt] + arc)]

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.verify()
    verts = []
    for out, height, surface in rings:
        ring = []
        for px, pz, ox, oz in outline:
            x, z = xg + px + ox * (edge + out), pz + oz * (edge + out)
            y = tail_top(x, z) + height if surface == "tail" else wing_underside(z) - height
            ring.append(bm.verts.new(g2b(x, y, z)))
        verts.append(ring)
    m = len(outline)
    for a, b in zip(verts, verts[1:]):
        for k in range(m):
            f = bm.faces.new((a[k], a[(k + 1) % m], b[(k + 1) % m], b[k]))
            for loop in f.loops:
                loop[uv_layer].uv = (loop.vert.co.y / 0.14, loop.vert.co.z / 0.14)
    bm.faces.new(verts[0])
    bm.faces.new(verts[-1])
    return create_mesh_object(name, bm, mat, smooth=True)


def build_endplate(name, xg, base, mat):
    """A plate on the end of the wing, lying along it: its top and bottom edges are parallel to the wing's plane."""
    chord, lead, tilt = REAR["chord"], REAR["lead"], REAR["tilt"]
    half_thick, edge, over = 0.7, 0.45, 2.0         # over: how far it reaches past the wing, front and back
    u0, u1, v0, v1 = -over, chord + over, -REAR["plate_down"], REAR["plate_up"]
    corner = min(REAR["plate_corner"], (v1 - v0) * 0.5)

    def outline(inset):
        ring = []
        c = corner - inset
        for cu, cv, first in ((u1 - corner, v1 - corner, 0.0), (u0 + corner, v1 - corner, 90.0),
                              (u0 + corner, v0 + corner, 180.0), (u1 - corner, v0 + corner, 270.0)):
            for k in range(11):
                a = math.radians(first + 9.0 * k)
                ring.append((cu + c * math.cos(a), cv + c * math.sin(a)))
        return ring

    # across the plate: a flat side, a rounded edge, and the other side
    steps = 4
    arc = [(edge * (1.0 - math.sin(a)), half_thick - edge * (1.0 - math.cos(a))) for a in [math.pi / 2.0 * k / steps for k in range(steps + 1)]]
    rings = [(edge + 0.4, half_thick)] + arc
    rings += [(inset, -x) for inset, x in reversed(rings)]

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.verify()
    verts = []
    for inset, x in rings:
        verts.append([bm.verts.new(g2b(xg + x, base + u * math.sin(tilt) + v * math.cos(tilt),
                                       lead - u * math.cos(tilt) + v * math.sin(tilt))) for u, v in outline(inset)])
    m = len(verts[0])
    for a, b in zip(verts, verts[1:]):
        for k in range(m):
            bm.faces.new((a[k], a[(k + 1) % m], b[(k + 1) % m], b[k]))
    bm.faces.new(verts[0])
    bm.faces.new(verts[-1])
    for f in bm.faces:
        for loop in f.loops:
            loop[uv_layer].uv = (loop.vert.co.y / 0.14, loop.vert.co.z / 0.14)
    return create_mesh_object(name, bm, mat, smooth=True)


def build_spoiler(mats):
    """Low, wide inverted NACA aerofoil rear spoiler, just above the rear tyres."""
    parts = []
    chord, span, lead, tilt = REAR["chord"], REAR["span"], REAR["lead"], REAR["tilt"]
    base = GROUND + REAR["radius"] * 2.0 + REAR["gap"]

    def aerofoil_ring(xg):
        ring = []
        n = 28
        for k in range(n):
            a = k * 2.0 * math.pi / n
            s = 0.5 * (1.0 + math.cos(a))
            thick = 5.0 * 0.13 * chord * (
                0.2969 * math.sqrt(s) - 0.126 * s - 0.3516 * s * s + 0.2843 * s ** 3 - 0.1036 * s ** 4
            )
            camber = -0.05 * chord * 4.0 * s * (1.0 - s)
            yg = camber + (thick if k < n // 2 else -thick)
            along = s * chord
            ring.append(g2b(xg, base + yg + along * math.sin(tilt), lead - along * math.cos(tilt)))
        return ring

    left_ring = aerofoil_ring(-span)
    right_ring = aerofoil_ring(span)

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.verify()
    v_l = [bm.verts.new(p) for p in left_ring]
    v_r = [bm.verts.new(p) for p in right_ring]
    n = len(left_ring)
    for k in range(n):
        k_next = (k + 1) % n
        f = bm.faces.new((v_l[k], v_r[k], v_r[k_next], v_l[k_next]))
        f.loops[0][uv_layer].uv = (0.0, k / n)
        f.loops[1][uv_layer].uv = (1.0, k / n)
        f.loops[2][uv_layer].uv = (1.0, (k + 1) / n)
        f.loops[3][uv_layer].uv = (0.0, (k + 1) / n)
    bm.faces.new(list(reversed(v_l)))
    bm.faces.new(v_r)
    parts.append(create_mesh_object("SpoilerWing", bm, mats["paint_body"], smooth=True))

    # Trailing-edge Gurney lip
    te = g2b(0.0, base + chord * math.sin(tilt) + 1.2, lead - chord * math.cos(tilt) + 0.4)
    parts.append(create_rounded_box("SpoilerGurney", te, ((span - 0.5) / 100.0, 0.0035, 0.013), 0.003, mats["carbon_aero"], segments=1))

    # End plates & mounting pylons, which stand on the tail (build_tub comes first)
    tail = tub_surface()
    for s in (-1, 1):
        parts.append(build_endplate(f"SpoilerEndplate_{s}", s * (span + 0.8), base, mats["paint_body"]))
        parts.append(build_pylon(f"SpoilerPylon_{s}", s * 16.0, base, tail, mats["carbon_aero"]))

    return parts


def build_engine_and_flames(mats):
    """Exposed supercharged V8 with blower, 8 chrome velocity stacks, belt drive & side-swept headers."""
    parts = []
    flames = []

    # Engine block, rocker covers, ribbed blower, injector plate
    parts.append(create_rounded_box("EngineBlock", g2b(0, 14, 95), (0.15, 0.30, 0.09), 0.035, mats["cast_iron"]))
    for s in (-1, 1):
        parts.append(
            create_rounded_box(
                f"RockerCover_{s}",
                g2b(s * 10.5, 25, 95),
                (0.055, 0.27, 0.032),
                0.020,
                mats["cast_rocker"],
                rot_euler=(0.0, s * 0.5, 0.0),
            )
        )
        parts.append(create_rounded_box(f"HeaderFlange_{s}", g2b(s * 15.5, 10, 95), (0.012, 0.28, 0.035), 0.008, mats["brushed_alloy"], segments=1))

    parts.append(create_rounded_box("BlowerCase", g2b(0, 30, 93), (0.085, 0.19, 0.050), 0.020, mats["brushed_alloy"]))
    for i in range(6):
        parts.append(create_rounded_box(f"BlowerRib_{i}", g2b(0, 30, 77.0 + i * 6.4), (0.090, 0.005, 0.054), 0.004, mats["brushed_alloy"], segments=1))
    parts.append(create_rounded_box("InjectorPlate", g2b(0, 36.5, 93), (0.095, 0.14, 0.016), 0.010, mats["brushed_alloy"]))

    # 8 flared chrome velocity stacks + dark bores
    stack_profile = [
        (0.019, 0.000),
        (0.018, 0.040),
        (0.022, 0.060),
        (0.029, 0.070),
        (0.026, 0.074),
        (0.016, 0.068),
        (0.014, 0.015),
    ]
    for row in range(4):
        for s in (-1, 1):
            at = g2b(s * 4.6, 38.0, 84.0 + row * 6.0)
            parts.append(create_lathe_axis(f"Stack_{row}_{s}", stack_profile, at, (0, 0, 1), 16, mats["chrome"]))
            parts.append(create_swept_tube(f"StackBore_{row}_{s}", [at + Vector((0, 0, 0.015)), at + Vector((0, 0, 0.066))], 0.014, 0.014, 12, mats["plain_soot"], cap_start=True))

    # Front belt drive pulleys + drive belt
    pulley_upper = [(0.0, 0.0), (0.055, 0.0), (0.055, 0.025), (0.0, 0.025)]
    pulley_lower = [(0.0, 0.0), (0.050, 0.0), (0.050, 0.025), (0.0, 0.025)]
    parts.append(create_lathe_axis("PulleyUpper", pulley_upper, g2b(0, 30, 112), (0, -1, 0), 24, mats["brushed_alloy"]))
    parts.append(create_lathe_axis("PulleyLower", pulley_lower, g2b(0, 12, 126), (0, -1, 0), 24, mats["brushed_alloy"]))
    for s in (-1, 1):
        parts.append(create_swept_tube(f"DriveBelt_{s}", [g2b(s * 5.6, 30, 113), g2b(s * 5.2, 12, 127)], 0.009, 0.009, 8, mats["rubber_black"]))

    # Distributor + 8 red spark plug wires + 8 side-swept exhaust headers + flame Empties
    parts.append(create_swept_tube("Distributor", [g2b(0, 22, 64), g2b(0, 28, 64)], 0.022, 0.024, 12, mats["cast_dark"], cap_end=True))
    flame_idx = 1
    for s in (-1, 1):
        for i in range(4):
            wire_pts = [g2b(0, 26, 64), g2b(s * 7.0, 25, 72.0 + i * 4.0), g2b(s * 14.0, 21, 78.0 + i * 14.0)]
            parts.append(create_swept_tube(f"PlugWire_{s}_{i}", wire_pts, 0.0045, 0.0045, 6, mats["rubber_wire"], smooth_steps=4))

            zg = 74.0 + i * 14.0
            pipe_ctrl = [
                g2b(s * 14.5, 10.0, zg),
                g2b(s * 21.0, 11.0, zg),
                g2b(s * 26.0, 17.0, zg - 3.0),
                g2b(s * (28.0 + i * 0.4), 27.0, zg - 10.0),
                g2b(s * (29.0 + i * 0.5), 38.0 + i * 1.0, zg - 19.0),
            ]
            parts.append(
                create_swept_tube(
                    f"ExhaustHeader_{s}_{i}",
                    pipe_ctrl,
                    0.020,
                    0.027,
                    14,
                    mats["exhaust"],
                    smooth_steps=6,
                    uv_mode="exhaust",
                )
            )
            smooth_p = catmull_rom(pipe_ctrl, 6)
            end = smooth_p[-1]
            direction = (smooth_p[-1] - smooth_p[-2]).normalized()
            parts.append(
                create_swept_tube(
                    f"ExhaustBore_{s}_{i}",
                    [end - direction * 0.032, end - direction * 0.001],
                    0.023,
                    0.024,
                    12,
                    mats["plain_soot"],
                    cap_start=True,
                )
            )

            empty = bpy.data.objects.new(f"flame_{flame_idx}", None)
            empty.empty_display_type = "SINGLE_ARROW"
            empty.empty_display_size = 0.08
            empty.location = end - direction * 0.008
            empty.rotation_mode = "QUATERNION"
            empty.rotation_quaternion = direction.to_track_quat("Z", "Y")
            empty["scr_radius"] = 0.025
            bpy.context.collection.objects.link(empty)
            flames.append(empty)
            flame_idx += 1

    return lean(parts), lean(flames)


def build_suspension(mats):
    """4-corner wishbones, live rear axle, uprights, coil-overs with helical springs & gold calipers."""
    parts = []
    tub = tub_surface()
    steel = mats["brushed_steel"]
    wheel_configs = [
        ("FL", front_hub(-1), FRONT["radius"], True),
        ("FR", front_hub(1), FRONT["radius"], True),
        ("RL", (-59.0, rear_axle_y(), -128.0), REAR["radius"], False),
        ("RR", (59.0, rear_axle_y(), -128.0), REAR["radius"], False),
    ]

    for tag, (cx, cy, cz), wr, is_front in wheel_configs:
        s = -1.0 if cx < 0 else 1.0
        hub = s * (41.0 if is_front else 57.0 - REAR["width"] / 2.0)
        if is_front:
            # each arm's inner ends go into the body, with a bracket on its surface
            for arm, y_in, y_hub, thick in (("Lower", -20.0, cy - 7.0, 1.3), ("Upper", -7.0, cy + 8.0, 1.2)):
                ends = [on_side(tub, s, y_in, cz - 16.0), on_side(tub, s, y_in, cz + 14.0)]
                parts.append(create_swept_tube(f"{arm}Wishbone_{tag}", [g2b(*ends[0]), g2b(hub, y_hub, cz), g2b(*ends[1])], thick / 100.0, thick / 100.0, 8, steel, cap_start=True, cap_end=True))
                for k, (x, y, z) in enumerate(ends):
                    parts.append(create_rounded_box(f"{arm}Bracket_{tag}_{k}", g2b(x + s * 1.5, y, z), (0.018, 0.022, 0.024), 0.006, mats["cast_iron"], segments=2))
            parts.append(create_rounded_box(f"Upright_{tag}", g2b(hub - s * 1.5, cy, cz), (0.020, 0.030, 0.090), 0.012, mats["cast_iron"], segments=2))
            parts.append(create_swept_tube(f"StubAxle_{tag}", [g2b(hub - s * 2, cy, cz), g2b(hub + s * 4, cy, cz)], 0.022, 0.022, 12, mats["brushed_steel"], cap_start=True, cap_end=True))
        else:
            parts.append(create_swept_tube(f"RearAxle_{tag}", [g2b(s * 18, cy, cz), g2b(hub + s * 4, cy, cz)], 0.032, 0.032, 14, mats["cast_iron"], cap_start=True, cap_end=True))
            parts.append(create_swept_tube(f"TrailingLink_{tag}", [g2b(*leaned(s * 22, -22, cz + 30)), g2b(s * 30, cy - 6, cz + 2)], 0.014, 0.014, 8, mats["brushed_steel"], cap_start=True, cap_end=True))

        # Coil-over damper + rod + helical yellow spring
        top = g2b(*leaned(s * 24.0, 10.0 if is_front else 12.0, cz + (-6.0 if is_front else 8.0)))
        # its top is carried by two legs standing on the body
        feet = (on_top(tub, s * 18.5, cz - 10.0), on_top(tub, s * 17.5, cz + 3.0)) if is_front else (on_top(tub, s * 18.5, cz + 16.0), on_top(tub, s * 17.5, cz + 4.0))
        for k, foot in enumerate(feet):
            parts.append(create_swept_tube(f"StrutLeg_{tag}_{k}", [g2b(*foot), top], 0.013, 0.013, 10, steel))
        parts.append(create_ellipsoid(f"StrutMount_{tag}", top, (0.024, 0.024, 0.024), mats["cast_iron"], 14, 8))
        bottom = g2b(hub - s * (3.0 if is_front else 4.0), cy - 2.0, cz + (-2.0 if is_front else 2.0))
        along = (bottom - top).normalized()
        length = (bottom - top).length
        parts.append(create_swept_tube(f"DamperBody_{tag}", [top, top + along * (length * 0.55)], 0.017, 0.017, 10, mats["cast_dark"], cap_start=True, cap_end=True))
        parts.append(create_swept_tube(f"DamperRod_{tag}", [top + along * (length * 0.50), bottom], 0.008, 0.008, 8, mats["chrome"], cap_end=True))

        side_v = along.cross(Vector((0, 1, 0))).normalized()
        other_v = along.cross(side_v).normalized()
        coil_pts = []
        n_coil = 7 * 14
        for k in range(n_coil + 1):
            t = k / n_coil
            a = k * 2.0 * math.pi / 14.0
            p = top + along * (length * (0.12 + 0.78 * t)) + (side_v * math.cos(a) + other_v * math.sin(a)) * 0.030
            coil_pts.append(p)
        parts.append(create_swept_tube(f"Spring_{tag}", coil_pts, 0.006, 0.006, 6, mats["paint_spring"]))

        # Gold brake caliper
        cal_c = g2b(cx - s * 3.0, cy + wr * 0.42, cz - wr * 0.25)
        parts.append(create_rounded_box(f"Caliper_{tag}", cal_c, (0.022, 0.045, 0.030), 0.010, mats["paint_caliper"], segments=2))

    # Rear differential housing
    parts.append(create_ellipsoid("Differential", g2b(0, rear_axle_y(), -128), (0.11, 0.10, 0.10), mats["cast_iron"], 20, 12))
    return parts


def setup_preview_and_render(wheel_front, wheel_rear):
    """Add temporary mirrored left wheels, ground plane, studio lights, and render 4 views."""
    # Mirrored left wheels for visual preview only (never saved to car.blend/car.glb)
    for src, loc, tag in (
        (wheel_front, g2b(*front_hub(-1)), "L_Front"),
        (wheel_rear, g2b(-59.0, rear_axle_y(), -128.0), "L_Rear"),
    ):
        dup = bpy.data.objects.new(f"PreviewWheel_{tag}", src.data)
        dup.location = loc
        dup.scale = (-1.0, 1.0, 1.0)
        bpy.context.collection.objects.link(dup)

    # Matte asphalt-like ground plane at Z = -0.405
    ground_mat = make_material("preview_ground", 0x3A3D42, metallic=0.0, roughness=0.85)
    bpy.ops.mesh.primitive_plane_add(size=18.0, location=(0.0, 0.0, -0.405))
    ground = bpy.context.active_object
    ground.data.materials.append(ground_mat)

    # Sky world
    world = bpy.data.worlds.new("PreviewWorld")
    bpy.context.scene.world = world
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs[0].default_value = (0.38, 0.52, 0.72, 1.0)
        bg.inputs[1].default_value = 0.85

    target = bpy.data.objects.new("PreviewTarget", None)
    target.location = (0.0, 0.0, 0.02)
    bpy.context.collection.objects.link(target)

    def add_light(name, loc, energy, size, color):
        ld = bpy.data.lights.new(name, "AREA")
        ld.energy = energy
        ld.size = size
        ld.color = color
        lo = bpy.data.objects.new(name, ld)
        lo.location = loc
        bpy.context.collection.objects.link(lo)
        tr = lo.constraints.new("TRACK_TO")
        tr.target = target
        tr.track_axis = "TRACK_NEGATIVE_Z"
        tr.up_axis = "UP_Y"

    add_light("KeySun", (4.5, -5.0, 5.2), 950.0, 2.5, (1.0, 0.96, 0.90))
    add_light("FillSky", (-4.5, -3.5, 2.8), 320.0, 4.0, (0.82, 0.90, 1.0))
    add_light("RimBack", (-2.0, 5.2, 3.4), 520.0, 2.2, (1.0, 0.98, 0.94))

    cam_data = bpy.data.cameras.new("PreviewCam")
    cam_data.lens = 50.0
    cam = bpy.data.objects.new("PreviewCam", cam_data)
    bpy.context.collection.objects.link(cam)
    tr = cam.constraints.new("TRACK_TO")
    tr.target = target
    tr.track_axis = "TRACK_NEGATIVE_Z"
    tr.up_axis = "UP_Y"
    bpy.context.scene.camera = cam

    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 40
    try:
        scene.cycles.use_denoising = True
    except Exception:
        pass
    scene.render.resolution_x = 800
    scene.render.resolution_y = 500
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"

    views = [
        ("preview_front_34.png", (2.65, -3.15, 0.95), (0.0, -0.05, 0.04), 50.0),
        ("preview_rear_34.png", (2.55, 3.05, 0.90), (0.0, 0.15, 0.04), 50.0),
        ("preview_side.png", (4.10, 0.0, 0.12), (0.0, 0.0, 0.02), 55.0),
        ("preview_detail.png", (1.42, -1.75, 0.58), (0.16, -0.95, 0.12), 55.0),
    ]
    for fname, cam_pos, tgt_pos, lens in views:
        target.location = tgt_pos
        cam.location = cam_pos
        cam_data.lens = lens
        scene.render.use_stamp_filename = False  # no folder paths in the previews' metadata
        scene.render.use_stamp_hostname = False
        scene.render.filepath = os.path.join(PREVIEW_DIR, fname)
        bpy.ops.render.render(write_still=True)


def build_materials():
    return {
        "paint_body": make_material("paint_body", 0xB01E26, metallic=0.45, roughness=0.35),
        "paint_cage": make_material("paint_cage", 0x6E1317, metallic=0.50, roughness=0.32),
        "paint_deck": make_material("paint_deck", 0xEEEEFA, metallic=0.15, roughness=0.32, fixed_colour=True),
        "paint_helmet": make_material("paint_helmet", 0xF4F4F0, metallic=0.10, roughness=0.22, fixed_colour=True),
        "paint_helmet_stripe": make_material("paint_helmet_stripe", 0xB01E26, metallic=0.45, roughness=0.30),
        "paint_spring": make_material("paint_spring", 0xF2C418, metallic=0.30, roughness=0.35, fixed_colour=True),
        "paint_caliper": make_material("paint_caliper", 0xD8A020, metallic=0.45, roughness=0.35, fixed_colour=True),
        "chrome": make_material("chrome_trim", 0xE4E5E8, metallic=1.0, roughness=0.06),
        "exhaust": make_material("exhaust_headers", 0xDCDDE0, metallic=1.0, roughness=0.10),
        "brushed_alloy": make_material("brushed_alloy", 0xBFC1C4, metallic=1.0, roughness=0.28),
        "brushed_steel": make_material("brushed_steel", 0x9A9CA0, metallic=1.0, roughness=0.35),
        "cast_iron": make_material("cast_iron", 0x525458, metallic=0.90, roughness=0.55),
        "cast_dark": make_material("cast_dark", 0x323438, metallic=1.0, roughness=0.48),
        "cast_rocker": make_material("cast_rocker", 0x8C1218, metallic=0.30, roughness=0.55),
        "tyre": make_material("tyre_rubber", 0x1D1D1F, metallic=0.0, roughness=0.85),
        "carbon_aero": make_material("carbon_aero", 0x1A1B1E, metallic=0.20, roughness=0.30),
        "padding_vinyl": make_material("padding_vinyl", 0x1C1C1E, metallic=0.0, roughness=0.65),
        "padding_suit": make_material("padding_suit", 0x2A3A8C, metallic=0.0, roughness=0.90),
        "rubber_black": make_material("rubber_black", 0x161618, metallic=0.0, roughness=0.60),
        "rubber_wire": make_material("rubber_wire", 0xD02020, metallic=0.0, roughness=0.50),
        "visor_dark": make_material("visor_dark", 0x0E1116, metallic=0.0, roughness=0.04),
        "glow": make_material("glow_taillight", 0xFF2A1A, metallic=0.0, roughness=0.30),
        "plain_soot": make_material("plain_soot", 0x0B0B0B, metallic=0.0, roughness=0.95),
    }


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)

    mats = build_materials()

    # Build separate wheel objects at their exact +X locations
    wheel_front = build_wheel("wheel_front", FRONT["radius"] / 100.0, FRONT["width"] / 100.0, g2b(*front_hub()), mats)
    wheel_rear = build_wheel("wheel_rear", REAR["radius"] / 100.0, REAR["width"] / 100.0, g2b(59.0, rear_axle_y(), -128.0), mats)

    # Build body parts & join into a single clean 'car_body' mesh (keeps scene tidy & fast)
    body_parts = []
    body_parts.extend(build_tub(mats))
    body_parts.extend(build_driver(mats))
    body_parts.extend(build_rollcage_and_bumpers(mats))
    body_parts.extend(build_spoiler(mats))
    eng_parts, _flames = build_engine_and_flames(mats)
    body_parts.extend(eng_parts)
    body_parts.extend(build_suspension(mats))

    car_body = body_parts[0]
    car_body.name = "car_body"
    join_into_target(car_body, body_parts[1:])

    # Clean save & export BEFORE adding preview cameras/lights/floor/mirrored wheels
    bpy.ops.wm.save_as_mainfile(filepath=BLEND_PATH)
    bpy.ops.export_scene.gltf(
        filepath=GLB_PATH,
        export_format="GLB",
        export_yup=True,
        export_apply=True,
        export_normals=True,
        export_texcoords=True,
        export_extras=True,
        export_materials="EXPORT",
        export_cameras=False,
        export_lights=False,
        export_animations=False,
    )

    setup_preview_and_render(wheel_front, wheel_rear)


if __name__ == "__main__":
    main()
