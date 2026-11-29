# Renders the knob body (chrome cap with a knurled rim on a black skirt) with its shadow, on a
# transparent background, seen from straight above. The pointer is drawn by the plugin.
# Usage: python3 knob.py <out.png> <diameter_px> <scale>
import sys, math, bpy, bmesh
sys.path.insert(0, __file__.rsplit('/', 1)[0])
from common import *

out, diameter, scale = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
s = reset()
s.cycles.samples = 96
s.render.film_transparent = True
R = diameter * 0.5 * PX

def cyl(name, r1, r2, z0, z1, verts=160, mat=None):
    bpy.ops.mesh.primitive_cone_add(vertices=verts, radius1=r1, radius2=r2, depth=z1 - z0, location=(0, 0, (z0 + z1) / 2))
    o = bpy.context.object
    o.name = name
    if mat: o.data.materials.append(mat)
    bpy.ops.object.shade_smooth()
    return o

black = material("skirt", srgb(0x050506), 0.0, 0.2)
chrome = material("chrome", (0.80, 0.81, 0.83), 1.0, 0.10)
spun = material("spun", (0.78, 0.79, 0.80), 1.0, 0.22, aniso=0.85)
nt = spun.node_tree
tan = nt.nodes.new("ShaderNodeTangent"); tan.direction_type = 'RADIAL'; tan.axis = 'Z'
nt.links.new(tan.outputs["Tangent"], nt.nodes["Principled BSDF"].inputs["Tangent"])
# Fine concentric machining rings on the face.
wave = nt.nodes.new("ShaderNodeTexWave"); wave.wave_type = 'RINGS'; wave.inputs["Scale"].default_value = 60.0 / R
bmp = nt.nodes.new("ShaderNodeBump"); bmp.inputs["Strength"].default_value = 0.05; bmp.inputs["Distance"].default_value = 0.0005
nt.links.new(wave.outputs["Fac"], bmp.inputs["Height"]); nt.links.new(bmp.outputs["Normal"], nt.nodes["Principled BSDF"].inputs["Normal"])

skirt = cyl("skirt", R * 1.0, R * 0.95, 0, R * 0.40, mat=black)
bevel(skirt, R * 0.05, 4, 40)

# Knurled rim: a toothed prism.
teeth = 110
pts = []
for i in range(teeth * 2):
    a = 2 * math.pi * i / (teeth * 2)
    r = R * (0.66 if i % 2 == 0 else 0.645)
    pts.append((r * math.cos(a), r * math.sin(a)))
rim = prism("rim", pts, R * 0.40, R * 0.80, chrome)
bevel(rim, R * 0.008, 2, 30)
face = cyl("face", R * 0.56, R * 0.55, R * 0.78, R * 0.83, mat=spun)
bevel(face, R * 0.02, 3, 30)

# Shadow catcher.
bpy.ops.mesh.primitive_plane_add(size=R * 8, location=(0, 0, 0))
bpy.context.object.is_shadow_catcher = True

studio_lights(0, 0, R * 6, energy=3.0)
for n in bpy.data.materials['card'].node_tree.nodes:
    if n.type == 'EMISSION':
        n.inputs['Strength'].default_value = 1.7
ortho_camera(0, 0, R * 3.0, R * 3.0, scale)
s.render.filepath = out
s.render.image_settings.file_format = 'PNG'
s.render.image_settings.color_mode = 'RGBA'
bpy.ops.render.render(write_still=True)
