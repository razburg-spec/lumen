# Renders the moving parts as sprites with their shadows (transparent background, from above):
# the bat toggle switch (up / down) and the square push key (up / pressed).
# Usage: python3 sprites.py <out-dir> <scale>
import sys, math, bpy
sys.path.insert(0, __file__.rsplit('/', 1)[0])
from common import *

outdir, scale = sys.argv[1], float(sys.argv[2])

def render(name, size_px, build):
    s = reset()
    s.cycles.samples = 96
    s.render.film_transparent = True
    build()
    bpy.ops.mesh.primitive_plane_add(size=size_px * PX * 4, location=(0, 0, 0))
    bpy.context.object.is_shadow_catcher = True
    studio_lights(0, 0, size_px * PX * 3, energy=3.0)
    ortho_camera(0, 0, size_px * PX, size_px * PX, scale)
    s.render.filepath = f"{outdir}/{name}.png"
    s.render.image_settings.file_format = 'PNG'
    s.render.image_settings.color_mode = 'RGBA'
    bpy.ops.render.render(write_still=True)

def toggle(up):
    def build():
        chrome = material("chrome", (0.82, 0.83, 0.85), 1.0, 0.14)
        nickel = material("nickel", (0.62, 0.63, 0.65), 1.0, 0.3)
        # Hex nut
        bpy.ops.mesh.primitive_cylinder_add(vertices=6, radius=10 * PX, depth=4 * PX, location=(0, 0, 2 * PX), rotation=(0, 0, math.radians(30)))
        nut = bpy.context.object; nut.data.materials.append(nickel); bevel(nut, 0.6 * PX, 2, 30)
        # Threaded bushing
        bpy.ops.mesh.primitive_cylinder_add(vertices=64, radius=5.5 * PX, depth=4 * PX, location=(0, 0, 6 * PX))
        b = bpy.context.object; b.data.materials.append(chrome); bpy.ops.object.shade_smooth(); bevel(b, 0.5 * PX, 2, 30)
        # Lever: tapered rod with a ball, pivoting in the bushing.
        tilt = math.radians(32) * (1 if up else -1)
        L = 17 * PX
        bpy.ops.mesh.primitive_cone_add(vertices=48, radius1=2.4 * PX, radius2=1.6 * PX, depth=L, location=(0, 0, 0))
        rod = bpy.context.object; rod.data.materials.append(chrome); bpy.ops.object.shade_smooth()
        piv = (0, 0, 7 * PX)
        dx, dz = math.sin(tilt), math.cos(tilt)
        rod.location = (0, dx * L / 2 + piv[1], piv[2] + dz * L / 2)
        rod.rotation_euler = (-tilt, 0, 0)
        bpy.ops.mesh.primitive_uv_sphere_add(segments=48, ring_count=24, radius=2.6 * PX, location=(0, dx * L, piv[2] + dz * L))
        ball = bpy.context.object; ball.data.materials.append(chrome); bpy.ops.object.shade_smooth()
    render("toggle_up" if up else "toggle_down", 64, build)

def key(pressed):
    def build():
        plastic = material("key", srgb(0x1e2023), 0.0, 0.35, coat=0.3)
        h = (2.5 if pressed else 5.0) * PX
        o = prism("key", rounded_rect(-12, -11, 24, 22, 3), 0, h, plastic)
        bevel(o, 1.4 * PX, 4, 30)
        # Slightly dished top: a darker inset square.
        inset = material("inset", srgb(0x151618), 0.0, 0.5)
        i = prism("inset", rounded_rect(-7, -6.5, 14, 13, 2), h - 0.4 * PX, h + 0.05 * PX, inset)
        bevel(i, 0.4 * PX, 2, 30)
    render("key_down" if pressed else "key_up", 40, build)

toggle(True); toggle(False); key(False); key(True)
