"""Builds a detailed knight (full plate armour, blue surcoat, sword in scabbard) in Blender 5.x.

Run:  blender -b --factory-startup --python Tools/build_knight.py -- draft|final
Output: SourceAssets/ritter-3d/ritter.blend, ritter.glb, ritter.fbx, renders/*.jpg
"""
import bpy, bmesh, math, os, sys, time
from math import sin, cos, radians, sqrt, exp, copysign, atan2, pi
from mathutils import Vector, Matrix

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "SourceAssets", "ritter-3d")
RENDERS = os.path.join(OUT, "renders")
os.makedirs(RENDERS, exist_ok=True)
MODE = sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv else "final"
T0 = time.time()

bpy.ops.wm.read_factory_settings(use_empty=True)
SC = bpy.context.scene
COL = bpy.data.collections.new("Ritter")
SC.collection.children.link(COL)
STU = bpy.data.collections.new("Studio")
SC.collection.children.link(STU)

# ----------------------------------------------------------------------------- helpers
def gauss(x, s):
    return exp(-0.5 * (x / s) ** 2)

def angdiff(a, b):
    return (a - b + pi) % (2 * pi) - pi

def clamp(x, a=0.0, b=1.0):
    return max(a, min(b, x))

def smoothstep(a, b, x):
    t = clamp((x - a) / (b - a))
    return t * t * (3 - 2 * t)

def interp(x, st):
    xs = [s[0] for s in st]
    if x <= xs[0]:
        return st[0][1:]
    if x >= xs[-1]:
        return st[-1][1:]
    for i in range(len(xs) - 1):
        if xs[i] <= x <= xs[i + 1]:
            f = (x - xs[i]) / (xs[i + 1] - xs[i])
            return tuple(st[i][k] * (1 - f) + st[i + 1][k] * f for k in range(1, len(st[i])))

def epoint(cx, cy, z, rx, ry, t, e=2.0, extra=0.0):
    ct, st = cos(t), sin(t)
    ex = 2.0 / e
    x = rx * copysign(abs(ct) ** ex, ct)
    y = ry * copysign(abs(st) ** ex, st)
    if extra:
        x += ct * extra
        y += st * extra
    return Vector((cx + x, cy + y, z))

def make_mesh(name, verts, faces, mat=None, coll=None, smooth=True):
    me = bpy.data.meshes.new(name)
    me.from_pydata([tuple(v) for v in verts], [], faces)
    me.update()
    ob = bpy.data.objects.new(name, me)
    (coll or COL).objects.link(ob)
    if mat:
        ob.data.materials.append(mat)
    if smooth:
        for p in me.polygons:
            p.use_smooth = True
    return ob

def loft(name, rings, closed_ring=True, closed_path=False, cap_start=False, cap_end=False, mat=None, coll=None):
    nr, n = len(rings), len(rings[0])
    verts = [Vector(p) for r in rings for p in r]
    faces = []
    for i in range(nr if closed_path else nr - 1):
        i2 = (i + 1) % nr
        for j in range(n if closed_ring else n - 1):
            j2 = (j + 1) % n
            faces.append((i * n + j, i * n + j2, i2 * n + j2, i2 * n + j))
    if cap_start:
        c = sum((Vector(p) for p in rings[0]), Vector()) / n
        ci = len(verts); verts.append(c)
        for j in range(n):
            faces.append((ci, (j + 1) % n, j))
    if cap_end:
        c = sum((Vector(p) for p in rings[-1]), Vector()) / n
        ci = len(verts); verts.append(c)
        base = (nr - 1) * n
        for j in range(n):
            faces.append((ci, base + j, base + (j + 1) % n))
    return make_mesh(name, verts, faces, mat=mat, coll=coll)

def recalc(ob):
    bm = bmesh.new(); bm.from_mesh(ob.data)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(ob.data); bm.free(); ob.data.update()

def finish(ob, solid=0.0, offset=-1.0, bevel=0.0, subsurf=0, sharp=55, weld=False, smooth=True):
    if solid > 0:
        m = ob.modifiers.new("Solidify", "SOLIDIFY"); m.thickness = solid; m.offset = offset; m.use_even_offset = True
    if bevel > 0:
        b = ob.modifiers.new("Bevel", "BEVEL"); b.width = bevel; b.segments = 2; b.limit_method = "ANGLE"; b.angle_limit = radians(35)
    if subsurf > 0:
        s = ob.modifiers.new("Subsurf", "SUBSURF"); s.levels = subsurf; s.render_levels = subsurf
    if ob.modifiers:
        bpy.context.view_layer.objects.active = ob
        for m in list(ob.modifiers):
            try:
                bpy.ops.object.modifier_apply(modifier=m.name)
            except Exception as e:
                print("modapply fail", ob.name, m.name, e)
    me = ob.data
    if weld:
        bm = bmesh.new(); bm.from_mesh(me)
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.0006)
        bm.to_mesh(me); bm.free()
    if smooth:
        for p in me.polygons:
            p.use_smooth = True
        try:
            me.set_sharp_from_angle(angle=radians(sharp))
        except Exception:
            pass
    me.update()
    return ob

def join_objects(objs, name):
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.object.join()
    o = bpy.context.view_layer.objects.active
    o.name = name
    return o

def frame_axes(d, ref=Vector((1, 0, 0))):
    d = Vector(d).normalized()
    u = ref - d * ref.dot(d)
    if u.length < 1e-4:
        u = Vector((0, 1, 0)) - d * d.y
    u.normalize()
    v = d.cross(u); v.normalize()
    return u, v

def lathe(name, profile, axis="Z", center=(0, 0, 0), segs=32, mat=None, a0=0.0, a1=2 * pi, closed_ring=True, sharp=60):
    """profile: [(r,h),...] along axis; r=0 allowed at ends."""
    C = Vector(center)
    if axis == "Z":
        f = lambda r, h, t: C + Vector((r * cos(t), r * sin(t), h))
    elif axis == "X":
        f = lambda r, h, t: C + Vector((h, r * cos(t), r * sin(t)))
    else:
        f = lambda r, h, t: C + Vector((r * cos(t), h, r * sin(t)))
    rings = []
    for (r, h) in profile:
        if closed_ring:
            ts = [a0 + (a1 - a0) * j / segs for j in range(segs)]
        else:
            ts = [a0 + (a1 - a0) * j / (segs - 1) for j in range(segs)]
        rings.append([f(r, h, t) for t in ts])
    ob = loft(name, rings, closed_ring=closed_ring, mat=mat)
    recalc(ob)
    finish(ob, weld=True, sharp=sharp)
    return ob

def polyline_tube(name, pts, radii, n=10, mat=None, ref=Vector((0, 0, 1)), caps=True, sharp=70):
    pts = [Vector(p) for p in pts]
    rings = []
    for i, p in enumerate(pts):
        t = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
        r = radii[i] if isinstance(radii, (list, tuple)) else radii
        ru, rv = (r, r) if not isinstance(r, (list, tuple)) else r
        u = ref - t * ref.dot(t)
        if u.length < 1e-4:
            u, v = frame_axes(t)
        else:
            u.normalize(); v = t.cross(u); v.normalize()
        rings.append([p + u * (ru * cos(2 * pi * j / n)) + v * (rv * sin(2 * pi * j / n)) for j in range(n)])
    ob = loft(name, rings, closed_ring=True, cap_start=caps, cap_end=caps, mat=mat)
    recalc(ob)
    finish(ob, sharp=sharp)
    return ob

# ----------------------------------------------------------------------------- materials
def new_mat(name):
    m = bpy.data.materials.new(name); m.use_nodes = True
    nt = m.node_tree; nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial"); out.location = (500, 0)
    b = nt.nodes.new("ShaderNodeBsdfPrincipled"); b.location = (200, 0)
    nt.links.new(b.outputs["BSDF"], out.inputs["Surface"])
    return m, nt, b

def node(nt, kind, x=0, y=0, **kw):
    n = nt.nodes.new(kind); n.location = (x, y)
    for k, v in kw.items():
        if k in n.inputs and v is not None:
            try:
                n.inputs[k].default_value = v
            except Exception:
                pass
        else:
            try:
                setattr(n, k, v)
            except Exception:
                pass
    return n

def ramp(nt, src, stops, x=0, y=0):
    r = nt.nodes.new("ShaderNodeValToRGB"); r.location = (x, y)
    el = r.color_ramp.elements
    el[0].position = stops[0][0]; el[0].color = stops[0][1]
    el[1].position = stops[1][0]; el[1].color = stops[1][1]
    nt.links.new(src, r.inputs["Fac"])
    return r

def steel_mat(name, c0=(0.23, 0.25, 0.28, 1), c1=(0.42, 0.44, 0.48, 1), r0=0.27, r1=0.46, bump=0.07, aniso=0.18):
    m, nt, b = new_mat(name)
    b.inputs["Base Color"].default_value = c1
    b.inputs["Metallic"].default_value = 1.0
    b.inputs["Roughness"].default_value = (r0 + r1) / 2
    try: b.inputs["Anisotropic"].default_value = aniso
    except Exception: pass
    tc = node(nt, "ShaderNodeTexCoord", -1100, 0)
    n1 = node(nt, "ShaderNodeTexNoise", -800, 200, Scale=5.5, Detail=7.0, Roughness=0.6)
    nt.links.new(tc.outputs["Object"], n1.inputs["Vector"])
    cr = ramp(nt, n1.outputs["Fac"], [(0.34, c0), (0.70, c1)], -550, 200)
    # edge wear via pointiness
    geo = node(nt, "ShaderNodeNewGeometry", -1100, 450)
    er = ramp(nt, geo.outputs["Pointiness"], [(0.47, (0, 0, 0, 1)), (0.56, (1, 1, 1, 1))], -800, 450)
    mixc = node(nt, "ShaderNodeMixRGB", -300, 250)
    mixc.inputs["Color2"].default_value = (0.78, 0.80, 0.83, 1)
    nt.links.new(cr.outputs["Color"], mixc.inputs["Color1"])
    nt.links.new(er.outputs["Color"], mixc.inputs["Fac"])
    nt.links.new(mixc.outputs["Color"], b.inputs["Base Color"])
    # roughness: noise + stretched scratches
    rr = ramp(nt, n1.outputs["Fac"], [(0.30, (r0, r0, r0, 1)), (0.72, (r1, r1, r1, 1))], -550, -50)
    mp = node(nt, "ShaderNodeMapping", -1000, -350)
    mp.inputs["Scale"].default_value = (1.0, 28.0, 1.0)
    mp.inputs["Rotation"].default_value = (0.6, 0.0, 0.5)
    nt.links.new(tc.outputs["Object"], mp.inputs["Vector"])
    n2 = node(nt, "ShaderNodeTexNoise", -800, -350, Scale=2.0, Detail=4.0, Roughness=0.65)
    nt.links.new(mp.outputs["Vector"], n2.inputs["Vector"])
    sr = ramp(nt, n2.outputs["Fac"], [(0.60, (0, 0, 0, 1)), (0.66, (1, 1, 1, 1))], -550, -350)
    rmix = node(nt, "ShaderNodeMixRGB", -200, -80)
    nt.links.new(rr.outputs["Color"], rmix.inputs["Color1"])
    rmix.inputs["Color2"].default_value = (min(r1 + 0.12, 0.6),) * 3 + (1,)
    nt.links.new(sr.outputs["Color"], rmix.inputs["Fac"])
    nt.links.new(rmix.outputs["Color"], b.inputs["Roughness"])
    # bump: fine noise + scratches
    n3 = node(nt, "ShaderNodeTexNoise", -800, -650, Scale=160.0, Detail=3.0, Roughness=0.6)
    nt.links.new(tc.outputs["Object"], n3.inputs["Vector"])
    add = node(nt, "ShaderNodeMath", -500, -650, operation="ADD")
    mul = node(nt, "ShaderNodeMath", -650, -800, operation="MULTIPLY"); mul.inputs[1].default_value = 0.7
    nt.links.new(n3.outputs["Fac"], mul.inputs[0])
    nt.links.new(mul.outputs[0], add.inputs[0])
    nt.links.new(n2.outputs["Fac"], add.inputs[1])
    bp = node(nt, "ShaderNodeBump", -200, -450, Strength=bump, Distance=0.0015)
    nt.links.new(add.outputs[0], bp.inputs["Height"])
    nt.links.new(bp.outputs["Normal"], b.inputs["Normal"])
    return m

def simple_mat(name, color, rough=0.5, metal=0.0, sheen=0.0, sheen_tint=(1, 1, 1, 1), sss=0.0, coat=0.0, bump_scale=0, bump_str=0.0, bump_dist=0.001, cvar=None, noise_scale=8.0):
    m, nt, b = new_mat(name)
    b.inputs["Base Color"].default_value = (*color, 1)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    if sheen:
        try:
            b.inputs["Sheen Weight"].default_value = sheen
            b.inputs["Sheen Roughness"].default_value = 0.4
            b.inputs["Sheen Tint"].default_value = sheen_tint
        except Exception: pass
    if sss:
        try:
            b.inputs["Subsurface Weight"].default_value = sss
            b.inputs["Subsurface Radius"].default_value = (0.012, 0.005, 0.003)
            b.inputs["Subsurface Scale"].default_value = 0.015
        except Exception: pass
    if coat:
        try:
            b.inputs["Coat Weight"].default_value = coat
            b.inputs["Coat Roughness"].default_value = 0.04
        except Exception: pass
    if cvar or bump_scale:
        tc = node(nt, "ShaderNodeTexCoord", -900, 0)
        if cvar:
            n = node(nt, "ShaderNodeTexNoise", -650, 200, Scale=noise_scale, Detail=6.0, Roughness=0.6)
            nt.links.new(tc.outputs["Object"], n.inputs["Vector"])
            cr = ramp(nt, n.outputs["Fac"], [(0.35, (*color, 1)), (0.68, (*cvar, 1))], -400, 200)
            nt.links.new(cr.outputs["Color"], b.inputs["Base Color"])
        if bump_scale:
            n2 = node(nt, "ShaderNodeTexNoise", -650, -250, Scale=bump_scale, Detail=5.0, Roughness=0.6)
            nt.links.new(tc.outputs["Object"], n2.inputs["Vector"])
            bp = node(nt, "ShaderNodeBump", -300, -250, Strength=bump_str, Distance=bump_dist)
            nt.links.new(n2.outputs["Fac"], bp.inputs["Height"])
            nt.links.new(bp.outputs["Normal"], b.inputs["Normal"])
    return m

M_STEEL = steel_mat("M_Stahl_Poliert")
M_STEEL_DARK = steel_mat("M_Stahl_Dunkel", c0=(0.15, 0.16, 0.18, 1), c1=(0.25, 0.26, 0.28, 1), r0=0.28, r1=0.44, bump=0.06)
M_GOLD = steel_mat("M_Gold_Borte", c0=(0.50, 0.30, 0.05, 1), c1=(0.92, 0.64, 0.18, 1), r0=0.26, r1=0.40, bump=0.8, aniso=0.1)
_nt = M_GOLD.node_tree
_wave = node(_nt, "ShaderNodeTexWave", -800, -900, Scale=75.0, Distortion=2.5, Detail=2.0)
_bn = next(n for n in _nt.nodes if n.type == "BUMP")
_hl = _bn.inputs["Height"].links[0].from_socket
_nt.links.remove(_bn.inputs["Height"].links[0])
_m1 = node(_nt, "ShaderNodeMath", -500, -950, operation="MULTIPLY"); _m1.inputs[1].default_value = 0.8
_nt.links.new(_wave.outputs["Fac"], _m1.inputs[0])
_m2 = node(_nt, "ShaderNodeMath", -350, -900, operation="ADD")
_nt.links.new(_hl, _m2.inputs[0]); _nt.links.new(_m1.outputs[0], _m2.inputs[1])
_nt.links.new(_m2.outputs[0], _bn.inputs["Height"])
M_NAVY = simple_mat("M_Wappenrock_Blau", (0.004, 0.010, 0.042), rough=0.9, sheen=0.3, sheen_tint=(0.18, 0.26, 0.65, 1), bump_scale=300, bump_str=0.3, bump_dist=0.001, cvar=(0.008, 0.018, 0.064), noise_scale=9)
M_LEATHER = simple_mat("M_Leder_Dunkel", (0.035, 0.014, 0.006), rough=0.5, bump_scale=70, bump_str=0.25, bump_dist=0.0012, cvar=(0.055, 0.024, 0.010))
M_LEATHER_BROWN = simple_mat("M_Leder_Braun", (0.105, 0.038, 0.015), rough=0.46, bump_scale=70, bump_str=0.25, bump_dist=0.0012, cvar=(0.15, 0.058, 0.024))
M_GLOVE = simple_mat("M_Handschuh_Innen", (0.022, 0.016, 0.012), rough=0.6, bump_scale=120, bump_str=0.2, bump_dist=0.001)
M_SKIN = simple_mat("M_Haut", (0.36, 0.21, 0.155), rough=0.52, sss=0.08, bump_scale=120, bump_str=0.08, bump_dist=0.0006)
M_EYE = simple_mat("M_Auge", (0.45, 0.42, 0.39), rough=0.08, coat=0.6)
M_IRIS = simple_mat("M_Iris", (0.11, 0.055, 0.022), rough=0.15, coat=0.5)
M_PUPIL = simple_mat("M_Pupille", (0.004, 0.004, 0.004), rough=0.1, coat=0.5)
M_BROW = simple_mat("M_Braue", (0.03, 0.02, 0.013), rough=0.7)
M_HOLE = simple_mat("M_Visierloch", (0.004, 0.004, 0.005), rough=0.85)
M_SOLE = simple_mat("M_Sohle", (0.03, 0.022, 0.016), rough=0.7, bump_scale=90, bump_str=0.2, bump_dist=0.001)
M_BACKDROP = simple_mat("M_Studio_Hintergrund", (0.40, 0.40, 0.41), rough=0.9)

# chainmail
M_MAIL = steel_mat("M_Kettenhemd", c0=(0.13, 0.13, 0.14, 1), c1=(0.24, 0.24, 0.26, 1), r0=0.3, r1=0.5, bump=0.0)
_nt = M_MAIL.node_tree; _b = next(n for n in _nt.nodes if n.type == "BSDF_PRINCIPLED")
_v = node(_nt, "ShaderNodeTexVoronoi", -800, -700, Scale=220.0)
_tc = node(_nt, "ShaderNodeTexCoord", -1000, -700)
_nt.links.new(_tc.outputs["Object"], _v.inputs["Vector"])
_cr = ramp(_nt, _v.outputs["Distance"], [(0.15, (1, 1, 1, 1)), (0.55, (0, 0, 0, 1))], -550, -700)
_bp = node(_nt, "ShaderNodeBump", -250, -500, Strength=0.9, Distance=0.003)
_nt.links.new(_cr.outputs["Color"], _bp.inputs["Height"])
_nt.links.new(_bp.outputs["Normal"], _b.inputs["Normal"])

# ----------------------------------------------------------------------------- global lists
RIVETS = []   # (pos, normal, radius)

def rivet(p, n, r=0.0052):
    RIVETS.append((Vector(p), Vector(n).normalized(), r))

# ============================================================================= HELMET
def build_helmet():
    SKULL = [(1.575, 0.092, 0.108, 0.004), (1.61, 0.100, 0.118, 0.006), (1.65, 0.105, 0.125, 0.008),
             (1.70, 0.107, 0.128, 0.008), (1.75, 0.103, 0.122, 0.008), (1.79, 0.090, 0.106, 0.010),
             (1.82, 0.066, 0.080, 0.010), (1.835, 0.040, 0.050, 0.010), (1.845, 0.006, 0.008, 0.010)]
    rings = []
    n = 48
    for (z, rx, ry, cy) in SKULL:
        rings.append([epoint(0, cy, z, rx, ry, 2 * pi * j / n, 2.0) for j in range(n)])
    ob = loft("GEO-Helm_Glatte", rings, closed_ring=True, cap_start=True, cap_end=True, mat=M_STEEL)
    recalc(ob); finish(ob, sharp=70)
    # comb
    rings = []
    for i in range(15):
        u = i / 14
        a = radians(52 + (152 - 52) * u)
        P = Vector((0, 0.010 - 0.130 * cos(a), 1.700 + 0.143 * sin(a)))
        nrm = Vector((0, -cos(a), sin(a)))
        ch = 0.017 * (sin(pi * u) ** 0.6) + 0.002
        hw = 0.0085
        rings.append([P + Vector((hw, 0, 0)) - nrm * 0.004, P + nrm * ch * 0.5, P - Vector((hw, 0, 0)) - nrm * 0.004, P + nrm * (ch + 0.006)])
    ob = loft("GEO-Helm_Kamm", rings, closed_ring=True, cap_start=True, cap_end=True, mat=M_STEEL)
    recalc(ob); finish(ob, subsurf=1, sharp=70)

    # visor brow (upper)
    BROW = [(1.734, 0.112, 0.133, 0.006, 0.020, 0.010), (1.752, 0.113, 0.136, 0.006, 0.030, 0.014),
            (1.775, 0.105, 0.128, 0.008, 0.022, 0.012), (1.798, 0.090, 0.110, 0.008, 0.008, 0.006),
            (1.812, 0.068, 0.086, 0.010, 0.0, 0.0)]
    rings = []
    n = 44
    a0, a1 = radians(270 - 80), radians(270 + 80)
    for i in range(11):
        z = 1.734 + (1.812 - 1.734) * i / 10
        rx, ry, cy, push, ridge = interp(z, BROW)
        ring = []
        for j in range(n):
            t = a0 + (a1 - a0) * j / (n - 1)
            d = angdiff(t, radians(270))
            extra = push * gauss(d, 0.50) + ridge * gauss(d, 0.085)
            ring.append(epoint(0, cy, z, rx, ry, t, 2.1, extra))
        rings.append(ring)
    ob = loft("GEO-Helm_Visier_Oben", rings, closed_ring=False, mat=M_STEEL)
    finish(ob, solid=0.005, subsurf=1, sharp=70)

    # lower visor / bevor (snout)
    LOW = [(1.572, 0.098, 0.118, 0.004, 0.008, 0.004), (1.60, 0.104, 0.126, 0.005, 0.020, 0.008),
           (1.63, 0.108, 0.131, 0.006, 0.030, 0.012), (1.66, 0.110, 0.134, 0.006, 0.036, 0.014),
           (1.685, 0.111, 0.134, 0.006, 0.032, 0.012), (1.702, 0.112, 0.133, 0.006, 0.024, 0.008)]

    def low_pt(t, z, off=0.0):
        rx, ry, cy, push, ridge = interp(z, LOW)
        d = angdiff(t, radians(270))
        extra = push * gauss(d, 0.50) + ridge * gauss(d, 0.085) + off
        return epoint(0, cy, z, rx, ry, t, 2.1, extra)

    rings = []
    a0, a1 = radians(270 - 82), radians(270 + 82)
    for i in range(12):
        z = 1.572 + (1.702 - 1.572) * i / 11
        rings.append([low_pt(a0 + (a1 - a0) * j / (n - 1), z) for j in range(n)])
    ob = loft("GEO-Helm_Visier_Unten", rings, closed_ring=False, mat=M_STEEL)
    finish(ob, solid=0.005, subsurf=1, sharp=70)

    # breath holes as dark discs
    bm = bmesh.new()
    hole_pos = []
    for sg in (-1, 1):
        for (dd, zs) in [(0.30, [1.600, 1.624, 1.648, 1.672]), (0.42, [1.600, 1.624, 1.648, 1.672]), (0.54, [1.610, 1.634, 1.658]), (0.66, [1.620, 1.644])]:
            for z in zs:
                t = radians(270) + sg * dd
                p = low_pt(t, z, 0.0002)
                nrm = Vector((cos(t), sin(t), 0.15)).normalized()
                hole_pos.append((p, nrm))
    ob = make_mesh("GEO-Helm_Atemloecher", [], [], mat=M_HOLE)
    bm = bmesh.new()
    for (p, nrm) in hole_pos:
        q = Vector((0, 0, 1)).rotation_difference(nrm).to_matrix().to_4x4()
        M = Matrix.Translation(p + nrm * 0.0008) @ q @ Matrix.Diagonal((0.0042, 0.0042, 0.0022, 1))
        bmesh.ops.create_uvsphere(bm, u_segments=10, v_segments=6, radius=1.0, matrix=M)
    bm.to_mesh(ob.data); bm.free(); ob.data.update()
    for p in ob.data.polygons: p.use_smooth = True

    # temple bolts
    for s in (-1, 1):
        lathe("GEO-Helm_Achse", [(0.0, 0.0), (0.021, 0.0), (0.022, 0.003), (0.019, 0.008), (0.010, 0.010), (0.0, 0.011)],
              axis="X" if s > 0 else "X", center=(s * 0.100, -0.012, 1.705), segs=24, mat=M_STEEL) if False else None
        prof = [(0.0, 0.0), (0.021, 0.0), (0.022, 0.004), (0.019, 0.009), (0.010, 0.011), (0.0, 0.012)]
        if s < 0:
            prof = [(r, -h) for (r, h) in prof][::-1]
        lathe("GEO-Helm_Achse", prof, axis="X", center=(s * 0.100, -0.012, 1.705), segs=28, mat=M_STEEL)
        rivet((s * 0.114, -0.012, 1.705), (s, 0, 0), 0.007)

    # gorget lames
    up = [(1.525, 0.122, 0.132), (1.555, 0.114, 0.124), (1.585, 0.108, 0.118), (1.602, 0.106, 0.116)]
    rings = [[epoint(0, 0.006, z, rx, ry, 2 * pi * j / 48, 2.0) for j in range(48)] for (z, rx, ry) in up]
    ob = loft("GEO-Gorget_Oben", rings, closed_ring=True, mat=M_STEEL)
    finish(ob, solid=0.0045, subsurf=1, sharp=70)
    lo = [(1.462, 0.172, 0.152), (1.482, 0.164, 0.154), (1.512, 0.142, 0.148), (1.545, 0.122, 0.132)]
    rings = [[epoint(0, 0.006, z, rx, ry, 2 * pi * j / 48, 2.1) for j in range(48)] for (z, rx, ry) in lo]
    ob = loft("GEO-Gorget_Unten", rings, closed_ring=True, mat=M_STEEL)
    finish(ob, solid=0.0045, subsurf=1, sharp=70)

# ============================================================================= HEAD / FACE
def build_head():
    prof = [(0.0, -0.125), (0.050, -0.115), (0.080, -0.075), (0.090, -0.02), (0.090, 0.03), (0.078, 0.085), (0.045, 0.115), (0.0, 0.125)]
    ob = lathe("GEO-Kopf", prof, axis="Z", center=(0, 0.006, 1.680), segs=32, mat=M_SKIN)
    # eyes
    for s in (-1, 1):
        ex, ey, ez, R = s * 0.034, -0.0815, 1.7170, 0.0125
        prof = [(0.0, 0.010)] + [(R * sin(a), -R * cos(a)) for a in [radians(k) for k in (25, 50, 75, 90, 105, 120, 140, 155)]] + [(0.0, -R)]
        lathe("GEO-Auge", prof, axis="Y", center=(ex, ey, ez), segs=24, mat=M_EYE)
        # iris + pupil discs
        prof = [(0.0, -0.0008), (0.0042, -0.0007), (0.0062, -0.0004), (0.0066, 0.0)]
        lathe("GEO-Iris", prof, axis="Y", center=(ex - s * 0.001, ey - R + 0.0002, ez), segs=20, mat=M_IRIS)
        prof = [(0.0, -0.0006), (0.0022, -0.0005), (0.0028, 0.0)]
        lathe("GEO-Pupille", prof, axis="Y", center=(ex - s * 0.001, ey - R - 0.0007, ez), segs=16, mat=M_PUPIL)
        # eyelids
        lathe("GEO-Lid_Oben", [(0.0, -0.0065), (0.009, -0.005), (0.0155, 0.0), (0.009, 0.005), (0.0, 0.0065)], axis="X",
              center=(ex, ey - 0.002, ez + 0.0098), segs=16, mat=M_SKIN).scale = (1.0, 1.0, 1.0)
        lathe("GEO-Lid_Unten", [(0.0, -0.005), (0.008, -0.004), (0.015, 0.0), (0.008, 0.004), (0.0, 0.005)], axis="X",
              center=(ex, ey - 0.002, ez - 0.0098), segs=16, mat=M_SKIN)
        # eyebrow
        pts = []
        for k in range(6):
            u = k / 5
            x = s * (0.014 + 0.042 * u)
            y = -0.0945 + 0.005 * u
            z = 1.7285 + 0.0035 * sin(pi * u) - 0.0015 * u
            pts.append((x, y, z))
        polyline_tube("GEO-Augenbraue", pts, [0.0015, 0.0027, 0.0031, 0.0029, 0.0022, 0.0012], n=8, mat=M_BROW, ref=Vector((0, 1, 0)), sharp=80)
    # nose bridge
    prof = [(0.0, -0.026), (0.010, -0.020), (0.013, 0.0), (0.011, 0.018), (0.0, 0.026)]
    for v in prof: pass
    ob = lathe("GEO-Nase", prof, axis="Z", center=(0, -0.090, 1.697), segs=20, mat=M_SKIN)

# ============================================================================= TORSO
BP = [(1.060, 0.160, 0.121, 0.008), (1.085, 0.163, 0.125, 0.010), (1.13, 0.168, 0.130, 0.012),
      (1.19, 0.178, 0.138, 0.016), (1.26, 0.190, 0.147, 0.020), (1.32, 0.197, 0.152, 0.022),
      (1.375, 0.198, 0.150, 0.020), (1.42, 0.193, 0.141, 0.016), (1.455, 0.183, 0.128, 0.010),
      (1.475, 0.168, 0.116, 0.006)]
BKP = [(1.060, 0.157, 0.118, 0.006), (1.13, 0.165, 0.126, 0.010), (1.22, 0.178, 0.137, 0.012),
       (1.32, 0.189, 0.143, 0.012), (1.40, 0.189, 0.137, 0.010), (1.455, 0.178, 0.124, 0.006),
       (1.475, 0.160, 0.112, 0.004)]

def build_torso():
    # surcoat torso (cloth layer under plates)
    ST = [(1.045, 0.150, 0.113), (1.10, 0.153, 0.116), (1.18, 0.162, 0.123), (1.27, 0.174, 0.131),
          (1.36, 0.184, 0.134), (1.43, 0.183, 0.126), (1.475, 0.170, 0.112), (1.505, 0.130, 0.096), (1.525, 0.095, 0.082)]
    rings = [[epoint(0, 0.004, z, rx, ry, 2 * pi * j / 48, 2.1) for j in range(48)] for (z, rx, ry) in ST]
    ob = loft("GEO-Wappenrock_Oberteil", rings, closed_ring=True, cap_start=True, cap_end=True, mat=M_NAVY)
    recalc(ob); finish(ob, subsurf=1, sharp=80)

    # breastplate
    rings = []
    n = 48
    a0, a1 = radians(160), radians(380)
    for i in range(22):
        z = 1.060 + (1.475 - 1.060) * i / 21
        rx, ry, ridge = interp(z, BP)
        ring = []
        for j in range(n):
            t = a0 + (a1 - a0) * j / (n - 1)
            d = angdiff(t, radians(270))
            topf = clamp((z - 1.385) / 0.09)
            dz = -0.022 * topf * topf * gauss(d, 0.33)
            extra = ridge * gauss(d, 0.10)
            ring.append(epoint(0, 0, z + dz, rx, ry, t, 2.35, extra))
        rings.append(ring)
    ob = loft("GEO-Brustpanzer", rings, closed_ring=False, mat=M_STEEL)
    finish(ob, solid=0.005, subsurf=1, sharp=70)

    # backplate
    rings = []
    a0, a1 = radians(15), radians(165)
    for i in range(18):
        z = 1.060 + (1.475 - 1.060) * i / 17
        rx, ry, ridge = interp(z, BKP)
        ring = []
        for j in range(n):
            t = a0 + (a1 - a0) * j / (n - 1)
            d = angdiff(t, radians(90))
            topf = clamp((z - 1.40) / 0.075)
            dz = -0.016 * topf * topf * gauss(d, 0.38)
            extra = ridge * gauss(d, 0.12) + 0.008 * gauss(abs(d) - 0.45, 0.3) * gauss(z - 1.33, 0.09)
            ring.append(epoint(0, 0, z + dz, rx, ry, t, 2.3, extra))
        rings.append(ring)
    ob = loft("GEO-Rueckenpanzer", rings, closed_ring=False, mat=M_STEEL)
    finish(ob, solid=0.005, subsurf=1, sharp=70)

    # surcoat armhole trim rings (gold)
    for s in (-1, 1):
        rings = []
        for j in range(36):
            a = 2 * pi * j / 36
            # torus around X axis at shoulder root, slightly elliptical
            cy, cz = 0.004 + 0.083 * cos(a), 1.442 + 0.088 * sin(a)
            cx = s * (0.186 + 0.012 * sin(a))
            rings.append(Vector((cx, cy, cz)))
        # build tube from closed path
        rrings = []
        for i, p in enumerate(rings):
            t = (rings[(i + 1) % 36] - rings[(i - 1) % 36]).normalized()
            u = Vector((s, 0, 0)); u = (u - t * u.dot(t)).normalized(); v = t.cross(u)
            rrings.append([p + u * 0.008 * cos(2 * pi * k / 10) + v * 0.008 * sin(2 * pi * k / 10) for k in range(10)])
        ob = loft("GEO-Armloch_Borte", rrings, closed_ring=True, closed_path=True, mat=M_GOLD)
        recalc(ob); finish(ob, sharp=80)

    # mail chunks at armpits
    for s in (-1, 1):
        prof = [(0.0, -0.058), (0.028, -0.045), (0.040, -0.01), (0.036, 0.03), (0.0, 0.055)]
        ob = lathe("GEO-Kettenhemd_Achsel", prof, axis="Z", center=(s * 0.182, 0.004, 1.405), segs=20, mat=M_MAIL)
        ob.scale = (0.9, 1.2, 1.0)

    # breastplate / backplate rivets
    for tdeg, zs in [(171, [1.13, 1.22, 1.31, 1.40]), (369, [1.13, 1.22, 1.31, 1.40])]:
        for z in zs:
            rx, ry, ridge = interp(z, BP)
            t = radians(tdeg)
            p = epoint(0, 0, z, rx, ry, t, 2.35, 0.012)
            rivet(p, (cos(t), sin(t), 0.0))
    for tdeg, zs in [(27, [1.13, 1.24, 1.35]), (153, [1.13, 1.24, 1.35])]:
        for z in zs:
            rx, ry, ridge = interp(z, BKP)
            t = radians(tdeg)
            p = epoint(0, 0, z, rx, ry, t, 2.3, 0.012)
            rivet(p, (cos(t), sin(t), 0.0))
    for tdeg in (244, 296):
        t = radians(tdeg)
        p = epoint(0, 0, 1.452, 0.181, 0.126, t, 2.35, 0.008)
        rivet(p, (cos(t), sin(t), 0.2))

# ============================================================================= SKIRT
SKIRT = [(0.575, 0.258, 0.214), (0.63, 0.252, 0.208), (0.70, 0.242, 0.198), (0.78, 0.226, 0.183),
         (0.86, 0.208, 0.166), (0.94, 0.188, 0.148), (1.00, 0.170, 0.130), (1.045, 0.155, 0.116)]

def skirt_amp(z):
    return 0.050 * smoothstep(1.03, 0.60, z)

def fold(t):
    return 0.55 * sin(9 * t + 0.6) + 0.35 * sin(14 * t + 2.0) + 0.30 * sin(5 * t + 0.2)

def fold_t(t):
    return 1.0 - 0.55 * gauss(angdiff(t, radians(270)), 0.35) - 0.55 * gauss(angdiff(t, radians(90)), 0.35)

def skirt_pt(t, z, extra=0.0):
    rx, ry = interp(z, SKIRT)
    k = 1.0 + skirt_amp(z) * fold_t(t) * fold(t) + extra
    ct, st = cos(t), sin(t)
    ex = 2.0 / 2.05
    return Vector((rx * copysign(abs(ct) ** ex, ct) * k, ry * copysign(abs(st) ** ex, st) * k, z))

def gapF(z):
    return radians(4.3) * clamp((0.865 - z) / (0.865 - 0.575)) ** 1.15

def gapB(z):
    return radians(3.3) * clamp((0.865 - z) / (0.865 - 0.575)) ** 1.15

def build_skirt():
    ZS = [0.575 + (1.045 - 0.575) * i / 26 for i in range(27)]
    n = 66
    for side, (ta, tb) in [("L", (radians(270), radians(450))), ("R", (radians(90), radians(270)))]:
        rings = []
        for z in ZS:
            if side == "L":
                a0 = ta + gapF(z); a1 = tb - gapB(z)
            else:
                a0 = ta + gapB(z); a1 = tb - gapF(z)
            rings.append([skirt_pt(a0 + (a1 - a0) * j / (n - 1), z) for j in range(n)])
        ob = loft("GEO-Wappenrock_Bahn_" + side, rings, closed_ring=False, mat=M_NAVY)
        finish(ob, solid=0.0035, subsurf=1, sharp=80)

    # gold trim ribbons front/back along split edges
    def ribbon(name, tfun, zs, ncol=4):
        rings = []
        for z in zs:
            rx, ry = interp(z, SKIRT)
            rings.append([skirt_pt(tfun(z, j / (ncol - 1)), z, extra=0.0068 / rx) for j in range(ncol)])
        ob = loft(name, rings, closed_ring=False, mat=M_GOLD)
        finish(ob, solid=0.0025, subsurf=1, sharp=80)

    zf = [0.577 + (1.040 - 0.577) * i / 24 for i in range(25)]
    wf = radians(4.6)
    wb = radians(4.2)
    ribbon("GEO-Borte_Vorn_L", lambda z, u: radians(270) + gapF(z) + wf * u, zf)
    ribbon("GEO-Borte_Vorn_R", lambda z, u: radians(270) - gapF(z) - wf * (1 - u), zf)
    ribbon("GEO-Borte_Hinten_L", lambda z, u: radians(90) + gapB(z) + wb * u, zf)
    ribbon("GEO-Borte_Hinten_R", lambda z, u: radians(90) - gapB(z) - wb * (1 - u), zf)
    # hem trim
    zh = [0.570, 0.581, 0.592, 0.603, 0.613]
    for side, (ta, tb) in [("L", (radians(270), radians(450))), ("R", (radians(90), radians(270)))]:
        rings = []
        for z in zh:
            rx, ry = interp(z, SKIRT)
            if side == "L":
                a0 = ta + gapF(z) + 0.01; a1 = tb - gapB(z) - 0.01
            else:
                a0 = ta + gapB(z) + 0.01; a1 = tb - gapF(z) - 0.01
            rings.append([skirt_pt(a0 + (a1 - a0) * j / 63, z, extra=0.0068 / rx) for j in range(64)])
        ob = loft("GEO-Borte_Saum_" + side, rings, closed_ring=False, mat=M_GOLD)
        finish(ob, solid=0.0025, subsurf=1, sharp=80)

# ============================================================================= BELT / BUCKLE / SWORD
def build_belt_sword():
    # belt
    st = [(1.020, 0.166, 0.131), (1.028, 0.172, 0.136), (1.042, 0.175, 0.138), (1.056, 0.172, 0.136), (1.064, 0.166, 0.131)]
    rings = [[epoint(0, 0, z, rx, ry, 2 * pi * j / 64, 2.1) for j in range(64)] for (z, rx, ry) in st]
    ob = loft("GEO-Guertel", rings, closed_ring=True, mat=M_LEATHER)
    finish(ob, solid=0.008, subsurf=1, sharp=70)

    # buckle (rounded rectangle frame)
    cx, cy, cz = 0.0, -0.141, 1.042
    hw, hh, rr = 0.033, 0.028, 0.010
    pts = []
    for (sx, sz, start) in [(1, 1, 0), (-1, 1, 90), (-1, -1, 180), (1, -1, 270)]:
        for k in range(5):
            a = radians(start + 90 * k / 4)
            pts.append((cx + sx * (hw - rr) + rr * cos(a), cy, cz + sz * (hh - rr) + rr * sin(a)))
    polyline_tube("GEO-Guertelschnalle", pts, 0.0048, n=12, mat=M_STEEL, ref=Vector((0, 1, 0)), caps=False, sharp=45)
    polyline_tube("GEO-Guertelschnalle_Dorn", [(cx - hw, cy - 0.004, cz), (cx - 0.01, cy - 0.007, cz), (cx + hw - 0.008, cy - 0.004, cz + 0.004)],
                  [0.004, 0.0042, 0.003], n=10, mat=M_STEEL, ref=Vector((0, 1, 0)))

    # belt tail hanging down from buckle
    rings = []
    for i in range(9):
        u = i / 8
        z = 1.03 - 0.105 * u
        y = -0.146 - 0.052 * sin(u * 1.35) - 0.010 * u * u
        x = -0.022 - 0.014 * u
        w = 0.0135 * (1.0 - 0.55 * smoothstep(0.72, 1.0, u))
        th = 0.0038
        rings.append([Vector((x - w, y - th, z)), Vector((x + w, y - th, z)), Vector((x + w, y + th, z)), Vector((x - w, y + th, z))])
    ob = loft("GEO-Guertelende", rings, closed_ring=True, cap_start=True, cap_end=True, mat=M_LEATHER)
    recalc(ob); finish(ob, subsurf=1, sharp=70)

    # ---- sword & scabbard on left hip (+X)
    P0 = Vector((0.158, -0.136, 1.010))
    P1 = Vector((0.372, 0.105, 0.340))
    d = (P1 - P0).normalized(); L = (P1 - P0).length
    u = d.cross(Vector((0, 0, 1))).normalized() * -1.0  # width axis, outward-forward
    # make u point outward (+X)
    if u.x < 0: u = -u
    v = d.cross(u).normalized()
    # ensure right-handed frame: u x v = d? recompute sign
    if u.cross(v).dot(d) < 0: v = -v

    def sc_ring(s, hu, hv, e=4.2, n=28, grow=0.0):
        c = P0 + d * s
        ring = []
        for j in range(n):
            a = 2 * pi * j / n
            ct, st = cos(a), sin(a); ex = 2.0 / e
            ring.append(c + u * ((hu + grow) * copysign(abs(ct) ** ex, ct)) + v * ((hv + grow) * copysign(abs(st) ** ex, st)))
        return ring

    SCA = [(0.0, 0.034, 0.0165), (0.06, 0.033, 0.016), (0.20, 0.031, 0.015), (0.40, 0.028, 0.0135), (0.58, 0.025, 0.012), (0.66, 0.0235, 0.011), (0.695, 0.019, 0.009), (0.708, 0.009, 0.005), (0.712, 0.002, 0.0015)]
    rings = [sc_ring(s, hu, hv) for (s, hu, hv) in SCA]
    ob = loft("GEO-Schwertscheide", rings, closed_ring=True, cap_start=True, cap_end=True, mat=M_LEATHER_BROWN)
    recalc(ob); finish(ob, subsurf=1, sharp=70)
    # steel locket (mouth), chape (tip), bands
    for (nm, s0, s1, extra) in [("Ortband", 0.0, 0.052, 0.0022), ("Chape", 0.612, 0.713, 0.0024)]:
        sss = [s0 + (s1 - s0) * i / 6 for i in range(7)]
        rings = []
        for s in sss:
            hu, hv = interp(s, SCA)
            rings.append(sc_ring(min(s, 0.712), hu, hv, grow=extra))
        ob = loft("GEO-Scheide_" + nm, rings, closed_ring=True, cap_start=True, cap_end=True, mat=M_STEEL)
        recalc(ob); finish(ob, subsurf=1, sharp=65)
    for (s0, s1) in [(0.235, 0.250), (0.440, 0.455)]:
        rings = []
        for s in [s0, s0 + 0.004, s1 - 0.004, s1]:
            hu, hv = interp(s, SCA)
            rings.append(sc_ring(s, hu, hv, grow=0.002))
        ob = loft("GEO-Scheide_Band", rings, closed_ring=True, mat=M_STEEL)
        finish(ob, solid=0.0015, offset=1.0, subsurf=1, sharp=65)

    # ---- hilt (continues opposite d from mouth)
    def hp(t, a=0.0, b=0.0):
        return P0 - d * t + u * a + v * b

    # guard
    G = P0 - d * 0.024
    pts = []
    rads = []
    for k in range(15):
        a = -0.108 + 0.216 * k / 14
        curve = 0.018 * (abs(a) / 0.108) ** 1.8
        pts.append(G + u * a + d * curve)
        rads.append(0.0135 - 0.0045 * (abs(a) / 0.108) ** 1.5 + 0.0035 * gauss(a, 0.03))
    polyline_tube("GEO-Schwert_Parierstange", pts, rads, n=16, mat=M_STEEL, ref=v)
    for sg in (-1, 1):
        c = G + u * sg * 0.110 + d * 0.018
        lathe("GEO-Schwert_Parierstange_Kugel", [(0.0, -0.012), (0.008, -0.008), (0.012, 0.0), (0.008, 0.008), (0.0, 0.012)], axis="Z", center=c, segs=16, mat=M_STEEL)
    # grip (ribbed leather)
    rings = []
    for i in range(24):
        t = 0.020 + (0.128 - 0.020) * i / 23
        r = 0.0162 + 0.0011 * sin(t * 520.0) + 0.0012 * gauss(t - 0.075, 0.03)
        rings.append([hp(t, r * cos(2 * pi * j / 20), r * sin(2 * pi * j / 20)) for j in range(20)])
    ob = loft("GEO-Schwert_Griff", rings, closed_ring=True, mat=M_LEATHER_BROWN)
    finish(ob, sharp=75)
    # ferrule
    rings = [[hp(t, r * cos(2 * pi * j / 20), r * sin(2 * pi * j / 20)) for j in range(20)] for (t, r) in [(0.122, 0.0175), (0.132, 0.019), (0.140, 0.0175)]]
    ob = loft("GEO-Schwert_Griffzwinge", rings, closed_ring=True, cap_start=True, cap_end=True, mat=M_STEEL)
    recalc(ob); finish(ob, subsurf=1, sharp=70)
    # pommel (scent-stopper)
    POM = [(0.138, 0.014), (0.146, 0.022), (0.156, 0.028), (0.166, 0.030), (0.176, 0.027), (0.186, 0.019), (0.192, 0.010), (0.196, 0.006)]
    rings = [[hp(t, r * cos(2 * pi * j / 24), r * sin(2 * pi * j / 24)) for j in range(24)] for (t, r) in POM]
    ob = loft("GEO-Schwert_Knauf", rings, closed_ring=True, cap_start=True, cap_end=True, mat=M_STEEL)
    recalc(ob); finish(ob, subsurf=1, sharp=70)

    # suspension strap belt -> scabbard
    pts = [Vector((0.060, -0.143, 1.040)), Vector((0.095, -0.148, 1.018)), Vector((0.130, -0.146, 0.998)), Vector((0.156, -0.140, 0.984))]
    rrs = []
    for i, p in enumerate(pts):
        tng = (pts[min(i + 1, 3)] - pts[max(i - 1, 0)]).normalized()
        ref = Vector((0.6, -0.8, 0.15)); un = (ref - tng * ref.dot(tng)).normalized(); vn = tng.cross(un)
        rrs.append([p + un * 0.004 * cos(2 * pi * j / 12) + vn * 0.015 * sin(2 * pi * j / 12) for j in range(12)])
    ob = loft("GEO-Schwertgehaenge", rrs, closed_ring=True, closed_path=True, mat=M_LEATHER)
    recalc(ob); finish(ob, sharp=75)

# ============================================================================= PAULDRONS / ARMS / HANDS
def build_arm(s):
    # --- pauldron cap
    C = Vector((s * 0.212, 0.004, 1.435)); rx, ry, rz = 0.104, 0.108, 0.104
    rings = []
    for phid in [4, 14, 24, 34, 44, 54, 64, 74, 84, 92, 98, 104]:
        phi = radians(phid)
        fac = sin(phi) * (1.0 + 0.055 * smoothstep(radians(70), radians(104), phi))
        z = C.z + rz * cos(phi)
        rings.append([epoint(C.x, C.y, z, rx * fac, ry * fac, 2 * pi * j / 44, 2.0) for j in range(44)])
    ob = loft("GEO-Schulterplatte", rings, closed_ring=True, cap_start=True, mat=M_STEEL)
    recalc(ob); finish(ob, solid=0.0045, subsurf=1, sharp=70)
    # rivets on cap edge
    phi = radians(95); fac = sin(phi) * (1.0 + 0.055)
    z = C.z + rz * cos(phi)
    for td in (-72, -48, -24, 0, 24, 48, 72):
        t = radians(td)
        rivet(epoint(C.x, C.y, z, rx * fac, ry * fac, t, 2.0), (cos(t), sin(t), -0.3))

    # --- arm axes
    S = Vector((s * 0.218, 0.008, 1.430)); E = Vector((s * 0.262, 0.022, 1.155)); W = Vector((s * 0.272, -0.048, 0.905))
    d1 = (E - S).normalized(); L1 = (E - S).length
    d2 = (W - E).normalized(); L2 = (W - E).length
    u1, v1 = frame_axes(d1); u2, v2 = frame_axes(d2)

    # lames below pauldron
    thc = 0.0 if s > 0 else pi
    half = radians(118)
    for i in range(3):
        t0 = 0.024 + i * 0.052; ln = 0.074
        rxt = 0.088 - i * 0.006; ryt = 0.090 - i * 0.006
        rings = []
        for k in range(7):
            fr = k / 6
            t = t0 + ln * fr
            fl = 1.0 + 0.085 * fr + 0.05 * smoothstep(0.75, 1.0, fr)
            ring = []
            for j in range(30):
                th = thc - half + 2 * half * j / 29
                ring.append(S + d1 * t + u1 * (rxt * fl * cos(th)) + v1 * (ryt * fl * sin(th)))
            rings.append(ring)
        ob = loft("GEO-Schulter_Lamelle", rings, closed_ring=False, mat=M_STEEL)
        finish(ob, solid=0.004, subsurf=1, sharp=70)
        tm = t0 + ln * 0.55
        for dn in (-52, 0, 52):
            th = thc + radians(dn)
            p = S + d1 * tm + u1 * ((rxt * 1.06) * cos(th)) + v1 * ((ryt * 1.06) * sin(th))
            nrm = u1 * cos(th) * ryt + v1 * sin(th) * rxt
            rivet(p + nrm.normalized() * 0.002, nrm)

    # sleeve (navy cloth inside arm plates)
    rings = []
    for (t, rx, ry) in [(0.0, 0.058, 0.060), (0.10, 0.053, 0.055), (0.20, 0.049, 0.051), (0.30, 0.047, 0.049)]:
        rings.append([S + d1 * t + u1 * (rx * cos(2 * pi * j / 24)) + v1 * (ry * sin(2 * pi * j / 24)) for j in range(24)])
    ob = loft("GEO-Aermel_Oberarm", rings, closed_ring=True, cap_start=True, cap_end=True, mat=M_NAVY)
    recalc(ob); finish(ob, sharp=80)
    rings = []
    for (t, rx, ry) in [(0.0, 0.045, 0.047), (0.10, 0.043, 0.045), (0.20, 0.040, 0.042), (0.30, 0.034, 0.036), (L2 + 0.02, 0.032, 0.034)]:
        rings.append([E + d2 * t + u2 * (rx * cos(2 * pi * j / 24)) + v2 * (ry * sin(2 * pi * j / 24)) for j in range(24)])
    ob = loft("GEO-Aermel_Unterarm", rings, closed_ring=True, cap_start=True, cap_end=True, mat=M_NAVY)
    recalc(ob); finish(ob, sharp=80)

    # rerebrace
    rings = []
    for k in range(9):
        fr = k / 8
        t = 0.072 + (0.238 - 0.072) * fr
        lip = 1.0 + 0.05 * gauss(fr, 0.12)
        rx = (0.061 - 0.010 * fr) * lip; ry = (0.064 - 0.010 * fr) * lip
        ridges = [(thc, 0.0035, 0.25)] if s > 0 else [(thc, 0.0035, 0.25)]
        ring = []
        for j in range(32):
            th = 2 * pi * j / 32
            ex = ridges[0][1] * gauss(angdiff(th, ridges[0][0]), ridges[0][2])
            ring.append(S + d1 * t + u1 * ((rx + ex) * cos(th)) + v1 * ((ry + ex) * sin(th)))
        rings.append(ring)
    ob = loft("GEO-Oberarmplatte", rings, closed_ring=True, cap_start=True, cap_end=True, mat=M_STEEL)
    recalc(ob); finish(ob, subsurf=1, sharp=65)

    # couter (elbow cop) - full ellipsoid cap
    EC = E + u1 * (s * 0.004)
    rings = []
    for phid in [4, 15, 26, 37, 48, 59, 70, 81, 92, 103, 112, 120]:
        phi = radians(phid)
        fac = sin(phi)
        z = EC.z + 0.078 * cos(phi)
        rings.append([epoint(EC.x, EC.y, z, 0.060 * fac, 0.071 * fac, 2 * pi * j / 32, 2.1) for j in range(32)])
    ob = loft("GEO-Ellbogenkappe", rings, closed_ring=True, cap_start=True, cap_end=True, mat=M_STEEL)
    recalc(ob); finish(ob, subsurf=1, sharp=70)
    # couter wing (fan disc on outside)
    WC = Vector((E.x + s * 0.064, E.y + 0.004, E.z + 0.005))
    prof = [(0.0, -0.009), (0.030, -0.009), (0.048, -0.006), (0.057, 0.0), (0.048, 0.006), (0.030, 0.009), (0.0, 0.009)]
    lathe("GEO-Ellbogen_Faehnchen", prof, axis="X", center=WC, segs=32, mat=M_STEEL)
    rivet(WC + Vector((s * 0.010, 0, 0)), (s, 0, 0), 0.0085)
    for k in range(6):
        a = radians(60 * k + 15)
        rivet(WC + Vector((s * 0.009, 0.036 * cos(a), 0.036 * sin(a))), (s, 0, 0), 0.0055)

    # vambrace
    rings = []
    for k in range(9):
        fr = k / 8
        t = 0.050 + (0.222 - 0.050) * fr
        lip = 1.0 + 0.05 * gauss(fr, 0.10) + 0.03 * gauss(fr - 1.0, 0.12)
        rx = (0.058 - 0.015 * fr) * lip; ry = (0.061 - 0.016 * fr) * lip
        ring = []
        for j in range(32):
            th = 2 * pi * j / 32
            ex = 0.004 * gauss(angdiff(th, thc), 0.22) + 0.003 * gauss(angdiff(th, thc - s * radians(95)), 0.3)
            ring.append(E + d2 * t + u2 * ((rx + ex) * cos(th)) + v2 * ((ry + ex) * sin(th)))
        rings.append(ring)
    ob = loft("GEO-Unterarmplatte", rings, closed_ring=True, cap_start=True, cap_end=True, mat=M_STEEL)
    recalc(ob); finish(ob, subsurf=1, sharp=65)
    # elbow lame ring
    rings = []
    for (t, rr) in [(0.028, 0.062), (0.050, 0.064), (0.078, 0.061)]:
        rings.append([E + d2 * t + u2 * (rr * cos(2 * pi * j / 30)) + v2 * (rr * 1.04 * sin(2 * pi * j / 30)) for j in range(30)])
    ob = loft("GEO-Ellbogen_Lamelle", rings, closed_ring=True, mat=M_STEEL)
    finish(ob, solid=0.0038, subsurf=1, sharp=70)

    # gauntlet cuff (bell)
    rings = []
    for k in range(8):
        fr = k / 7
        t = 0.196 + (L2 + 0.030 - 0.196) * fr
        rr = 0.045 + 0.024 * fr ** 1.4
        rings.append([E + d2 * t + u2 * (rr * cos(2 * pi * j / 32)) + v2 * (rr * 1.05 * sin(2 * pi * j / 32)) for j in range(32)])
    ob = loft("GEO-Handschuh_Stulpe", rings, closed_ring=True, mat=M_STEEL)
    finish(ob, solid=0.0045, offset=0.0, subsurf=1, sharp=70)
    cuff_c = E + d2 * (L2 + 0.010)
    for k in range(6):
        a = radians(60 * k + 30)
        nrm = (u2 * cos(a) + v2 * sin(a)).normalized()
        p = E + d2 * (L2 + 0.012) + u2 * (0.067 * cos(a)) + v2 * (0.070 * sin(a))
        rivet(p, nrm)

    # ---- hand
    hs = s
    Wp = Vector((s * 0.272, -0.048, 0.905))
    # inner glove
    GL = [(0.900, 0.015, 0.036), (0.870, 0.017, 0.042), (0.830, 0.017, 0.046), (0.800, 0.016, 0.046), (0.775, 0.012, 0.042), (0.760, 0.005, 0.034)]
    rings = []
    for (z, rx, ry) in GL:
        rings.append([epoint(s * 0.268, -0.058, z, rx, ry, 2 * pi * j / 24, 2.5) for j in range(24)])
    ob = loft("GEO-Handschuh_Innen", rings, closed_ring=True, cap_start=True, cap_end=True, mat=M_GLOVE)
    recalc(ob); finish(ob, subsurf=1, sharp=70)
    # back-of-hand plate
    BK = [(0.908, 0.020, 0.036), (0.880, 0.024, 0.045), (0.845, 0.026, 0.050), (0.815, 0.025, 0.052), (0.798, 0.022, 0.051), (0.788, 0.014, 0.046)]
    rings = []
    for (z, rx, ry) in BK:
        rings.append([epoint(s * (0.278 + 0.006), -0.058, z, rx, ry, 2 * pi * j / 28, 2.6) for j in range(28)])
    ob = loft("GEO-Handschuh_Handruecken", rings, closed_ring=True, cap_start=True, cap_end=True, mat=M_STEEL)
    recalc(ob); finish(ob, subsurf=1, sharp=65)
    # knuckle ridge rivets
    for yy in (-0.092, -0.071, -0.050, -0.029):
        rivet((s * (0.278 + 0.006 + 0.026), yy, 0.822), (s, 0.0, 0.35), 0.0048)

    def finger(name, base, dirs, seglens, widths, thicks, lat=Vector((0, 1, 0))):
        parts = []
        P = Vector(base)
        for k, (D, L, w, th) in enumerate(zip(dirs, seglens, widths, thicks)):
            D = Vector(D).normalized()
            wa = lat - D * lat.dot(D)
            if wa.length < 1e-4: wa = Vector((0, 0, 1))
            wa.normalize(); ta = D.cross(wa).normalized()
            start = P - D * (0.007 if k > 0 else 0.0)
            Lk = L + (0.007 if k > 0 else 0.0)
            rings = []
            for r in (0.0, 0.22, 0.55, 0.85, 1.0):
                wk = w * (1.0 - 0.13 * r); tk = th * (1.0 - 0.15 * r)
                if k == len(dirs) - 1 and r >= 0.85:
                    wk *= 0.80; tk *= 0.78
                c = start + D * (Lk * r)
                ring = []
                for j in range(14):
                    a = 2 * pi * j / 14
                    cc, ss = cos(a), sin(a); ex = 2.0 / 2.9
                    ring.append(c + wa * (wk * copysign(abs(cc) ** ex, cc)) + ta * (tk * copysign(abs(ss) ** ex, ss)))
                rings.append(ring)
            o = loft("GEO-Fingerteil", rings, closed_ring=True, cap_start=True, cap_end=True, mat=M_STEEL)
            recalc(o); finish(o, subsurf=1, sharp=65)
            parts.append(o)
            P = start + D * Lk
        return parts

    allparts = []
    for (nm, yy, LL, ww, cur) in [("Zeige", -0.092, 0.090, 0.0118, [6, 24, 44]), ("Mittel", -0.0705, 0.098, 0.0122, [6, 25, 45]),
                                  ("Ring", -0.049, 0.090, 0.0118, [6, 26, 46]), ("Klein", -0.028, 0.074, 0.0104, [6, 26, 46])]:
        base = Vector((s * 0.268, yy, 0.800))
        dirs = [Vector((-s * sin(radians(a)), 0.03, -cos(radians(a)))) for a in cur]
        lens = [LL * 0.42, LL * 0.33, LL * 0.25]
        allparts += finger(nm, base, dirs, lens, [ww, ww * 0.94, ww * 0.86], [ww * 1.0, ww * 0.95, ww * 0.86])
    # thumb
    base = Vector((s * 0.262, -0.098, 0.864))
    dirs = [Vector((-s * 0.12, -0.42, -1.0)), Vector((-s * 0.34, -0.32, -1.0)), Vector((-s * 0.55, -0.15, -0.9))]
    allparts += finger("Daumen", base, dirs, [0.038, 0.032, 0.028], [0.0142, 0.0134, 0.012], [0.0142, 0.0134, 0.012], lat=Vector((0.25 * s, 0.95, 0)))
    join_objects(allparts, "GEO-Handschuh_Finger" + ("_L" if s > 0 else "_R"))

# ============================================================================= LEGS
def build_leg(s):
    cx = s * 0.108
    # cuisse
    CU = [(0.545, 0.068, 0.076), (0.60, 0.076, 0.086), (0.70, 0.083, 0.094), (0.80, 0.086, 0.095), (0.88, 0.082, 0.091), (0.92, 0.076, 0.085)]
    rings = []
    for i in range(13):
        z = 0.545 + (0.92 - 0.545) * i / 12
        rx, ry = interp(z, CU)
        ring = []
        for j in range(36):
            t = 2 * pi * j / 36
            d = angdiff(t, radians(270))
            ex = 0.0055 * gauss(d, 0.24)
            ring.append(epoint(cx, 0.006, z, rx, ry, t, 2.15, ex))
        rings.append(ring)
    ob = loft("GEO-Diechplatte", rings, closed_ring=True, cap_start=True, cap_end=True, mat=M_STEEL)
    recalc(ob); finish(ob, subsurf=1, sharp=65)

    # poleyn (knee cop)
    POL = [(0.435, 0.060, 0.068, 0.010), (0.465, 0.068, 0.078, 0.018), (0.497, 0.073, 0.085, 0.026),
           (0.520, 0.074, 0.088, 0.030), (0.542, 0.072, 0.086, 0.024), (0.564, 0.067, 0.079, 0.014), (0.588, 0.062, 0.070, 0.005)]
    rings = []
    n = 40
    a0, a1 = radians(270 - 128), radians(270 + 128)
    for i in range(19):
        z = 0.435 + (0.588 - 0.435) * i / 18
        rx, ry, push = interp(z, POL)
        ring = []
        for j in range(n):
            t = a0 + (a1 - a0) * j / (n - 1)
            d = angdiff(t, radians(270))
            ex = push * gauss(d, 0.55) + 0.004 * gauss(d, 0.12)
            ring.append(epoint(s * 0.112, 0.004, z, rx, ry, t, 2.1, ex))
        rings.append(ring)
    ob = loft("GEO-Kniescheibe", rings, closed_ring=False, mat=M_STEEL)
    finish(ob, solid=0.0045, subsurf=1, sharp=70)
    # poleyn wing
    WC = Vector((s * (0.112 + 0.074), 0.002, 0.517))
    prof = [(0.0, -0.008), (0.028, -0.008), (0.044, -0.005), (0.053, 0.0), (0.044, 0.005), (0.028, 0.008), (0.0, 0.008)]
    lathe("GEO-Knie_Faehnchen", prof, axis="X", center=WC, segs=30, mat=M_STEEL)
    rivet(WC + Vector((s * 0.009, 0, 0)), (s, 0, 0), 0.008)
    for k in range(6):
        a = radians(60 * k + 15)
        rivet(WC + Vector((s * 0.008, 0.034 * cos(a), 0.034 * sin(a))), (s, 0, 0), 0.005)
    # knee lames above/below
    for (nm, zs) in [("Oben", [(0.556, 0.070, 0.078), (0.572, 0.073, 0.081), (0.590, 0.071, 0.079)]),
                          ("Unten", [(0.412, 0.064, 0.072), (0.430, 0.068, 0.076), (0.450, 0.066, 0.074)])]:
        rings = []
        for (z, rx, ry) in zs:
            rings.append([epoint(cx, 0.006, z, rx, ry, a0 + (a1 - a0) * j / 29, 2.1, 0.004 * gauss(angdiff(a0 + (a1 - a0) * j / 29, radians(270)), 0.5)) for j in range(30)])
        ob = loft("GEO-Knie_Lamelle_" + nm, rings, closed_ring=False, mat=M_STEEL)
        finish(ob, solid=0.004, subsurf=1, sharp=70)

    # greave
    GR = [(0.108, 0.046, 0.054, 0.000), (0.135, 0.050, 0.060, 0.002), (0.18, 0.055, 0.066, 0.005), (0.26, 0.060, 0.074, 0.010),
          (0.34, 0.064, 0.078, 0.013), (0.40, 0.062, 0.074, 0.011), (0.45, 0.060, 0.070, 0.008), (0.49, 0.059, 0.067, 0.006)]
    rings = []
    for i in range(22):
        z = 0.108 + (0.49 - 0.108) * i / 21
        rx, ry, cy = interp(z, GR)
        ring = []
        for j in range(40):
            t = 2 * pi * j / 40
            d = angdiff(t, radians(270))
            ex = 0.009 * gauss(d, 0.20)
            ring.append(epoint(s * 0.115, cy, z, rx, ry, t, 2.1, ex))
        rings.append(ring)
    ob = loft("GEO-Beinschiene", rings, closed_ring=True, cap_start=True, cap_end=True, mat=M_STEEL)
    recalc(ob); finish(ob, subsurf=1, sharp=65)
    # greave straps
    for (zs, gz, w) in [(0.180, 0.009, 0.016), (0.452, 0.009, 0.016)]:
        rx, ry, cy = interp(zs, GR)
        rings = []
        for dz in (-w, -w * 0.5, w * 0.5, w):
            rings.append([epoint(s * 0.115, cy, zs + dz, rx + gz + 0.003, ry + gz + 0.003, 2 * pi * j / 40, 2.1, 0) for j in range(40)])
        ob = loft("GEO-Beinschiene_Riemen", rings, closed_ring=True, mat=M_LEATHER)
        finish(ob, solid=0.004, subsurf=1, sharp=70)

    # sabaton
    rot = math.radians(7.0 * s)
    ox, oy = s * 0.118, 0.012
    cr, sr = cos(rot), sin(rot)
    def fw(x, y, z):
        return Vector((ox + x * cr - y * sr, oy + x * sr + y * cr, z))

    # sole
    SOLE = [(0.078, 0.036), (0.055, 0.044), (0.020, 0.049), (-0.030, 0.052), (-0.090, 0.055), (-0.140, 0.057), (-0.190, 0.053), (-0.225, 0.042), (-0.244, 0.024), (-0.248, 0.008)]
    rings = []
    for (y, w) in SOLE:
        rings.append([fw(w * copysign(abs(cos(2 * pi * j / 24)) ** 0.45, cos(2 * pi * j / 24)), y, 0.008 + 0.008 * copysign(abs(sin(2 * pi * j / 24)) ** 0.45, sin(2 * pi * j / 24))) for j in range(24)])
    ob = loft("GEO-Sabaton_Sohle", rings, closed_ring=True, cap_start=True, cap_end=True, mat=M_SOLE)
    recalc(ob); finish(ob, subsurf=1, sharp=60)

    # upper shell
    UP = [(0.080, 0.032, 0.066), (0.062, 0.043, 0.093), (0.032, 0.049, 0.114), (0.000, 0.052, 0.130), (-0.035, 0.053, 0.126),
          (-0.075, 0.055, 0.112), (-0.115, 0.057, 0.096), (-0.155, 0.057, 0.081), (-0.195, 0.055, 0.067), (-0.225, 0.047, 0.055),
          (-0.243, 0.030, 0.042), (-0.249, 0.010, 0.030)]
    rings = []
    n = 32
    for (y, w, htop) in UP:
        zc = (0.014 + htop) / 2; rz = (htop - 0.014) / 2
        ring = []
        for j in range(n):
            a = 2 * pi * j / n
            ct, st = cos(a), sin(a); ex = 2.0 / 2.7
            x = w * copysign(abs(ct) ** ex, ct)
            z = zc + rz * copysign(abs(st) ** ex, st)
            if st > 0.6:
                z += 0.007 * gauss(angdiff(a, pi / 2), 0.25)
            z = max(z, 0.014)
            ring.append(fw(x, y, z))
        rings.append(ring)
    ob = loft("GEO-Sabaton", rings, closed_ring=True, cap_start=True, cap_end=True, mat=M_STEEL)
    recalc(ob); finish(ob, subsurf=1, sharp=65)

    # instep lames
    def up_interp(y):
        ys = [u[0] for u in UP][::-1]
        st = UP[::-1]
        return interp(y, st)

    for (y_i, halfw, ln) in [(-0.040, 0.10, 0.020), (-0.088, 0.008, 0.021), (-0.136, 0.02, 0.020)]:
        rings = []
        for dy, grow in [(-1.0, 0.0), (0.0, 0.0), (1.0, 0.004)]:
            y = y_i + dy * ln
            w, htop = up_interp(y)
            zc = (0.014 + htop) / 2; rz = (htop - 0.014) / 2
            ring = []
            for j in range(20):
                a = radians(90 - 100 + 200 * j / 19)
                ct, st = cos(a), sin(a); ex = 2.0 / 2.7
                x = (w + 0.004 + grow) * copysign(abs(ct) ** ex, ct)
                z = zc + (rz + 0.004 + grow) * copysign(abs(st) ** ex, st) + 0.007 * gauss(angdiff(a, pi / 2), 0.25)
                ring.append(fw(x, y, max(z, 0.016)))
            rings.append(ring)
        ob = loft("GEO-Sabaton_Spannlamelle", rings, closed_ring=False, mat=M_STEEL)
        finish(ob, solid=0.0032, subsurf=1, sharp=70)

# ============================================================================= RIVETS
def build_rivets():
    bm = bmesh.new()
    for (p, nrm, r) in RIVETS:
        q = Vector((0, 0, 1)).rotation_difference(nrm).to_matrix().to_4x4()
        M = Matrix.Translation(p + nrm * r * 0.15) @ q @ Matrix.Diagonal((r, r, r * 0.62, 1))
        bmesh.ops.create_uvsphere(bm, u_segments=12, v_segments=7, radius=1.0, matrix=M)
    me = bpy.data.meshes.new("GEO-Nieten")
    bm.to_mesh(me); bm.free(); me.update()
    ob = bpy.data.objects.new("GEO-Nieten", me); COL.objects.link(ob)
    me.materials.append(M_STEEL)
    for p in me.polygons: p.use_smooth = True
    return ob

# ============================================================================= V2 OVERRIDES (helmet, head, skirt)
def build_helmet():
    SKULL = [(1.575, 0.088, 0.102, 0.004), (1.61, 0.094, 0.112, 0.006), (1.65, 0.099, 0.119, 0.008),
             (1.70, 0.101, 0.122, 0.008), (1.75, 0.098, 0.117, 0.008), (1.79, 0.086, 0.102, 0.010),
             (1.82, 0.064, 0.078, 0.010), (1.838, 0.038, 0.048, 0.010), (1.848, 0.006, 0.008, 0.010)]
    n = 48
    rings = [[epoint(0, cy, z, rx, ry, 2 * pi * j / n, 2.0) for j in range(n)] for (z, rx, ry, cy) in SKULL]
    ob = loft("GEO-Helm_Glatte", rings, closed_ring=True, cap_start=True, cap_end=True, mat=M_STEEL)
    recalc(ob)
    bm = bmesh.new(); bm.from_mesh(ob.data)
    kill = [f for f in bm.faces if 1.692 < f.calc_center_median().z < 1.744 and f.calc_center_median().y < -0.004 and abs(f.calc_center_median().x) < 0.092]
    bmesh.ops.delete(bm, geom=kill, context="FACES")
    bm.to_mesh(ob.data); bm.free()
    finish(ob, sharp=70)
    # comb along the crest
    rings = []
    for i in range(15):
        u = i / 14
        a = radians(52 + 98 * u)
        P = Vector((0, 0.008 - 0.126 * cos(a), 1.700 + 0.150 * sin(a)))
        nrm = Vector((0, -cos(a), sin(a)))
        ch = 0.010 * (sin(pi * u) ** 0.8) + 0.0005
        hw = 0.014
        rings.append([P + Vector((hw, 0, 0)) - nrm * 0.010, P + nrm * ch * 0.6, P - Vector((hw, 0, 0)) - nrm * 0.010, P + nrm * (ch + 0.010)])
    ob = loft("GEO-Helm_Kamm", rings, closed_ring=True, cap_start=True, cap_end=True, mat=M_STEEL)
    recalc(ob); finish(ob, subsurf=1, sharp=70)

    # upper visor (brow plate)
    BROW = [(1.740, 0.105, 0.126, 0.006, 0.014, 0.008), (1.756, 0.107, 0.130, 0.006, 0.026, 0.014),
            (1.778, 0.101, 0.124, 0.008, 0.022, 0.012), (1.800, 0.089, 0.109, 0.008, 0.010, 0.006),
            (1.818, 0.064, 0.082, 0.010, 0.0, 0.0)]
    rings = []
    a0, a1 = radians(270 - 80), radians(270 + 80)
    for i in range(11):
        z = 1.740 + (1.818 - 1.740) * i / 10
        rx, ry, cy, push, ridge = interp(z, BROW)
        ring = []
        for j in range(44):
            t = a0 + (a1 - a0) * j / 43
            d = angdiff(t, radians(270))
            extra = push * gauss(d, 0.46) + ridge * gauss(d, 0.085)
            ring.append(epoint(0, cy, z, rx, ry, t, 2.1, extra))
        rings.append(ring)
    ob = loft("GEO-Helm_Visier_Oben", rings, closed_ring=False, mat=M_STEEL)
    finish(ob, solid=0.005, subsurf=1, sharp=70)

    # lower visor / bevor with snout
    LOW = [(1.570, 0.092, 0.108, 0.004, 0.006, 0.004), (1.598, 0.097, 0.116, 0.005, 0.022, 0.008),
           (1.628, 0.101, 0.122, 0.006, 0.036, 0.014), (1.656, 0.103, 0.125, 0.006, 0.046, 0.018),
           (1.680, 0.104, 0.125, 0.006, 0.038, 0.014), (1.700, 0.105, 0.124, 0.006, 0.026, 0.010)]

    def low_pt(t, z, off=0.0):
        rx, ry, cy, push, ridge = interp(z, LOW)
        d = angdiff(t, radians(270))
        extra = push * gauss(d, 0.42) + ridge * gauss(d, 0.075) + off
        return epoint(0, cy, z, rx, ry, t, 2.1, extra)

    rings = []
    a0, a1 = radians(270 - 74), radians(270 + 74)
    for i in range(12):
        z = 1.570 + (1.700 - 1.570) * i / 11
        rings.append([low_pt(a0 + (a1 - a0) * j / 43, z) for j in range(44)])
    ob = loft("GEO-Helm_Visier_Unten", rings, closed_ring=False, mat=M_STEEL)
    finish(ob, solid=0.005, subsurf=1, sharp=70)

    # breath holes as dark discs
    hole_pos = []
    for sg in (-1, 1):
        for (dd, zs) in [(0.24, [1.600, 1.622, 1.644, 1.666]), (0.38, [1.600, 1.622, 1.644, 1.666]), (0.52, [1.610, 1.632, 1.654]), (0.65, [1.618, 1.640])]:
            for z in zs:
                t = radians(270) + sg * dd
                hole_pos.append((low_pt(t, z, 0.0002), Vector((cos(t), sin(t), 0.12)).normalized()))
    ob = make_mesh("GEO-Helm_Atemloecher", [], [], mat=M_HOLE)
    bm = bmesh.new()
    for (p, nrm) in hole_pos:
        q = Vector((0, 0, 1)).rotation_difference(nrm).to_matrix().to_4x4()
        M = Matrix.Translation(p + nrm * 0.0008) @ q @ Matrix.Diagonal((0.0040, 0.0040, 0.0020, 1))
        bmesh.ops.create_uvsphere(bm, u_segments=10, v_segments=6, radius=1.0, matrix=M)
    bm.to_mesh(ob.data); bm.free(); ob.data.update()
    for p in ob.data.polygons: p.use_smooth = True

    # temple pivot bolts
    for s in (-1, 1):
        prof = [(0.0, 0.0), (0.019, 0.0), (0.020, 0.004), (0.017, 0.008), (0.009, 0.010), (0.0, 0.011)]
        if s < 0:
            prof = [(r, -h) for (r, h) in prof][::-1]
        lathe("GEO-Helm_Achse", prof, axis="X", center=(s * 0.096, -0.014, 1.705), segs=28, mat=M_STEEL)
        rivet((s * 0.109, -0.014, 1.705), (s, 0, 0), 0.0065)

    # gorget lames
    up = [(1.522, 0.120, 0.130), (1.552, 0.112, 0.122), (1.582, 0.106, 0.115), (1.600, 0.104, 0.112)]
    rings = [[epoint(0, 0.006, z, rx, ry, 2 * pi * j / 48, 2.0) for j in range(48)] for (z, rx, ry) in up]
    ob = loft("GEO-Gorget_Oben", rings, closed_ring=True, mat=M_STEEL)
    finish(ob, solid=0.0045, subsurf=1, sharp=70)
    lo = [(1.446, 0.174, 0.152), (1.474, 0.162, 0.152), (1.505, 0.140, 0.146), (1.540, 0.120, 0.130)]
    rings = [[epoint(0, 0.006, z, rx, ry, 2 * pi * j / 48, 2.1) for j in range(48)] for (z, rx, ry) in lo]
    ob = loft("GEO-Gorget_Unten", rings, closed_ring=True, mat=M_STEEL)
    finish(ob, solid=0.0045, subsurf=1, sharp=70)


def build_head():
    prof = [(0.0, -0.125), (0.050, -0.115), (0.080, -0.075), (0.090, -0.02), (0.090, 0.03), (0.078, 0.085), (0.045, 0.115), (0.0, 0.125)]
    lathe("GEO-Kopf", prof, axis="Z", center=(0, 0.006, 1.680), segs=32, mat=M_SKIN)
    for s in (-1, 1):
        ex, ey, ez, R = s * 0.033, -0.0725, 1.7212, 0.0128
        prof = [(0.0, 0.010)] + [(R * sin(a), -R * cos(a)) for a in [radians(k) for k in (25, 50, 75, 90, 105, 120, 140, 155)]] + [(0.0, -R)]
        lathe("GEO-Auge", prof, axis="Y", center=(ex, ey, ez), segs=24, mat=M_EYE)
        prof = [(0.0, -0.0008), (0.0042, -0.0007), (0.0059, -0.0004), (0.0064, 0.0)]
        lathe("GEO-Iris", prof, axis="Y", center=(ex - s * 0.001, ey - R + 0.0002, ez), segs=20, mat=M_IRIS)
        prof = [(0.0, -0.0006), (0.0022, -0.0005), (0.0029, 0.0)]
        lathe("GEO-Pupille", prof, axis="Y", center=(ex - s * 0.001, ey - R - 0.0007, ez), segs=16, mat=M_PUPIL)
        pts = []
        for k in range(6):
            u = k / 5
            pts.append((s * (0.013 + 0.043 * u), -0.0905 + 0.004 * u, 1.7360 + 0.0010 * sin(pi * u) - 0.0035 * u))
        polyline_tube("GEO-Augenbraue", pts, [0.0020, 0.0036, 0.0042, 0.0039, 0.0030, 0.0018], n=8, mat=M_BROW, ref=Vector((0, 1, 0)), sharp=80)



SKIRT = [(0.625, 0.250, 0.208), (0.665, 0.245, 0.203), (0.72, 0.238, 0.195), (0.79, 0.224, 0.182),
         (0.86, 0.208, 0.166), (0.94, 0.188, 0.148), (1.00, 0.170, 0.130), (1.045, 0.155, 0.116)]

def skirt_amp(z):
    return 0.130 * smoothstep(1.03, 0.66, z)

def fold(t):
    return 0.50 * sin(7 * t + 0.5) + 0.35 * sin(11 * t + 1.7) + 0.30 * sin(5 * t + 0.2) + 0.20 * sin(16 * t + 0.9)

def fold_t(t):
    return 1.0 - 0.55 * gauss(angdiff(t, radians(270)), 0.35) - 0.55 * gauss(angdiff(t, radians(90)), 0.35)

def skirt_pt(t, z, extra=0.0):
    rx, ry = interp(z, SKIRT)
    k = 1.0 + skirt_amp(z) * fold_t(t) * fold(t) + extra
    ct, st = cos(t), sin(t)
    ex = 2.0 / 2.05
    return Vector((rx * copysign(abs(ct) ** ex, ct) * k, ry * copysign(abs(st) ** ex, st) * k, z))

def gapF(z):
    return radians(4.3) * clamp((0.88 - z) / (0.88 - 0.625)) ** 1.15

def gapB(z):
    return radians(3.3) * clamp((0.88 - z) / (0.88 - 0.625)) ** 1.15

def build_skirt():
    ZS = [0.625 + (1.045 - 0.625) * i / 26 for i in range(27)]
    n = 78
    for side, (ta, tb) in [("L", (radians(270), radians(450))), ("R", (radians(90), radians(270)))]:
        rings = []
        for z in ZS:
            if side == "L":
                a0 = ta + gapF(z); a1 = tb - gapB(z)
            else:
                a0 = ta + gapB(z); a1 = tb - gapF(z)
            rings.append([skirt_pt(a0 + (a1 - a0) * j / (n - 1), z) for j in range(n)])
        ob = loft("GEO-Wappenrock_Bahn_" + side, rings, closed_ring=False, mat=M_NAVY)
        finish(ob, solid=0.0035, subsurf=1, sharp=80)

    def ribbon(name, tfun, zs, ncol=4):
        rings = []
        for z in zs:
            rx, ry = interp(z, SKIRT)
            rings.append([skirt_pt(tfun(z, j / (ncol - 1)), z, extra=0.0068 / rx) for j in range(ncol)])
        ob = loft(name, rings, closed_ring=False, mat=M_GOLD)
        finish(ob, solid=0.0025, subsurf=1, sharp=80)

    zf = [0.627 + (1.040 - 0.627) * i / 24 for i in range(25)]
    wf = radians(4.6); wb = radians(4.2)
    ribbon("GEO-Borte_Vorn_L", lambda z, u: radians(270) + gapF(z) + wf * u, zf)
    ribbon("GEO-Borte_Vorn_R", lambda z, u: radians(270) - gapF(z) - wf * (1 - u), zf)
    ribbon("GEO-Borte_Hinten_L", lambda z, u: radians(90) + gapB(z) + wb * u, zf)
    ribbon("GEO-Borte_Hinten_R", lambda z, u: radians(90) - gapB(z) - wb * (1 - u), zf)
    for z0 in (0.642, 0.652, 0.662, 0.672, 0.680):
        pass
    zh = [0.620, 0.631, 0.642, 0.653, 0.663]
    for side, (ta, tb) in [("L", (radians(270), radians(450))), ("R", (radians(90), radians(270)))]:
        rings = []
        for z in zh:
            rx, ry = interp(z, SKIRT)
            if side == "L":
                a0 = ta + gapF(z) + 0.01; a1 = tb - gapB(z) - 0.01
            else:
                a0 = ta + gapB(z) + 0.01; a1 = tb - gapF(z) - 0.01
            rings.append([skirt_pt(a0 + (a1 - a0) * j / 75, z, extra=0.0068 / rx) for j in range(76)])
        ob = loft("GEO-Borte_Saum_" + side, rings, closed_ring=False, mat=M_GOLD)
        finish(ob, solid=0.0025, subsurf=1, sharp=80)


# ============================================================================= BUILD
build_helmet()
build_head()
build_torso()
build_skirt()
build_belt_sword()
for s in (-1, 1):
    build_arm(s)
for s in (-1, 1):
    build_leg(s)
build_rivets()

root = bpy.data.objects.new("Ritter_Root", None)
COL.objects.link(root)
for ob in list(COL.objects):
    if ob is not root and ob.parent is None:
        ob.parent = root

nverts = sum(len(o.data.vertices) for o in COL.objects if o.type == "MESH")
nfaces = sum(len(o.data.polygons) for o in COL.objects if o.type == "MESH")
print("KNIGHT_BUILT objects=%d verts=%d faces=%d t=%.1fs" % (len(COL.objects), nverts, nfaces, time.time() - T0))

# ============================================================================= STUDIO
def build_studio():
    prof = [(0.0, 0.0), (4.2, 0.0), (4.6, 0.02), (4.95, 0.10), (5.2, 0.32), (5.32, 0.75), (5.36, 1.4), (5.36, 8.0)]
    ob = lathe("STU-Backdrop", prof, axis="Z", segs=96, mat=M_BACKDROP, sharp=80)
    for o in STU.objects:
        if o.type == "MESH":
            o.data.materials.clear(); o.data.materials.append(M_BACKDROP)

    world = bpy.data.worlds.new("STU_World"); SC.world = world; world.use_nodes = True
    bg = world.node_tree.nodes["Background"]
    bg.inputs[0].default_value = (0.05, 0.052, 0.055, 1); bg.inputs[1].default_value = 1.0

    rig = bpy.data.objects.new("STU_LichtRig", None); STU.objects.link(rig)

    def area(name, loc, target, size, power, color=(1, 1, 1)):
        ld = bpy.data.lights.new(name, "AREA"); ld.size = size; ld.energy = power; ld.color = color
        lo = bpy.data.objects.new(name, ld); STU.objects.link(lo); lo.parent = rig
        lo.location = loc
        d = Vector(target) - Vector(loc)
        lo.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
        return lo

    area("STU_Key", (-2.6, -3.3, 3.0), (0, 0, 1.15), 2.8, 420)
    area("STU_Fill", (3.0, -2.6, 1.9), (0, 0, 1.1), 3.2, 120)
    area("STU_Rim", (1.7, 3.0, 2.8), (0, 0, 1.3), 1.8, 300)
    area("STU_BackFill", (-2.3, 2.8, 2.2), (0, 0, 1.1), 2.6, 150)
    area("STU_Top", (0.0, 0.1, 4.0), (0, 0.1, 0.0), 3.0, 110)
    area("STU_Augen", (-0.08, -0.70, 1.650), (0.0, -0.08, 1.724), 0.14, 3.0, color=(1.0, 0.93, 0.85))

    cam = bpy.data.cameras.new("STU_Kamera"); cam.lens = 85; cam.sensor_fit = "VERTICAL"; cam.sensor_height = 36
    co = bpy.data.objects.new("STU_Kamera", cam); STU.objects.link(co)
    SC.camera = co

    def aim(obj, loc, target):
        obj.location = loc
        obj.rotation_euler = (Vector(target) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()

    # render settings
    SC.render.engine = "CYCLES"
    prefs = bpy.context.preferences.addons["cycles"].preferences
    prefs.compute_device_type = "OPTIX"; prefs.get_devices()
    for d in prefs.devices:
        d.use = (d.type == "OPTIX")
    SC.cycles.device = "GPU"
    SC.cycles.use_adaptive_sampling = True
    SC.cycles.adaptive_threshold = 0.02
    SC.cycles.use_denoising = True
    try: SC.cycles.denoiser = "OPENIMAGEDENOISE"
    except Exception: pass
    SC.cycles.max_bounces = 8; SC.cycles.glossy_bounces = 6; SC.cycles.transmission_bounces = 4
    SC.render.film_transparent = False
    try:
        SC.view_settings.view_transform = "AgX"
        SC.view_settings.look = "AgX - Medium High Contrast"
    except Exception as e:
        print("look note", e)
    SC.view_settings.exposure = -0.3
    SC.render.image_settings.file_format = "JPEG"
    SC.render.image_settings.quality = 92
    return rig, co, aim

rig, camo, aim = build_studio()

def set_view(az=0, dist=5.0, camz=0.98, target=(0, 0, 0.93), lens=85):
    az = radians(az)
    loc = (dist * sin(az), -dist * cos(az), camz)
    aim(camo, loc, target)
    camo.data.lens = lens
    rig.rotation_euler = (0, 0, az)

VIEWS = {
    "vorne": dict(az=0, dist=5.0, camz=0.98, target=(0, 0, 0.93)),
    "seite-links": dict(az=90, dist=5.0, camz=0.98, target=(0, 0, 0.93)),
    "hinten": dict(az=180, dist=5.0, camz=0.98, target=(0, 0, 0.93)),
    "seite-rechts": dict(az=270, dist=5.0, camz=0.98, target=(0, 0, 0.93)),
    "held": dict(az=32, dist=4.9, camz=1.05, target=(0, 0, 0.93)),
    "detail-kopf": dict(az=14, dist=1.75, camz=1.66, target=(0, -0.02, 1.61), lens=85),
}

def render_view(name, draft=False):
    set_view(**VIEWS[name])
    if draft:
        SC.render.resolution_x, SC.render.resolution_y, SC.render.resolution_percentage = 600, 900, 100
        SC.cycles.samples = 48
        path = os.path.join(RENDERS, "draft_%s.jpg" % name)
    else:
        SC.render.resolution_x, SC.render.resolution_y, SC.render.resolution_percentage = 1200, 1800, 100
        SC.cycles.samples = 220
        path = os.path.join(RENDERS, "ritter_%s.jpg" % name)
    SC.render.filepath = path
    t = time.time()
    bpy.ops.render.render(write_still=True)
    print("RENDERED %s in %.1fs" % (path, time.time() - t))

# ============================================================================= RUN
if MODE == "draft":
    for v in ["detail-kopf", "vorne", "hinten", "seite-rechts"]:
        render_view(v, draft=True)
    print("DRAFT_DONE t=%.1fs" % (time.time() - T0))
else:
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "ritter.blend"), compress=True)
    # export knight only; unlink procedural shader inputs so glTF/FBX write plain PBR factors
    bpy.ops.object.select_all(action="DESELECT")
    for o in COL.objects:
        o.select_set(True)
    bpy.context.view_layer.objects.active = root
    saved_links = []
    for m in bpy.data.materials:
        if not m.use_nodes:
            continue
        nt = m.node_tree
        bsdf = next((n for n in nt.nodes if n.type == "BSDF_PRINCIPLED"), None)
        if not bsdf:
            continue
        for sock in bsdf.inputs:
            for l in list(sock.links):
                saved_links.append((nt, l.from_socket, sock))
                nt.links.remove(l)
    try:
        bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, "ritter.glb"), export_format="GLB", use_selection=True, export_apply=True)
        print("GLB_OK")
    except Exception as e:
        print("GLB_FAIL", e)
    try:
        bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, "ritter.fbx"), use_selection=True, object_types={"MESH", "EMPTY"}, bake_anim=False, mesh_smooth_type="FACE")
        print("FBX_OK")
    except Exception as e:
        print("FBX_FAIL", e)
    for nt, fs, ts in saved_links:
        nt.links.new(fs, ts)
    for v in ["vorne", "seite-links", "hinten", "seite-rechts", "held", "detail-kopf"]:
        render_view(v, draft=False)
    print("FINAL_DONE t=%.1fs" % (time.time() - T0))
