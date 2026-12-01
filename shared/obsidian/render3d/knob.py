# Obsidian knob sprite: glossy black glass cap on a dark metal skirt, no pointer (drawn live).
# The sprite covers 1.5x the knob diameter so its soft shadow fits.
#
#   python knob.py <out.png> <diameter-px> <px-scale> <samples>
import sys, math, bpy
sys.path.insert(0, __file__.rsplit('/', 1)[0])
from common import *

out, d, scale, samples = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]), int(sys.argv[4])
s = reset(); s.cycles.samples = samples
s.render.film_transparent = True
R = d / 2

cap_m   = material("cap", srgb(0x09090B), 0.0, 0.05, coat=1.0)
skirt_m = brushed_metal("skirt", srgb(0x45484F), roughness=0.22, vertical=False, streak=0.5)
ring_m  = material("ring", srgb(0x8A8E96), 1.0, 0.16)

def cyl(name, r1, r2, z0, z1, mat, verts=160):
    bpy.ops.mesh.primitive_cone_add(vertices=verts, radius1=r1 * PX, radius2=r2 * PX, depth=(z1 - z0) * PX,
                                    location=(0, 0, (z0 + z1) / 2 * PX))
    o = bpy.context.object; o.name = name
    o.data.materials.append(mat); bpy.ops.object.shade_smooth()
    return o

# Skirt with fine knurling.
teeth = int(48 + R * 1.2); pts = []
for i in range(teeth * 2):
    t = 2 * math.pi * i / (teeth * 2); r = R * (1.0 if i % 2 == 0 else 0.982)
    pts.append((r * math.cos(t) * PX, r * math.sin(t) * PX))
o = prism("skirt", pts, 0, R * 0.30 * PX, skirt_m); bevel(o, 0.5 * PX, 2, 30)
o = cyl("ring", R * 0.95, R * 0.94, R * 0.30, R * 0.33, ring_m); bevel(o, 0.3 * PX, 2, 30)
o = cyl("cap", R * 0.92, R * 0.86, R * 0.33, R * 0.46, cap_m); bevel(o, R * 0.06 * PX, 6, 25)

# Shadow catcher under the knob.
bpy.ops.mesh.primitive_plane_add(size=d * 3 * PX, location=(0, 0, 0))
pl = bpy.context.object; pl.is_shadow_catcher = True

studio_lights(0, 0, d * PX * 3.0, energy=1.0)
ortho_camera(0, 0, d * 1.5 * PX, d * 1.5 * PX, scale)
s.render.filepath = out
s.render.image_settings.file_format = 'PNG'
s.render.image_settings.color_mode = 'RGBA'
bpy.ops.render.render(write_still=True)
