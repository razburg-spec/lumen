# Renders a Pro Partner Pack rack unit (or a collapsed rack strip) (without knobs, needles, LEDs and text) as one image:
# grey powder-coated frame, black recessed sub-panels with a raised metal lip, meter bezels,
# rack ears with slots and screws, and wells for the buttons.
# Usage: python3 panel.py <layout.json> <out.png> <scale> [samples]
import sys, json, math, bpy
sys.path.insert(0, __file__.rsplit('/', 1)[0])
from common import *

layout = json.load(open(sys.argv[1]))
out, scale = sys.argv[2], float(sys.argv[3])
samples = int(sys.argv[4]) if len(sys.argv) > 4 else 64
s = reset()
s.cycles.samples = samples

rx, ry, rw, rh = layout["rack"]
ear = layout["earWidth"]

frame_mat = brushed_metal("frame", srgb(0x8e9196), 0.34)
ear_mat = brushed_metal("ear", srgb(0x5d6065), 0.38, vertical=True)
lip_mat = material("lip", srgb(0x9a9ca0), 0.9, 0.28)
floor_mat = material("floor", srgb(0x0e0f10), 0.0, 0.55, bump=0.25, bump_scale=1400.0)
bezel_mat = material("bezel", srgb(0x0b0b0c), 0.0, 0.32)
chrome = material("chrome", (0.80, 0.81, 0.83), 1.0, 0.12)
hole_mat = material("hole", (0.0, 0.0, 0.0), 0.0, 0.9)

T = 0.06          # plate thickness
D = 0.045         # recess depth (4.5 px)

# Faceplate with pockets cut for the sections.
plate = prism("plate", rounded_rect(rx + ear, ry, rw - 2 * ear, rh, 2), -T, 0.0, frame_mat)
for name, (x, y, w, h) in layout["sections"].items():
    cut = prism("cut_" + name, rounded_rect(x, y, w, h, 9), -D, 0.05)
    boolean_diff(plate, cut)
    # Pocket floor and raised metal lip.
    prism("floor_" + name, rounded_rect(x - 1, y - 1, w + 2, h + 2, 9), -T, -D + 0.001, floor_mat)
    lip = ring("lip_" + name, rounded_rect(x - 3.5, y - 3.5, w + 7, h + 7, 12.5), rounded_rect(x, y, w, h, 9), -0.002, 0.014, lip_mat)
    bevel(lip, 0.006, 3, 30)
bevel(plate, 0.004, 2, 30)

# Rack ears with slots and screws.
def screw(cx, cy, r):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=48, ring_count=24, radius=r * PX, location=(cx * PX, -cy * PX, 0.0))
    head = bpy.context.object
    head.scale = (1, 1, 0.45)
    head.data.materials.append(chrome)
    bpy.ops.object.shade_smooth()
    for a in (0.6, 0.6 + math.pi / 2):
        bpy.ops.mesh.primitive_cube_add(size=1, location=(cx * PX, -cy * PX, r * PX * 0.45))
        c = bpy.context.object
        c.scale = (r * PX * 1.3, r * PX * 0.28, r * PX * 0.5)
        c.rotation_euler = (0, 0, a)
        boolean_diff(head, c)

for side in (0, 1):
    ex = rx if side == 0 else rx + rw - ear
    e = prism("ear%d" % side, rounded_rect(ex, ry, ear, rh, 3), -T, -0.004, ear_mat)
    for t in ((0.12, 0.88) if rh > 300 else (0.5,)):
        cy = ry + rh * t
        cx = ex + ear / 2
        slot = prism("slot", rounded_rect(cx - 7, cy - 12, 14, 24, 7), -T * 2, 0.05)
        boolean_diff(e, slot)
        prism("slotfloor", rounded_rect(cx - 8, cy - 13, 16, 26, 8), -T * 1.6, -T * 1.5, hole_mat)
        screw(cx, cy - 2, 7.5)
    bevel(e, 0.004, 2, 30)

parts = layout["parts"]

# Meter bezels: black frame with a chrome inner ring around the face (the plugin draws the face).
for name in [n for n in ("grMeter", "glueMeter") if n in parts]:
    x, y, w, h = parts[name]
    b = ring(name + "_bezel", rounded_rect(x - 2, y - 2, w + 4, h + 4, 8), rounded_rect(x + 6.5, y + 6.5, w - 13, h - 13, 3), -D, 0.006, bezel_mat)
    bevel(b, 0.008, 3, 30)
    c = ring(name + "_ring", rounded_rect(x + 3, y + 3, w - 6, h - 6, 5), rounded_rect(x + 6.5, y + 6.5, w - 13, h - 13, 3), -D, 0.010, chrome)
    bevel(c, 0.006, 3, 30)

# Loudness screen: a black glass window in a beveled bezel with a thin chrome edge.
for x, y, w, h in [parts["screen"]] if "screen" in parts else []:
  b = ring("screen_bezel", rounded_rect(x - 6, y - 6, w + 12, h + 12, 7), rounded_rect(x, y, w, h, 3), -D, 0.006, bezel_mat)
  bevel(b, 0.008, 3, 30)
  c = ring("screen_ring", rounded_rect(x - 2.5, y - 2.5, w + 5, h + 5, 5), rounded_rect(x, y, w, h, 3), -D, 0.009, chrome)
  bevel(c, 0.005, 3, 30)

# LED ladder windows (the plugin draws the LEDs in a 14 px well; the bottom 16 px is the caption).
for name in [n for n in ("inMeter", "outMeter") if n in parts]:
    x, y, w, h = parts[name]
    wx, wy, ww, wh = x + w / 2 - 7, y, 14, h - 16
    b = ring(name + "_bezel", rounded_rect(wx - 4, wy - 4, ww + 8, wh + 8, 5), rounded_rect(wx, wy, ww, wh, 3), -D, -D + 0.012, bezel_mat)
    bevel(b, 0.004, 2, 30)

# Wells around the push buttons (key: 24x22, 18 px from the top of the button).
buttons = dict(layout.get("buttons", {}))
for name in ("autoRelease", "syncRelease", "autoGain", "extKey"):   # Gravity lists its buttons with the parts
    if name in parts:
        buttons[name] = parts[name]
for name, (x, y, w, h) in buttons.items():
    kx, ky = x + w / 2 - 12, y + 18
    b = ring(name + "_well", rounded_rect(kx - 4, ky - 4, 32, 30 + 4, 5), rounded_rect(kx - 1, ky - 1, 26, 28, 4), -D, -D + 0.008, bezel_mat)
    bevel(b, 0.003, 2, 30)

cx, cy = (rx + rw / 2) * PX, -(ry + rh / 2) * PX
studio_lights(cx, cy, 6.0)
ortho_camera(cx, cy, rw * PX, rh * PX, scale)
s.render.filepath = out
s.render.image_settings.file_format = 'PNG'
s.render.image_settings.color_mode = 'RGB'
bpy.ops.render.render(write_still=True)
