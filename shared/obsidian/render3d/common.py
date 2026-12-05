# Shared helpers for the Obsidian 3D renders (Blender / bpy). Units: 1 Blender unit = 100 design px.
import bpy, bmesh, math

PX = 0.01

def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = bpy.context.scene
    s.render.engine = 'CYCLES'
    s.cycles.device = 'CPU'
    s.cycles.use_denoising = True
    s.cycles.denoiser = 'OPENIMAGEDENOISE'
    # Keep fine detail (screws, brushed metal, edges) sharp: accurate prefilter, high-quality denoise.
    s.cycles.denoising_prefilter = 'ACCURATE'
    try: s.cycles.denoising_quality = 'HIGH'
    except Exception: pass
    s.view_settings.view_transform = 'Standard'
    s.render.film_transparent = False
    return s

def rounded_rect(x, y, w, h, r, seg=8):
    """Points (counter-clockwise) of a rounded rectangle in Blender units, from design px (y down)."""
    r = min(r, w / 2, h / 2)
    pts = []
    corners = [(x + w - r, y + r, -90), (x + w - r, y + h - r, 0), (x + r, y + h - r, 90), (x + r, y + r, 180)]
    # design y down -> blender y up: flip y
    for cx, cy, start in corners:
        for i in range(seg + 1):
            a = math.radians(start + 90 * i / seg)
            pts.append(((cx + r * math.cos(a)) * PX, -(cy + r * math.sin(a)) * PX))
    pts.reverse()
    return pts

def prism(name, pts, z0, z1, mat=None):
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bottom = [bm.verts.new((p[0], p[1], z0)) for p in pts]
    top = [bm.verts.new((p[0], p[1], z1)) for p in pts]
    bm.faces.new(bottom[::-1])
    bm.faces.new(top)
    n = len(pts)
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((bottom[i], bottom[j], top[j], top[i]))
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    if mat:
        ob.data.materials.append(mat)
    return ob

def ring(name, outer, inner, z0, z1, mat=None):
    """Prism with a hole (outer and inner point lists of equal length)."""
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    ob_ = [bm.verts.new((p[0], p[1], z0)) for p in outer]
    ot_ = [bm.verts.new((p[0], p[1], z1)) for p in outer]
    ib_ = [bm.verts.new((p[0], p[1], z0)) for p in inner]
    it_ = [bm.verts.new((p[0], p[1], z1)) for p in inner]
    n = len(outer)
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((ot_[i], ot_[j], it_[j], it_[i]))      # top
        bm.faces.new((ob_[j], ob_[i], ib_[i], ib_[j]))      # bottom
        bm.faces.new((ob_[i], ob_[j], ot_[j], ot_[i]))      # outer wall
        bm.faces.new((ib_[j], ib_[i], it_[i], it_[j]))      # inner wall
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    if mat:
        ob.data.materials.append(mat)
    return ob

def bevel(ob, width, segments=3, angle=30):
    m = ob.modifiers.new("bevel", 'BEVEL')
    m.width = width
    m.segments = segments
    m.limit_method = 'ANGLE'
    m.angle_limit = math.radians(angle)
    m.harden_normals = False
    return m

def boolean_diff(ob, cutter):
    m = ob.modifiers.new("bool", 'BOOLEAN')
    m.operation = 'DIFFERENCE'
    m.solver = 'EXACT'
    m.object = cutter
    cutter.hide_render = True
    cutter.hide_viewport = True
    return m

def material(name, color, metallic=0.0, roughness=0.5, bump=0.0, bump_scale=600.0, aniso=0.0, coat=0.0):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    p = nt.nodes["Principled BSDF"]
    p.inputs["Base Color"].default_value = (*color, 1.0)
    p.inputs["Metallic"].default_value = metallic
    p.inputs["Roughness"].default_value = roughness
    if aniso > 0:
        p.inputs["Anisotropic"].default_value = aniso
    if coat > 0:
        p.inputs["Coat Weight"].default_value = coat
        p.inputs["Coat Roughness"].default_value = 0.08
    if bump > 0:
        tex = nt.nodes.new("ShaderNodeTexNoise")
        tex.inputs["Scale"].default_value = bump_scale
        tex.inputs["Detail"].default_value = 4.0
        b = nt.nodes.new("ShaderNodeBump")
        b.inputs["Strength"].default_value = bump
        b.inputs["Distance"].default_value = 0.002
        nt.links.new(tex.outputs["Fac"], b.inputs["Height"])
        nt.links.new(b.outputs["Normal"], p.inputs["Normal"])
    return mat

def srgb(hexv):
    r, g, b = ((hexv >> 16) & 255) / 255, ((hexv >> 8) & 255) / 255, (hexv & 255) / 255
    f = lambda c: c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
    return (f(r), f(g), f(b))

def studio_lights(cx, cy, span, energy=1.0):
    """Soft key light from the top left, a fill from the right, and softboxes for the reflections."""
    def area(name, loc, size, energy, rot=(0, 0, 0)):
        d = bpy.data.lights.new(name, 'AREA')
        d.size = size
        d.energy = energy
        o = bpy.data.objects.new(name, d)
        o.location = loc
        o.rotation_euler = rot
        bpy.context.scene.collection.objects.link(o)
        c = o.constraints.new('TRACK_TO')
        tgt = bpy.data.objects.get("light_target")
        if tgt is None:
            tgt = bpy.data.objects.new("light_target", None)
            bpy.context.scene.collection.objects.link(tgt)
            tgt.location = (cx, cy, 0)
        c.target = tgt
        c.track_axis = 'TRACK_NEGATIVE_Z'
        c.up_axis = 'UP_Y'
        return o
    k = span
    area("key", (cx - 0.55 * k, cy + 0.75 * k, 1.1 * k), 0.6 * k, 12 * k * k * energy)
    area("fill", (cx + 0.9 * k, cy + 0.2 * k, 0.9 * k), 0.8 * k, 1.6 * k * k * energy)
    # A large dim gradient card above the panel: what flat chrome and gloss reflect.
    me = bpy.data.meshes.new("card")
    import bmesh as _bm
    bm = _bm.new()
    h = 3.0 * k
    vs = [bm.verts.new(v) for v in ((cx - h, cy - h, 2.0 * k), (cx + h, cy - h, 2.0 * k), (cx + h, cy + h, 2.0 * k), (cx - h, cy + h, 2.0 * k))]
    bm.faces.new(vs)
    bm.to_mesh(me); bm.free()
    card = bpy.data.objects.new("card", me)
    bpy.context.scene.collection.objects.link(card)
    card.visible_camera = False
    card.visible_shadow = False
    cm = bpy.data.materials.new("card")
    cm.use_nodes = True
    nt = cm.node_tree
    for n in list(nt.nodes):
        nt.nodes.remove(n)
    outn = nt.nodes.new("ShaderNodeOutputMaterial")
    em = nt.nodes.new("ShaderNodeEmission")
    tc = nt.nodes.new("ShaderNodeTexCoord")
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    mth = nt.nodes.new("ShaderNodeMath"); mth.operation = 'SUBTRACT'
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.25
    ramp.color_ramp.elements[0].color = (0.015, 0.015, 0.017, 1)
    ramp.color_ramp.elements[1].position = 0.85
    ramp.color_ramp.elements[1].color = (0.55, 0.56, 0.58, 1)
    nt.links.new(tc.outputs["Generated"], sep.inputs[0])
    nt.links.new(sep.outputs["Y"], mth.inputs[0])
    nt.links.new(sep.outputs["X"], mth.inputs[1])
    mt2 = nt.nodes.new("ShaderNodeMath"); mt2.operation = 'MULTIPLY_ADD'
    mt2.inputs[1].default_value = 0.5; mt2.inputs[2].default_value = 0.5
    nt.links.new(mth.outputs[0], mt2.inputs[0])
    nt.links.new(mt2.outputs[0], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], em.inputs["Color"])
    em.inputs["Strength"].default_value = 1.0
    nt.links.new(em.outputs[0], outn.inputs["Surface"])
    card.data.materials.append(cm)
    w = bpy.data.worlds.new("world")
    w.use_nodes = True
    bg = w.node_tree.nodes["Background"]
    bg.inputs["Color"].default_value = (0.01, 0.01, 0.011, 1)
    bg.inputs["Strength"].default_value = 1.0
    bpy.context.scene.world = w

def ortho_camera(cx, cy, width, height, res_scale_px):
    s = bpy.context.scene
    cam = bpy.data.cameras.new("cam")
    cam.type = 'ORTHO'
    cam.ortho_scale = max(width, height)
    o = bpy.data.objects.new("cam", cam)
    o.location = (cx, cy, 10)
    bpy.context.scene.collection.objects.link(o)
    s.camera = o
    s.render.resolution_x = int(round(width / PX * res_scale_px))
    s.render.resolution_y = int(round(height / PX * res_scale_px))
    s.render.resolution_percentage = 100
    return o


def brushed_metal(name, color, roughness=0.32, vertical=False, streak=0.8, variation=0.12):
    """Brushed aluminium: anisotropic metal with fine streaks along the brushing direction."""
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    p = nt.nodes["Principled BSDF"]
    p.inputs["Metallic"].default_value = 1.0
    p.inputs["Anisotropic"].default_value = 0.75
    tc = nt.nodes.new("ShaderNodeTexCoord")
    mp = nt.nodes.new("ShaderNodeMapping")
    # Stretch the noise hugely along the brushing direction so it becomes streaks.
    mp.inputs["Scale"].default_value = (0.6, 45.0, 1.0) if not vertical else (45.0, 0.6, 1.0)
    nt.links.new(tc.outputs["Object"], mp.inputs["Vector"])
    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 3.0
    noise.inputs["Detail"].default_value = 12.0
    noise.inputs["Roughness"].default_value = 0.7
    nt.links.new(mp.outputs["Vector"], noise.inputs["Vector"])
    # Colour: slight light/dark variation along the streaks.
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    lo = tuple(max(0.0, c * (1.0 - variation * 2)) for c in color)
    hi = tuple(min(1.0, c * (1.0 + variation * 2)) for c in color)
    ramp.color_ramp.elements[0].color = (*lo, 1)
    ramp.color_ramp.elements[1].color = (*hi, 1)
    ramp.color_ramp.elements[0].position = 0.35
    ramp.color_ramp.elements[1].position = 0.65
    nt.links.new(noise.outputs["Fac"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], p.inputs["Base Color"])
    # Roughness also varies a little with the streaks.
    rr = nt.nodes.new("ShaderNodeMapRange")
    rr.inputs["To Min"].default_value = roughness * 0.8
    rr.inputs["To Max"].default_value = roughness * 1.25
    nt.links.new(noise.outputs["Fac"], rr.inputs["Value"])
    nt.links.new(rr.outputs["Result"], p.inputs["Roughness"])
    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = streak
    bump.inputs["Distance"].default_value = 0.0008
    nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], p.inputs["Normal"])
    # Brushing direction for the anisotropic highlight.
    tg = nt.nodes.new("ShaderNodeTangent")
    tg.direction_type = 'UV_MAP' if False else 'RADIAL'
    tg.axis = 'Y' if not vertical else 'X'
    nt.links.new(tg.outputs["Tangent"], p.inputs["Tangent"])
    return mat
