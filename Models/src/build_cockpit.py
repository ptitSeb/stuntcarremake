"""Build a rugged 80s/90s tubular V8 stunt-car cockpit (cockpit.blend + cockpit.glb) and render previews."""

import math
import os
import bpy
import bmesh
from mathutils import Vector, Matrix

# Reuse shared geometry & wheel helpers from build_car.py
import sys
OUT_DIR = os.path.dirname(os.path.abspath(__file__))
if OUT_DIR not in sys.path:
    sys.path.insert(0, OUT_DIR)

from build_car import (
    g2b,
    make_material,
    ensure_material_slot,
    create_mesh_object,
    join_into_target,
    add_lathe_x_to_bm,
    create_lathe_axis,
    catmull_rom,
    create_swept_tube,
    create_rounded_box,
    create_ellipsoid,
    build_wheel,
)


# Models/src holds this script and the .blend; the game's .glb goes in Models, the renders in Models/previews
MODELS_DIR = os.path.dirname(OUT_DIR)
PREVIEW_DIR = os.path.join(MODELS_DIR, "previews")
BLEND_PATH = os.path.join(OUT_DIR, "cockpit.blend")
GLB_PATH = os.path.join(MODELS_DIR, "cockpit.glb")

VIEW = math.tan(math.radians(22.5))  # 0.41421356
TOP = 1.0 - 2.0 * 16.0 / 200.0      # +0.84
DASH = 1.0 - 2.0 * 153.0 / 200.0    # -0.53
SIDE = (279.0 - 41.0) / 320.0 * (4.0 / 3.0)  # 0.99166667


def build_frame_top(mats, side, top, fz, tube, corner):
    """Straight top bar of frame: separate object 'frame_top', U=0.5 faces driver, V_gltf 0->1 left->right."""
    x_left = -(side - corner) / 100.0
    x_right = (side - corner) / 100.0
    y_pos = -fz / 100.0
    z_pos = top / 100.0
    r = tube / 100.0

    sides = 24
    segs_x = 24
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.verify()

    rings = []
    for i in range(segs_x + 1):
        t = i / segs_x
        x = x_left + (x_right - x_left) * t
        ring = []
        for s in range(sides):
            u = s / sides
            a = 2.0 * math.pi * u
            # u=0 -> -Y (front), u=0.25 -> +Z (up), u=0.5 -> +Y (facing driver), u=0.75 -> -Z (down)
            pos = Vector((x, y_pos - math.cos(a) * r, z_pos + math.sin(a) * r))
            ring.append(bm.verts.new(pos))
        rings.append(ring)

    for i in range(segs_x):
        t0 = i / segs_x
        t1 = (i + 1) / segs_x
        # Blender exports v_gltf = 1 - v_blender -> set v_blender = 1 - t so v_gltf = 0 (left) -> 1 (right)
        v0 = 1.0 - t0
        v1 = 1.0 - t1
        for s in range(sides):
            s_next = (s + 1) % sides
            u0 = s / sides
            u1 = (s + 1) / sides
            f = bm.faces.new((rings[i][s], rings[i + 1][s], rings[i + 1][s_next], rings[i][s_next]))
            f.loops[0][uv_layer].uv = (u0, v0)
            f.loops[1][uv_layer].uv = (u0, v1)
            f.loops[2][uv_layer].uv = (u1, v1)
            f.loops[3][uv_layer].uv = (u1, v0)

    return create_mesh_object("frame_top", bm, mats["frame_top"], smooth=True)


def build_display(mats, panel_fn, dw_cm, vy0, vy1):
    """Single 4:1 flat quad 'display' facing driver, glTF UV (0,0) top-left -> (1,1) bottom-right."""
    offset = Vector((0.0, 0.0025, 0.0015))  # slightly in front of dash carbon face (+Y/-Z in game)
    bl = panel_fn(-dw_cm, vy1) + offset
    tl = panel_fn(-dw_cm, vy0) + offset
    tr = panel_fn(dw_cm, vy0) + offset
    br = panel_fn(dw_cm, vy1) + offset

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.verify()
    v_bl = bm.verts.new(bl)
    v_tl = bm.verts.new(tl)
    v_tr = bm.verts.new(tr)
    v_br = bm.verts.new(br)

    # Winding (BL, TL, TR, BR) faces +Y/+Z toward the driver
    f = bm.faces.new((v_bl, v_tl, v_tr, v_br))
    # Blender UV (0,1)=top-left -> exported glTF UV (0,0)=top-left, (1,1)=bottom-right
    # (the top half of the instruments texture: the lap-time display has the bottom half)
    f.loops[0][uv_layer].uv = (0.0, 0.5)
    f.loops[1][uv_layer].uv = (0.0, 1.0)
    f.loops[2][uv_layer].uv = (1.0, 1.0)
    f.loops[3][uv_layer].uv = (1.0, 0.5)

    return create_mesh_object("display", bm, mats["display"], smooth=False)


# The labels under the middle of two dials, as glowing strokes (in cm, x to the right, y up, from
# the dial's middle; its marks are 1.46 to 1.85 out): "RPM" on the rev counter, two mountain peaks on
# the altimeter. The same as in render/gpu/cockpit_model.cpp.
def _letters():
    out = []
    y0, y1, ym, w, gap = -1.35, -0.75, -1.05, 0.38, 0.14
    x = -(3 * w + 2 * gap) / 2
    r0, r1 = x, x + w					# R
    out += [((r0, y0), (r0, y1)), ((r0, y1), (r1, y1)), ((r1, y1), (r1, ym)), ((r1, ym), (r0, ym)), ((r0 + 0.12, ym), (r1, y0))]
    p0, p1 = r1 + gap, r1 + gap + w		# P
    out += [((p0, y0), (p0, y1)), ((p0, y1), (p1, y1)), ((p1, y1), (p1, ym)), ((p1, ym), (p0, ym))]
    m0, m1 = p1 + gap, p1 + gap + w		# M
    mc = (m0 + m1) / 2
    out += [((m0, y0), (m0, y1)), ((m0, y1), (mc, ym)), ((mc, ym), (m1, y1)), ((m1, y1), (m1, y0))]
    return out


REVS_LABEL = _letters()
# The lap-time display's labels, the same way (in cm, from the bottom middle of each word): "LAP" above
# it, "LAST" below. The same as in render/gpu/cockpit_model.cpp.
LAP_LABEL = [((-0.71, 0.6), (-0.71, 0.0)), ((-0.71, 0.0), (-0.33, 0.0)), ((-0.19, 0.0), (0.0, 0.6)), ((0.0, 0.6), (0.19, 0.0)),
             ((-0.11, 0.22), (0.11, 0.22)), ((0.33, 0.0), (0.33, 0.6)), ((0.33, 0.6), (0.71, 0.6)), ((0.71, 0.6), (0.71, 0.3)),
             ((0.71, 0.3), (0.33, 0.3))]
LAST_LABEL = [((-0.97, 0.6), (-0.97, 0.0)), ((-0.97, 0.0), (-0.59, 0.0)), ((-0.45, 0.0), (-0.26, 0.6)), ((-0.26, 0.6), (-0.07, 0.0)),
              ((-0.37, 0.22), (-0.15, 0.22)), ((0.45, 0.6), (0.07, 0.6)), ((0.07, 0.6), (0.07, 0.3)), ((0.07, 0.3), (0.45, 0.3)),
              ((0.45, 0.3), (0.45, 0.0)), ((0.45, 0.0), (0.07, 0.0)), ((0.59, 0.6), (0.97, 0.6)), ((0.78, 0.6), (0.78, 0.0))]
# The lap-time display: its middle from the dial's place (cm, to the right), its glass's half width and
# height, and where it shows in the instruments texture (1024 by 512 pixels: the main display has the top
# half). The same as in render/gpu/cockpit_model.cpp and BuildDisplay (render/gpu/gpu_renderer.cpp).
LAP_SHIFT, LAP_HALF_W, LAP_HALF_H = -1.6, 2.8, 1.725
LAP_TEXTURE = (40.0, 256.0, 456.0, 512.0)
HEIGHT_LABEL = [((-0.8, -1.35), (-0.3, -0.7)), ((-0.3, -0.7), (0.05, -1.08)), ((0.05, -1.08), (0.35, -0.85)),
                ((0.35, -0.85), (0.8, -1.35)), ((-0.8, -1.35), (0.8, -1.35))]


def build_cockpit_body(mats):
    """Build all static cockpit meshes (cage, scuttle, dash, gauges, steering wheel, V8 & headers)."""
    parts = []
    flames = []

    fz = 62.0
    tube = 2.4
    corner = 9.0
    top = TOP * VIEW * fz + tube      # 23.972 cm
    side = SIDE * VIEW * fz + tube    # 27.868 cm
    dash = DASH * VIEW * fz           # -13.611 cm
    dz = fz - 4.0                     # 58.0 cm
    dTop = DASH * VIEW * dz           # -12.733 cm

    # 1. Roll cage pillars, rear shoulder bars, lower side rails, weld collars & bolts
    for s in (-1, 1):
        pillar = []
        for k in range(9):
            a = k * (math.pi * 0.5) / 8.0
            pillar.append(g2b(s * (side - corner + corner * math.sin(a)), top - corner + corner * math.cos(a), fz))
        pillar.append(g2b(s * side, dash + 2.0, fz))
        pillar.append(g2b(s * (side + 2.0), dash - 14.0, fz - 4.0))
        parts.append(create_swept_tube(f"Pillar_{s}", pillar, tube / 100.0, tube / 100.0, 20, mats["frame"]))

        bend = 0.70710678
        joint = g2b(s * (side - corner + corner * bend), top - corner + corner * bend, fz)
        rear_bar = [
            joint,
            joint + g2b(s * 2.0, 1.0, -6.0),
            g2b(s * (side + 18.0), top - 4.0, fz - 22.0),
            g2b(s * (side + 40.0), top - 18.0, 10.0),
            g2b(s * (side + 52.0), -40.0, -20.0),
        ]
        parts.append(create_swept_tube(f"RearCageBar_{s}", rear_bar, tube * 0.95 / 100.0, tube * 0.95 / 100.0, 16, mats["frame"], smooth_steps=6))
        # Weld collar / gusset sleeve at top-corner joint & junction with frame_top
        parts.append(create_ellipsoid(f"CornerWeld_{s}", joint, (tube * 1.22 / 100.0,) * 3, mats["frame"], 18, 12))
        top_weld_pos = g2b(s * (side - corner), top, fz)
        parts.append(create_swept_tube(f"TopWeldCollar_{s}", [top_weld_pos - Vector((s * 0.015, 0, 0)), top_weld_pos + Vector((s * 0.015, 0, 0))], 0.027, 0.027, 16, mats["frame"], cap_start=True, cap_end=True))

        # Foam padding sleeve sampled directly along the smoothed rear cage bar (zero clipping)
        smooth_rear = catmull_rom(rear_bar, 6)
        pad_start = max(1, len(smooth_rear) // 4)
        pad_end = min(len(smooth_rear) - 1, (len(smooth_rear) * 3) // 4)
        parts.append(create_swept_tube(f"CagePad_{s}", smooth_rear[pad_start:pad_end], 0.034, 0.034, 14, mats["padding"], cap_start=True, cap_end=True))

        # Lower side rail
        lower_rail = [
            g2b(s * (side + 1.0), dash - 6.0, fz - 3.0),
            g2b(s * (side + 20.0), dash - 8.0, fz - 18.0),
            g2b(s * (side + 38.0), dash - 10.0, 0.0),
            g2b(s * (side + 42.0), dash - 12.0, -40.0),
        ]
        parts.append(create_swept_tube(f"LowerRail_{s}", lower_rail, tube * 0.9 / 100.0, tube * 0.9 / 100.0, 16, mats["frame"], smooth_steps=6))

        # Chrome mounting bolts where pillar meets dash
        for k in range(2):
            bolt_pos = g2b(s * (side - 2.5), dash - 3.0 - k * 4.0, fz - tube - 0.3)
            parts.append(create_lathe_axis(f"FrameBolt_{s}_{k}", [(0.0, 0.0), (0.012, 0.0), (0.012, 0.008), (0.0, 0.009)], bolt_pos, (0, 1, 0), 6, mats["chrome"]))

    # 2. Curved painted scuttle ahead of dashboard
    zs = [fz - 4.0, fz + 8.0, fz + 30.0, fz + 55.0, fz + 80.0]
    lifts = [0.0, -1.5, -6.0, -13.0, -20.0]
    raw_rings = []
    for i in range(5):
        ring = []
        width = side + 22.0 - i * 4.8
        for k in range(25):
            x_norm = -1.0 + 2.0 * k / 24.0
            hump = 1.0 - x_norm * x_norm
            ring.append(g2b(x_norm * width, dash - 1.0 + lifts[i] - (1.0 - hump) * 9.0, zs[i]))
        raw_rings.append(ring)

    scuttle_lines = [catmull_rom([r[k] for r in raw_rings], 5) for k in range(25)]
    n_sc = len(scuttle_lines[0])
    bm_sc = bmesh.new()
    uv_sc = bm_sc.loops.layers.uv.verify()
    sc_grid = [[bm_sc.verts.new(scuttle_lines[k][j]) for k in range(25)] for j in range(n_sc)]
    for j in range(n_sc - 1):
        for k in range(24):
            f = bm_sc.faces.new((sc_grid[j][k], sc_grid[j][k + 1], sc_grid[j + 1][k + 1], sc_grid[j + 1][k]))
            f.loops[0][uv_sc].uv = (k / 24.0, j / (n_sc - 1))
            f.loops[1][uv_sc].uv = ((k + 1) / 24.0, j / (n_sc - 1))
            f.loops[2][uv_sc].uv = ((k + 1) / 24.0, (j + 1) / (n_sc - 1))
            f.loops[3][uv_sc].uv = (k / 24.0, (j + 1) / (n_sc - 1))
    parts.append(create_mesh_object("Scuttle", bm_sc, mats["paint_panel"], smooth=True))

    # 3. Dashboard lower crossbar (cleanly capped inside side pillars, no ugly sticking-out ends)
    parts.append(create_swept_tube("DashCrossbar", [g2b(-(side + 2.0), dTop + 0.6, dz + 1.2), g2b(side + 2.0, dTop + 0.6, dz + 1.2)], tube * 0.9 / 100.0, tube * 0.9 / 100.0, 20, mats["frame"], cap_start=True, cap_end=True))

    # Dashboard sloped carbon panel
    def panel_fn(xg, vy):
        return g2b(xg, dTop - 1.2 - vy * 8.5, dz - 0.6 - vy * 7.0)

    bm_dash = bmesh.new()
    uv_dash = bm_dash.loops.layers.uv.verify()
    dash_w = side + 8.0
    nu_d, nv_d = 24, 6
    d_grid = []
    for j in range(nv_d + 1):
        vy = j / nv_d
        row = []
        for i in range(nu_d + 1):
            xg = (i / nu_d * 2.0 - 1.0) * dash_w
            row.append(bm_dash.verts.new(panel_fn(xg, vy)))
        d_grid.append(row)
    for j in range(nv_d):
        for i in range(nu_d):
            f = bm_dash.faces.new((d_grid[j][i], d_grid[j + 1][i], d_grid[j + 1][i + 1], d_grid[j][i + 1]))
            # Carbon UV scale: ~1 UV unit = 14 cm (panel width ~72 cm -> ~5.1 UV, height ~11 cm -> ~0.8 UV)
            for lp in f.loops:
                co = lp.vert.co
                lp[uv_dash].uv = (co.x / 0.14, (co.z - co.y * 0.4) / 0.14)
    parts.append(create_mesh_object("DashCarbon", bm_dash, mats["carbon"], smooth=True))

    # Lower dash apron out of sight below panel
    bm_apr = bmesh.new()
    uv_apr = bm_apr.loops.layers.uv.verify()
    a_bl = panel_fn(-dash_w, 1.0) + Vector((0, 0, -0.20))
    a_tl = panel_fn(-dash_w, 1.0)
    a_tr = panel_fn(dash_w, 1.0)
    a_br = panel_fn(dash_w, 1.0) + Vector((0, 0, -0.20))
    fa = bm_apr.faces.new([bm_apr.verts.new(p) for p in (a_bl, a_tl, a_tr, a_br)])
    for lp in fa.loops:
        lp[uv_apr].uv = (lp.vert.co.x / 0.14, lp.vert.co.z / 0.14)
    parts.append(create_mesh_object("DashApron", bm_apr, mats["carbon"], smooth=False))

    # Display chrome bezel + corner hex screws (around exact 4:1 display)
    dw_cm = 16.40
    vy0, vy1 = 0.08, 0.8247
    bez_off = Vector((0.0, 0.0032, 0.0020))
    bez_pts = [
        panel_fn(-dw_cm - 0.5, vy0 - 0.03) + bez_off,
        panel_fn(dw_cm + 0.5, vy0 - 0.03) + bez_off,
        panel_fn(dw_cm + 0.5, vy1 + 0.03) + bez_off,
        panel_fn(-dw_cm - 0.5, vy1 + 0.03) + bez_off,
        panel_fn(-dw_cm - 0.5, vy0 - 0.03) + bez_off,
    ]
    parts.append(create_swept_tube("DisplayBezel", bez_pts, 0.0035, 0.0035, 8, mats["chrome"]))

    # Small analog gauges, toggle switches & warning lamps on each side
    p_u = (panel_fn(1.0, 0.0) - panel_fn(0.0, 0.0)).normalized()
    p_v = (panel_fn(0.0, 1.0) - panel_fn(0.0, 0.0)).normalized()
    panel_n = p_u.cross(p_v).normalized()  # faces driver (+Y/+Z)

    # Three of the dials have needles the game turns, each an object of its own pointing straight
    # up its dial. Right of the display, inside: the game's speed (F9 and F10), "speed_needle",
    # straight up at the green mark for the normal one; the marks are for a quarter, half, double
    # and four times it. Left, inside: the engine's revs, "revs_needle", from bottom left round to
    # the red marks. Right, outside: the car's height, "height_needle", from the amber mark at half
    # past seven (the ground) to half past three (the track's highest road), then into the red for jumps.
    # Left, outside, in place of a fourth dial: the lap times, on a red LED display (LAP_*).
    speed_needle = None
    needles = {(1, 0): "speed_needle", (-1, 0): "revs_needle", (1, 1): "height_needle"}
    face = Matrix((-p_u, -p_v, panel_n)).transposed().to_4x4()  # from a dial's face: y up, z to the driver

    for s in (-1, 1):
        for k in range(2):
            at = panel_fn(s * (dw_cm + 4.3 + k * 5.2), 0.36) + panel_n * 0.001
            if (s, k) == (-1, 1):
                # The lap-time display: a black housing standing out from the panel, its glass (showing part
                # of the instruments texture) in a chrome bezel, "LAP" above and "LAST" below (x to the right,
                # y up, in cm from the display's middle)
                place = Matrix.Translation(at) @ face

                def on_face(x, y, z):
                    return place @ Vector((-(LAP_SHIFT + x) / 100, y / 100, z))

                bm = bmesh.new()
                uv_layer = bm.loops.layers.uv.verify()
                housing = create_rounded_box("LapDisplayHousing", (0.0, 0.0, 0.0), (LAP_HALF_W / 100 + 0.005, LAP_HALF_H / 100 + 0.005, 0.003),
                                             0.0015, mats["rubber_black"], segments=2)
                housing.data.transform(place @ Matrix.Translation((-LAP_SHIFT / 100, 0.0, 0.003)))
                parts.append(housing)
                corners = [on_face(-LAP_HALF_W, -LAP_HALF_H, 0.0061), on_face(-LAP_HALF_W, LAP_HALF_H, 0.0061),
                           on_face(LAP_HALF_W, LAP_HALF_H, 0.0061), on_face(LAP_HALF_W, -LAP_HALF_H, 0.0061)]
                lap_face = bm.faces.new([bm.verts.new(c) for c in corners])
                u0, t0, u1, t1 = LAP_TEXTURE
                # (Blender's v is up from the bottom: glTF's, down from the top, is 1 - v)
                uvs = [(u0, t1), (u0, t0), (u1, t0), (u1, t1)]
                for lp, (px, py) in zip(lap_face.loops, uvs):
                    lp[uv_layer].uv = (px / 1024.0, 1.0 - py / 512.0)
                if lap_face.normal.dot(panel_n) < 0:
                    lap_face.normal_flip()
                parts.append(create_mesh_object("LapDisplay", bm, mats["display"], smooth=False))
                # the bezel: four straight chrome bars round the glass (a tube swept round the corners
                # would twist along the sides)
                bars = [(0.0, LAP_HALF_H + 0.25, LAP_HALF_W + 0.5, 0.25), (0.0, -LAP_HALF_H - 0.25, LAP_HALF_W + 0.5, 0.25),
                        (LAP_HALF_W + 0.25, 0.0, 0.25, LAP_HALF_H + 0.5), (-LAP_HALF_W - 0.25, 0.0, 0.25, LAP_HALF_H + 0.5)]
                for i, (bx, by, hx, hy) in enumerate(bars):
                    bar = create_rounded_box(f"LapDisplayBezel_{i}", (0.0, 0.0, 0.0), (hx / 100, hy / 100, 0.00225), 0.0018, mats["chrome"], segments=2)
                    bar.data.transform(place @ Matrix.Translation((-(LAP_SHIFT + bx) / 100, by / 100, 0.0068)))
                    parts.append(bar)
                for word, strokes, y in (("Lap", LAP_LABEL, LAP_HALF_H + 0.75), ("Last", LAST_LABEL, -LAP_HALF_H - 1.35)):
                    for i, ((ax, ay), (bx, by)) in enumerate(strokes):
                        a, b = on_face(ax, ay + y, 0.0), on_face(bx, by + y, 0.0)
                        mid = place.inverted() @ ((a + b) / 2)
                        dx, dy = bx - ax, by - ay
                        length = math.hypot(dx, dy) / 100
                        box = create_rounded_box(f"{word}Label_{i}", (0.0, 0.0, 0.0), (0.00035, length / 2 + 0.00035, 0.0003), 0.0001, mats["glow_marks"], segments=1)
                        box.data.transform(place @ Matrix.Translation((mid.x, mid.y, 0.0024)) @ Matrix.Rotation(math.atan2(dx, dy), 4, "Z"))
                        parts.append(box)
                continue
            bezel_prof = [
                (0.000, 0.000),
                (0.020, 0.000),
                (0.023, 0.0035),
                (0.023, 0.0065),
                (0.020, 0.0075),
                (0.0185, 0.0055),
            ]
            parts.append(create_lathe_axis(f"GaugeBezel_{s}_{k}", bezel_prof, at, panel_n, 24, mats["chrome"]))
            parts.append(create_lathe_axis(f"GaugeGlass_{s}_{k}", [(0.0, 0.0055), (0.019, 0.0055)], at, panel_n, 24, mats["visor"]))
            if (s, k) in needles:
                place = Matrix.Translation(at) @ face

                def on_dial(name, x, y, half_x, half_y, mat, angle=0.0):
                    # angle: clockwise, as the driver sees it, about the dial's middle (x is to the right)
                    box = create_rounded_box(name, (-x, y, 0.0064), (half_x, half_y, 0.0003), 0.0001, mats[mat], segments=1)
                    box.data.transform(place @ Matrix.Rotation(math.radians(angle), 4, "Z"))
                    parts.append(box)

                def stroke(name, a, b, half_width=0.00035):
                    # a glowing line on the dial's face from a to b (x to the right, y up, from its middle)
                    dx, dy = b[0] - a[0], b[1] - a[1]
                    length = math.hypot(dx, dy)
                    box = create_rounded_box(name, (0.0, 0.0, 0.0064), (half_width, length / 2 + half_width, 0.0003), 0.0001, mats["glow_marks"], segments=1)
                    box.data.transform(place @ Matrix.Translation((-(a[0] + b[0]) / 2, (a[1] + b[1]) / 2, 0.0)) @ Matrix.Rotation(math.atan2(dx, dy), 4, "Z"))
                    parts.append(box)

                def label(name, strokes):
                    # strokes in cm, as DIAL_LABEL_* in render/gpu/cockpit_model.cpp
                    for i, (a, b) in enumerate(strokes):
                        stroke(f"{name}_{i}", (a[0] / 100, a[1] / 100), (b[0] / 100, b[1] / 100))

                name = needles[(s, k)]
                if name == "speed_needle":
                    on_dial("SpeedMark_1", 0.0, 0.0158, 0.0014, 0.0026, "glow_green")
                    for angle in (-120, -60, 60, 120):
                        on_dial(f"SpeedMark_{angle}", 0.0, 0.0164, 0.0006, 0.0018, "glow_marks", angle)
                    on_dial("SpeedMinus", -0.0080, -0.0105, 0.0026, 0.0006, "glow_marks")
                    on_dial("SpeedPlusAcross", 0.0080, -0.0105, 0.0026, 0.0006, "glow_marks")
                    on_dial("SpeedPlusUp", 0.0080, -0.0105, 0.0006, 0.0026, "glow_marks")
                elif name == "revs_needle":
                    for m in range(10):		# from no revs, three-eighths of a turn left, to the same right
                        angle = -135 + m * 30
                        on_dial(f"RevsMark_{m}", 0.0, 0.0164, 0.0006, 0.0018, "glow_red" if m >= 8 else "glow_marks", angle)
                    label("RevsLabel", REVS_LABEL)
                else:
                    # from the ground at half past seven (amber) to the track's highest road at half
                    # past three (big), then a red arc on to half past four for jumps from the top
                    for m in range(9):
                        angle = -135 + m * 30
                        if m == 0:
                            on_dial("HeightMark_0", 0.0, 0.0158, 0.0014, 0.0026, "glow_amber", angle)
                        elif m == 8:
                            on_dial("HeightMark_8", 0.0, 0.0158, 0.0014, 0.0026, "glow_marks", angle)
                        else:
                            on_dial(f"HeightMark_{m}", 0.0, 0.0164, 0.0006, 0.0018, "glow_marks", angle)
                    for i in range(6):
                        on_dial(f"HeightRed_{i}", 0.0, 0.0174, 0.00085, 0.0008, "glow_red", 107.5 + i * 5)
                    on_dial("HeightRedEnd", 0.0, 0.0164, 0.0006, 0.0018, "glow_red", 135)
                    label("HeightLabel", HEIGHT_LABEL)

                needle = create_rounded_box(name, (0.0, 0.0058, 0.0), (0.0011, 0.0088, 0.0006), 0.0004, mats["glow_needle"], segments=1)
                needle.matrix_world = Matrix.Translation(at + panel_n * 0.0074) @ face
                if name == "speed_needle":
                    speed_needle = needle
                parts.append(create_ellipsoid(f"GaugePin_{s}_{k}", at + panel_n * 0.0080, (0.0025, 0.0020, 0.0025), mats["chrome"], 10, 6))
                continue
            # Glowing orange needle slightly rotated in panel plane
            ang = 0.35 * s + 0.25 * k
            needle_c = at + panel_n * 0.0068 + Vector((s * 0.002, 0.0, 0.003))
            parts.append(create_rounded_box(f"GaugeNeedle_{s}_{k}", needle_c, (0.0014, 0.0008, 0.010), 0.0005, mats["glow_needle"], segments=1, rot_euler=(-0.68, ang, 0.0)))
            parts.append(create_ellipsoid(f"GaugePin_{s}_{k}", at + panel_n * 0.0072, (0.0025, 0.0020, 0.0025), mats["chrome"], 10, 6))

        for k in range(3):
            sw_at = panel_fn(s * (dw_cm + 3.2 + k * 3.3), 0.78)
            parts.append(create_rounded_box(f"SwitchBase_{s}_{k}", sw_at + panel_n * 0.0025, (0.0085, 0.003, 0.0055), 0.002, mats["rubber_black"], segments=1, rot_euler=(-0.68, 0.0, 0.0)))
            parts.append(create_lathe_axis(f"SwitchNut_{s}_{k}", [(0.003, 0.004), (0.0055, 0.004), (0.0055, 0.007), (0.003, 0.007)], sw_at, panel_n, 6, mats["chrome"]))
            parts.append(create_swept_tube(f"SwitchToggle_{s}_{k}", [sw_at + panel_n * 0.006, sw_at + panel_n * 0.020 + Vector((0, 0, -0.004))], 0.0022, 0.0024, 8, mats["chrome"], cap_end=True))

        # Warning lamp with chrome collar
        lamp_at = panel_fn(s * (dw_cm + 2.2), 0.09)
        parts.append(create_lathe_axis(f"LampRing_{s}", [(0.005, 0.001), (0.008, 0.001), (0.008, 0.0035), (0.005, 0.0035)], lamp_at, panel_n, 14, mats["chrome"]))
        lamp_mat = mats["glow_green"] if s < 0 else mats["glow_amber"]
        parts.append(create_ellipsoid(f"LampBulb_{s}", lamp_at + panel_n * 0.0035, (0.0055, 0.0035, 0.0055), lamp_mat, 12, 8))

    # 4. Steering wheel (padded leather rim, 3 brushed spokes, boss & column). The rim, marker,
    # spokes and boss go in steering_parts: main() makes them one object, "steering_wheel", which
    # the game turns with the steering; the column stays in the body
    steering_parts = []
    sw_centre = g2b(0.0, -0.97 * VIEW * 30.0 - 11.0, 30.0)
    sw_axis = Vector((0.0, 1.0, 0.42)).normalized()  # Blender (+Y, +Z) corresponds to game (0, +0.42, -1)
    across = Vector((1.0, 0.0, 0.0))
    upward = -sw_axis.cross(across).normalized()
    rim_pts = []
    for k in range(65):
        a = k * 2.0 * math.pi / 64.0
        rim_pts.append(sw_centre + (across * math.cos(a) + upward * math.sin(a)) * 0.110)
    steering_parts.append(create_swept_tube("SteeringRim", rim_pts, 0.0135, 0.0135, 14, mats["padding"]))

    # Small red 12-o'clock top-center leather band
    band_pts = []
    for k in range(7):
        a = math.pi * 0.5 + (k - 3) * 0.045
        band_pts.append(sw_centre + (across * math.cos(a) + upward * math.sin(a)) * 0.110)
    steering_parts.append(create_swept_tube("SteeringTopMarker", band_pts, 0.0142, 0.0142, 12, mats["paint_marker"], cap_start=True, cap_end=True))

    for k in range(3):
        a = -math.pi * 0.5 if k == 1 else (math.pi * 1.5 + (k - 1) * math.pi * 0.62)
        dir_v = across * math.cos(a) + upward * math.sin(a)
        steering_parts.append(create_swept_tube(f"SteeringSpoke_{k}", [sw_centre + dir_v * 0.030, sw_centre + dir_v * 0.102], 0.008, 0.008, 10, mats["brushed_alloy"]))
    boss_prof = [(0.0, 0.0), (0.034, 0.0), (0.034, 0.010), (0.026, 0.018), (0.0, 0.020)]
    steering_parts.append(create_lathe_axis("SteeringBoss", boss_prof, sw_centre, sw_axis, 24, mats["brushed_alloy"]))
    parts.append(create_swept_tube("SteeringColumn", [sw_centre - sw_axis * 0.010, sw_centre - sw_axis * 0.300], 0.014, 0.014, 12, mats["brushed_steel"]))

    # 5. Exposed supercharged V8 engine + 8 side-swept chrome exhaust headers + flame_1..8
    ez = 128.0
    eTop = -0.27 * VIEW * ez  # -14.31 cm
    parts.append(create_rounded_box("EngineBlock", g2b(0.0, eTop - 30.0, ez), (0.24, 0.34, 0.12), 0.040, mats["cast_iron"]))
    parts.append(create_rounded_box("BlowerCase", g2b(0.0, eTop - 14.0, ez - 2.0), (0.15, 0.24, 0.060), 0.025, mats["brushed_alloy"]))
    for i in range(7):
        parts.append(create_rounded_box(f"BlowerRib_{i}", g2b(0.0, eTop - 14.0, ez - 20.0 + i * 6.6), (0.156, 0.006, 0.065), 0.005, mats["brushed_alloy"], segments=1))
    parts.append(create_rounded_box("InjectorPlate", g2b(0.0, eTop - 7.3, ez - 2.0), (0.16, 0.17, 0.018), 0.010, mats["brushed_alloy"]))

    stack_prof = [
        (0.026, 0.000),
        (0.025, 0.012),
        (0.029, 0.026),
        (0.037, 0.036),
        (0.034, 0.041),
        (0.022, 0.034),
        (0.020, 0.008),
    ]
    for row in range(4):
        for s in (-1, 1):
            at = g2b(s * 7.5, eTop - 5.7, ez - 12.0 + row * 8.0)
            parts.append(create_lathe_axis(f"CockpitStack_{row}_{s}", stack_prof, at, (0, 0, 1), 20, mats["chrome"]))
            parts.append(create_swept_tube(f"CockpitStackBore_{row}_{s}", [at + Vector((0, 0, 0.006)), at + Vector((0, 0, 0.035))], 0.020, 0.020, 14, mats["plain_soot"], cap_start=True))

    flame_idx = 1
    for s in (-1, 1):
        parts.append(
            create_rounded_box(
                f"CockpitRocker_{s}",
                g2b(s * 18.0, eTop - 17.0, ez),
                (0.070, 0.30, 0.040),
                0.026,
                mats["cast_rocker"],
                rot_euler=(0.0, s * 0.5, 0.0),
            )
        )
        for i in range(4):
            zg = ez - 24.0 + i * 12.5
            out = 13.0 + i * 6.5
            ctrl = [
                g2b(s * 22.0, eTop - 28.0, zg),
                g2b(s * 27.0, eTop - 26.0, zg),
                g2b(s * (out + 4.0), eTop - 17.0, zg - 2.0),
                g2b(s * (out + 6.0), eTop - 6.0, zg - 6.0),
                g2b(s * (out + 6.5), eTop + 8.0 - i * 1.0, zg - 12.0),
            ]
            parts.append(create_swept_tube(f"CockpitExhaust_{s}_{i}", ctrl, 0.029, 0.039, 18, mats["exhaust"], smooth_steps=8, uv_mode="exhaust"))

            smooth_p = catmull_rom(ctrl, 8)
            end = smooth_p[-1]
            direction = (smooth_p[-1] - smooth_p[-2]).normalized()
            parts.append(create_swept_tube(f"CockpitExhaustBore_{s}_{i}", [end - direction * 0.032, end - direction * 0.001], 0.029, 0.032, 16, mats["plain_soot"], cap_start=True))

            empty = bpy.data.objects.new(f"flame_{flame_idx}", None)
            empty.empty_display_type = "SINGLE_ARROW"
            empty.empty_display_size = 0.08
            empty.location = end - direction * 0.010
            empty.rotation_mode = "QUATERNION"
            empty.rotation_quaternion = direction.to_track_quat("Z", "Y")
            empty["scr_radius"] = 0.029
            bpy.context.collection.objects.link(empty)
            flames.append(empty)
            flame_idx += 1

    return parts, flames, (steering_parts, sw_centre, sw_axis), speed_needle


def build_cockpit_arms(arm_pivot_r, wheel_centre_r, hub_inset, mats):
    """Build 'cockpit_arms' with origin at inner pivot arm_pivot_r and scr_hub_inset custom property."""
    hub_local = wheel_centre_r - arm_pivot_r - Vector((hub_inset, 0.0, 0.0))
    parts = [
        create_swept_tube("ArmLower", [Vector((0.0, 0.09, -0.03)), hub_local + Vector((0.0, 0.0, -0.045)), Vector((0.0, -0.09, -0.03))], 0.010, 0.010, 10, mats["brushed_steel"]),
        create_swept_tube("ArmUpper", [Vector((0.0, 0.07, 0.05)), hub_local + Vector((0.0, 0.0, 0.055)), Vector((0.0, -0.07, 0.05))], 0.009, 0.009, 10, mats["brushed_steel"]),
        create_rounded_box("ArmUpright", hub_local + Vector((0.005, 0.0, 0.005)), (0.015, 0.022, 0.065), 0.009, mats["cast_iron"], segments=2),
        create_swept_tube("ArmStubAxle", [hub_local, hub_local + Vector((0.04, 0.0, 0.0))], 0.016, 0.016, 12, mats["brushed_steel"], cap_end=True),
        create_rounded_box("ArmCaliper", hub_local + Vector((0.03, 0.035, 0.05)), (0.016, 0.032, 0.022), 0.008, mats["paint_caliper"], segments=2),
    ]
    # Compact coil-over shock & yellow spring
    sh_top = Vector((0.02, 0.02, 0.09))
    sh_bot = hub_local + Vector((-0.02, 0.02, -0.01))
    along = (sh_bot - sh_top).normalized()
    length = (sh_bot - sh_top).length
    parts.append(create_swept_tube("ArmDamper", [sh_top, sh_top + along * (length * 0.55)], 0.012, 0.012, 10, mats["cast_dark"], cap_start=True, cap_end=True))
    parts.append(create_swept_tube("ArmRod", [sh_top + along * (length * 0.50), sh_bot], 0.006, 0.006, 8, mats["chrome"], cap_end=True))
    side_v = along.cross(Vector((0, 1, 0))).normalized()
    other_v = along.cross(side_v).normalized()
    coil = []
    for k in range(6 * 12 + 1):
        t = k / (6 * 12)
        a = k * 2.0 * math.pi / 12.0
        coil.append(sh_top + along * (length * (0.12 + 0.78 * t)) + (side_v * math.cos(a) + other_v * math.sin(a)) * 0.022)
    parts.append(create_swept_tube("ArmSpring", coil, 0.0045, 0.0045, 6, mats["paint_spring"]))

    # Move all parts by arm_pivot_r, create root 'cockpit_arms' at arm_pivot_r, and join
    root_bm = bmesh.new()
    root_bm.loops.layers.uv.verify()
    arms_obj = create_mesh_object("cockpit_arms", root_bm, mats["brushed_steel"], location=arm_pivot_r, smooth=True)
    arms_obj["scr_hub_inset"] = float(hub_inset)
    for p in parts:
        p.location += arm_pivot_r
    join_into_target(arms_obj, parts)
    return arms_obj


def render_previews(cockpit_wheel, cockpit_arms, wheel_centre_r, arm_pivot_r):
    """Add temporary mirrored left wheel/arms, lights, and render 16:10 driver POV + 3/4 overview."""
    wheel_l = bpy.data.objects.new("PreviewWheel_L", cockpit_wheel.data)
    wheel_l.location = (-wheel_centre_r.x, wheel_centre_r.y, wheel_centre_r.z)
    wheel_l.scale = (-1.0, 1.0, 1.0)
    bpy.context.collection.objects.link(wheel_l)

    arms_l = bpy.data.objects.new("PreviewArms_L", cockpit_arms.data)
    arms_l.location = (-arm_pivot_r.x, arm_pivot_r.y, arm_pivot_r.z)
    arms_l.scale = (-1.0, 1.0, 1.0)
    bpy.context.collection.objects.link(arms_l)

    # Sky & daylight world matching Stunt Car Racer atmosphere
    world = bpy.data.worlds.new("CockpitPreviewWorld")
    bpy.context.scene.world = world
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs[0].default_value = (0.45, 0.62, 0.86, 1.0)
        bg.inputs[1].default_value = 1.1

    # Sun light matching gpu_renderer.cpp SUN_DIRECTION (0.655, 0.574, 0.491) -> Blender (+0.655, -0.491, +0.574)
    sun_d = bpy.data.lights.new("Sun", "SUN")
    sun_d.energy = 3.2
    sun_d.color = (1.0, 0.97, 0.92)
    sun_o = bpy.data.objects.new("Sun", sun_d)
    sun_o.rotation_mode = "QUATERNION"
    sun_o.rotation_quaternion = Vector((0.655, -0.491, 0.574)).to_track_quat("Z", "Y")
    bpy.context.collection.objects.link(sun_o)

    # Subtle dash fill light so gauge needles/bezel read clearly in preview
    fill_d = bpy.data.lights.new("CabinFill", "AREA")
    fill_d.energy = 8.0
    fill_d.size = 0.6
    fill_o = bpy.data.objects.new("CabinFill", fill_d)
    fill_o.location = (0.0, 0.15, 0.35)
    bpy.context.collection.objects.link(fill_o)

    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 40
    try:
        scene.cycles.use_denoising = True
    except Exception:
        pass
    scene.render.image_settings.file_format = "PNG"

    # 1. Exact 16:10 driver's POV camera: origin (0,0,0), looking along -Y, 45 deg vertical FOV
    pov_target = bpy.data.objects.new("POVTarget", None)
    pov_target.location = (0.0, -1.0, 0.0)
    bpy.context.collection.objects.link(pov_target)

    cam_data = bpy.data.cameras.new("POVCamera")
    cam_data.sensor_fit = "VERTICAL"
    cam_data.angle = math.radians(45.0)
    cam_data.clip_start = 0.02
    cam_data.clip_end = 100.0
    cam = bpy.data.objects.new("POVCamera", cam_data)
    cam.location = (0.0, 0.0, 0.0)
    pov_tr = cam.constraints.new("TRACK_TO")
    pov_tr.target = pov_target
    pov_tr.track_axis = "TRACK_NEGATIVE_Z"
    pov_tr.up_axis = "UP_Y"
    bpy.context.collection.objects.link(cam)
    scene.camera = cam

    scene.render.resolution_x = 1280
    scene.render.resolution_y = 800
    scene.render.resolution_percentage = 100
    scene.render.use_stamp_filename = False  # no folder paths in the previews' metadata
    scene.render.use_stamp_hostname = False
    scene.render.filepath = os.path.join(PREVIEW_DIR, "cockpit_pov_16x10.png")
    bpy.ops.render.render(write_still=True)

    # 2. 3/4 exterior overview of cockpit assembly
    cam.constraints.remove(pov_tr)
    target = bpy.data.objects.new("OverviewTarget", None)
    target.location = (0.0, -0.78, -0.05)
    bpy.context.collection.objects.link(target)
    cam_data.sensor_fit = "AUTO"
    cam_data.lens = 45.0
    cam.location = (1.35, 0.55, 0.62)
    tr = cam.constraints.new("TRACK_TO")
    tr.target = target
    tr.track_axis = "TRACK_NEGATIVE_Z"
    tr.up_axis = "UP_Y"
    scene.render.resolution_x = 800
    scene.render.resolution_y = 500
    scene.render.filepath = os.path.join(PREVIEW_DIR, "cockpit_overview_34.png")
    bpy.ops.render.render(write_still=True)


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)

    mats = {
        "frame_top": make_material("frame_top", 0x8F1D22, metallic=0.50, roughness=0.30),
        "frame": make_material("paint_frame", 0x8F1D22, metallic=0.50, roughness=0.30),
        "paint_panel": make_material("paint_panel", 0x2A5FC4, metallic=0.45, roughness=0.32, fixed_colour=True),
        "paint_marker": make_material("paint_marker", 0xD02020, metallic=0.20, roughness=0.45, fixed_colour=True),
        "paint_spring": make_material("paint_spring", 0xF2C418, metallic=0.30, roughness=0.35, fixed_colour=True),
        "paint_caliper": make_material("paint_caliper", 0xD8A020, metallic=0.45, roughness=0.35, fixed_colour=True),
        "padding": make_material("padding_vinyl", 0x19191B, metallic=0.0, roughness=0.62),
        "carbon": make_material("carbon_dash", 0x16171A, metallic=0.20, roughness=0.30),
        "chrome": make_material("chrome_trim", 0xE4E5E8, metallic=1.0, roughness=0.06),
        "exhaust": make_material("exhaust_headers", 0xDCDDE0, metallic=1.0, roughness=0.10),
        "brushed_alloy": make_material("brushed_alloy", 0xBFC1C4, metallic=1.0, roughness=0.28),
        "brushed_steel": make_material("brushed_steel", 0x9A9CA0, metallic=1.0, roughness=0.35),
        "cast_iron": make_material("cast_iron", 0x55575B, metallic=0.90, roughness=0.55),
        "cast_dark": make_material("cast_dark", 0x323438, metallic=1.0, roughness=0.48),
        "cast_rocker": make_material("cast_rocker", 0x8C1218, metallic=0.30, roughness=0.55),
        "tyre": make_material("tyre_rubber", 0x1D1D1F, metallic=0.0, roughness=0.85),
        "rubber_black": make_material("rubber_black", 0x141416, metallic=0.0, roughness=0.60),
        "visor": make_material("visor_dark", 0x0D1012, metallic=0.0, roughness=0.05),
        "display": make_material("display_screen", 0x0A1418, metallic=0.0, roughness=0.05),
        "glow_needle": make_material("glow_needle", 0xFF6A10, metallic=0.0, roughness=0.40),
        "glow_marks": make_material("glow_marks", 0xC8D8DC, metallic=0.0, roughness=0.40),
        "glow_green": make_material("glow_green", 0x30FF40, metallic=0.0, roughness=0.20),
        "glow_amber": make_material("glow_amber", 0xFFB020, metallic=0.0, roughness=0.20),
        "glow_red": make_material("glow_red", 0xFF2A20, metallic=0.0, roughness=0.20),
        "plain_soot": make_material("plain_soot", 0x0B0B0B, metallic=0.0, roughness=0.95),
    }

    fz = 62.0
    tube = 2.4
    corner = 9.0
    top = TOP * VIEW * fz + tube
    side = SIDE * VIEW * fz + tube
    dz = fz - 4.0
    dTop = DASH * VIEW * dz

    def panel_fn(xg, vy):
        return g2b(xg, dTop - 1.2 - vy * 8.5, dz - 0.6 - vy * 7.0)

    # 1. REQUIRED separate objects
    frame_top = build_frame_top(mats, side, top, fz, tube, corner)
    display = build_display(mats, panel_fn, 16.40, 0.08, 0.8247)

    wheel_radius = 0.13
    wheel_centre_r = g2b(47.0, -0.25 * VIEW * 112.0 - 13.0, 112.0)
    arm_pivot_r = g2b(22.0, -0.25 * VIEW * 112.0 - 15.0, 112.0)
    hub_inset = 0.08

    cockpit_wheel = build_wheel("cockpit_wheel", wheel_radius, 0.12, wheel_centre_r, mats)
    cockpit_arms = build_cockpit_arms(arm_pivot_r, wheel_centre_r, hub_inset, mats)

    # 2. Static cockpit body
    body_parts, _flames, steering, _needle = build_cockpit_body(mats)
    cockpit_body = body_parts[0]
    cockpit_body.name = "cockpit_body"
    join_into_target(cockpit_body, body_parts[1:])

    # 3. The steering wheel on its own, so the game can turn it: its origin at the hub, its local
    # +Z along the column pointing at the driver (the glTF export makes that local +Y)
    sw_parts, sw_centre, sw_axis = steering
    steering_wheel = sw_parts[0]
    join_into_target(steering_wheel, sw_parts[1:])
    steering_wheel.name = "steering_wheel"
    steering_wheel.data.name = "steering_wheel"
    place = Matrix.Translation(sw_centre) @ Vector((0.0, 0.0, 1.0)).rotation_difference(sw_axis).to_matrix().to_4x4()
    steering_wheel.data.transform(place.inverted() @ steering_wheel.matrix_world)
    steering_wheel.matrix_world = place

    # Clean save & export BEFORE adding preview camera/lights/mirrored left wheel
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

    render_previews(cockpit_wheel, cockpit_arms, wheel_centre_r, arm_pivot_r)


if __name__ == "__main__":
    main()
