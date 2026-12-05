# Obsidian faceplate: the black glass rack unit of the Surgical Partner Pack, built from a plug-in's
# layout JSON (VelumView::layoutJson, written by the screenshot tool with VELUM_LAYOUT_JSON=...).
#
#   python faceplate.py <layout.json> <out.png> <px-scale> <samples>
#
# Renders only what never moves: the glass body, recessed pockets, the screen bezel, knob wells,
# brushed-metal rack ears with screws and U-handles. Text, knobs, values and the screen are live.
import sys, math, json, bpy
sys.path.insert(0, __file__.rsplit('/', 1)[0])
from common import *

lay, out, scale, samples = sys.argv[1], sys.argv[2], float(sys.argv[3]), int(sys.argv[4])
L = json.load(open(lay))
s = reset(); s.cycles.samples = samples

ux, uy, uw, uh = L["unit"]
E = L["earWidth"]
# Work in coordinates relative to the unit's top-left corner.
def rel(r): return (r[0] - ux, r[1] - uy, r[2], r[3])

body_m   = material("body", srgb(0x0B0C10), 0.0, 0.30, bump=0.04, bump_scale=1800, coat=0.55)
pocket_m = material("pocket", srgb(0x040406), 0.0, 0.42, bump=0.03, bump_scale=2400)
glass_m  = material("glass", srgb(0x020203), 0.0, 0.04, coat=1.0)
lip_m    = material("lip", srgb(0x2C2E35), 1.0, 0.20)
ear_m    = brushed_metal("ear", srgb(0x2A2C31), roughness=0.34, vertical=True)
handle_m = brushed_metal("handle", srgb(0xB8BCC4), roughness=0.18, vertical=True, streak=0.4)
screw_m  = material("screw", srgb(0xC4C7CE), 1.0, 0.22)
slot_m   = material("slot", srgb(0x050506), 0.0, 0.6)
dark_m   = material("darkmetal", srgb(0x15161A), 1.0, 0.35)

def cyl(name, cx, cy, r1, r2, z0, z1, mat, verts=96):
    bpy.ops.mesh.primitive_cone_add(vertices=verts, radius1=r1 * PX, radius2=r2 * PX, depth=(z1 - z0) * PX,
                                    location=(cx * PX, -cy * PX, (z0 + z1) / 2 * PX))
    o = bpy.context.object; o.name = name
    o.data.materials.append(mat); bpy.ops.object.shade_smooth()
    return o

def box(name, x, y, w, h, z0, z1, mat):
    bpy.ops.mesh.primitive_cube_add(size=1)
    o = bpy.context.object; o.name = name
    o.scale = (w * PX, h * PX, (z1 - z0) * PX)
    o.location = ((x + w / 2) * PX, -(y + h / 2) * PX, (z0 + z1) / 2 * PX)
    o.data.materials.append(mat)
    return o

# --- Glass faceplate between the ears ------------------------------------------------------
T = 30
plate = prism("plate", rounded_rect(E - 4, 0, uw - 2 * E + 8, uh, 4), -T * PX, 0, body_m)
bevel(plate, 3 * PX, 4, 40)

def pocket(name, r, radius, depth, floor, lip=True):
    x, y, w, h = rel(r)
    cut = prism("cut_" + name, rounded_rect(x, y, w, h, radius), -depth * PX, 0.5)
    boolean_diff(plate, cut)
    prism("floor_" + name, rounded_rect(x - 1, y - 1, w + 2, h + 2, radius), -(depth + 3) * PX, -depth * PX + 0.0004, floor)
    if lip:
        o = ring("lip_" + name, rounded_rect(x - 2.5, y - 2.5, w + 5, h + 5, radius + 2.5), rounded_rect(x, y, w, h, radius), -depth * PX, 0.8 * PX, lip_m)
        bevel(o, 0.6 * PX, 3, 30)

P = L["pockets"]
pocket("screen", P["screen"], 12, 9, glass_m)
for k in ("bands", "side", "main"):
    pocket(k, P[k], 12, 4, pocket_m)
# Shallow tracks under the mode selector, Learn and phase selector.
for k in ("modeSelect", "learn"):
    x, y, w, h = rel(L["parts"][k])
    cut = prism("cut_" + k, rounded_rect(x - 3, y - 3, w + 6, h + 6, 7), -3 * PX, 0.5)
    boolean_diff(plate, cut)
    prism("floor_" + k, rounded_rect(x - 4, y - 4, w + 8, h + 8, 7), -6 * PX, -3 * PX + 0.0004, pocket_m)

# Knob wells for the fixed knobs (the knobs themselves are sprites with their own shadow).
for name, r in L["wells"].items():
    x, y, w, h = rel(r)
    cx, cy, R = x + w / 2, y + h / 2, w / 2
    z = -4 + 0.05   # on the pocket floor
    circle = lambda rad: [((cx + rad * math.cos(t)) * PX, (-cy + rad * math.sin(t)) * PX) for t in [i * 2 * math.pi / 160 for i in range(160)]]
    prism("well_" + name, circle(R + 9), (z - 0.5) * PX, (z + 0.3) * PX, dark_m)
    ring("wellring_" + name, circle(R + 10.5), circle(R + 9), z * PX, (z + 1.4) * PX, lip_m)

# --- Rack ears: brushed metal, slotted holes with screws, U-handles ------------------------
def ear(x0):
    o = prism("ear", rounded_rect(x0, 0, E, uh, 6), -(T + 6) * PX, 2 * PX, ear_m)
    bevel(o, 2.5 * PX, 4, 40)
    cx = x0 + E / 2
    for fy in (0.075, 0.925):
        cy = uh * fy
        # oval slot
        slot = prism("slot", rounded_rect(cx - 15, cy - 8, 30, 16, 8), 1.0 * PX, 3 * PX)
        boolean_diff(o, slot)
        prism("slotfloor", rounded_rect(cx - 15, cy - 8, 30, 16, 8), -2 * PX, 1.1 * PX, slot_m)
        # pan-head screw with a washer and a cross
        cyl("washer", cx, cy, 12, 12, 1.0, 2.2, screw_m)
        hd = cyl("screw", cx, cy, 10, 8.4, 2.2, 5.2, screw_m)
        bevel(hd, 1.2 * PX, 4, 30)
        a = 0.35 if x0 < uw / 2 else -0.6
        for k in range(2):
            b = box("cross", cx - 7, cy - 1.1, 14, 2.2, 4.2, 6.0, slot_m)
            b.rotation_euler = (0, 0, a + k * math.pi / 2)
            b.location = (cx * PX, -cy * PX, 5.1 * PX)
            boolean_diff(hd, b)
    # U-handle: two posts and a bar, standing off the ear.
    hx, top, bot = cx, uh * 0.22, uh * 0.78
    rr = 7.5
    for py in (top, bot):
        base = cyl("hbase", hx, py, 12, 12, 2, 5, dark_m); bevel(base, 1.5 * PX, 3, 30)
    cu = bpy.data.curves.new("handle", 'CURVE'); cu.dimensions = '3D'
    cu.bevel_depth = rr * PX; cu.bevel_resolution = 8
    sp = cu.splines.new('BEZIER'); sp.bezier_points.add(3)
    zz = 34
    pts = [(hx, top, 4), (hx, top + 6, zz), (hx, bot - 6, zz), (hx, bot, 4)]
    for i, (px, py, pz) in enumerate(pts):
        bp = sp.bezier_points[i]
        bp.co = (px * PX, -py * PX, pz * PX)
        bp.handle_left_type = bp.handle_right_type = 'AUTO'
    sp.bezier_points[1].handle_left_type = sp.bezier_points[1].handle_right_type = 'AUTO'
    ho = bpy.data.objects.new("handle", cu); s.collection.objects.link(ho); cu.materials.append(handle_m)

ear(0)
ear(uw - E)

# A dark back plane so the gaps read as shadow.
prism("back", rounded_rect(-20, -20, uw + 40, uh + 40, 0), -(T + 40) * PX, -(T + 39) * PX, material("bg", srgb(0x060709), 0.0, 0.9))

studio_lights(uw / 2 * PX, -uh / 2 * PX, 8.0, energy=0.8)
# Black glass should stay black: dim the reflection card.
bpy.data.materials["card"].node_tree.nodes["Emission"].inputs["Strength"].default_value = 0.30
s.world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.012, 0.012, 0.014, 1)
ortho_camera(uw / 2 * PX, -uh / 2 * PX, uw * PX, uh * PX, scale)
s.render.filepath = out
s.render.image_settings.file_format = 'JPEG'
s.render.image_settings.quality = 97
bpy.ops.render.render(write_still=True)
