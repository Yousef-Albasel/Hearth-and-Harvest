# Low-poly crops for Hearth and Harvest: 7 kinds x 4 growth stages.
# blender -b --python make_crops.py -- <outdir> [--render]
# Writes <kind>_<stage>.glb (stage 1 seedling, 2 young, 3 growing, 4 ripe). Units are world units;
# the soil line is z = 0 (glTF y = 0) and nothing reaches below it. Ripe heights match CropVisuals.cpp.
import bpy, bmesh, math, os, random, sys
from mathutils import Vector, Matrix

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
OUT = os.path.abspath(argv[0] if argv else "crops_out")
RENDER = "--render" in argv
os.makedirs(OUT, exist_ok=True)

PAL = {  # linear colours
    "Soil": (.10, .045, .017), "Leaf": (.10, .30, .03), "Leaf_Dark": (.045, .17, .02), "Leaf_Light": (.22, .46, .06),
    "Wheat": (.75, .46, .08), "Wheat_Dark": (.51, .26, .045), "Wheat_Green": (.30, .40, .06),
    "Husk": (.58, .51, .19), "Kernel": (.95, .58, .03), "Tassel": (.58, .35, .10),
    "Carrot": (.87, .19, .013), "Pumpkin": (.83, .20, .01), "Pumpkin_Dark": (.58, .11, .007), "Pumpkin_Young": (.19, .35, .045),
    "Stalk": (.155, .09, .02), "Turnip": (.83, .75, .61), "Turnip_Top": (.30, .03, .16),
    "Melon": (.03, .13, .02), "Melon_Stripe": (.26, .46, .08),
    "Cabbage": (.30, .58, .16), "Cabbage_Light": (.51, .75, .30), "Cabbage_Outer": (.08, .26, .06),
    "Flower": (.95, .64, .045),
}
bpy.ops.wm.read_factory_settings(use_empty=True)
MATS = {}
for n, c in PAL.items():
    m = bpy.data.materials.new(n); m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*c, 1); b.inputs["Roughness"].default_value = .8
    MATS[n] = m


class Plant:
    def __init__(self, name, seed):
        self.name = name
        self.rng = random.Random(seed)
        self.col = bpy.data.collections.new(name); bpy.context.scene.collection.children.link(self.col)

    def obj(self, bm, mat):
        me = bpy.data.meshes.new(self.name); bm.to_mesh(me); bm.free()
        me.materials.append(MATS[mat])
        ob = bpy.data.objects.new(self.name + "_p", me); self.col.objects.link(ob)
        return ob

    # A ribbon leaf or blade along a curved spine. yaw: heading; rise: start pitch (rad);
    # droop: pitch lost per unit length; fold: V-fold of the blade (fraction of the width);
    # shape: 'leaf' (wide middle), 'blade' (tapers from the base), 'round' (broad, short).
    def leaf(self, at, yaw, length, width, rise, droop, mat, segs=5, fold=.25, shape="leaf", twist=0.0):
        at = Vector(at)
        side = Vector((-math.sin(yaw), math.cos(yaw), 0))
        bm = bmesh.new()
        top, bot = [], []
        p = at.copy(); pitch = rise; step = length / segs
        for i in range(segs + 1):
            t = i / segs
            if shape == "blade": w = width * (1 - t) + .004
            elif shape == "round": w = width * max(math.sin(math.pi * (.15 + .85 * t)) ** .6, .0) + .004
            else: w = width * math.sin(math.pi * min(t * 1.05 + .04, 1)) ** .8 + .004
            fwd = Vector((math.cos(yaw) * math.cos(pitch), math.sin(yaw) * math.cos(pitch), math.sin(pitch)))
            s = side.copy()
            if twist: s = Matrix.Rotation(twist * t, 3, fwd) @ s
            n = fwd.cross(s).normalized()
            if n.z < 0: n = -n
            mid = p - n * (fold * w * .5)
            ring = [p + s * (w / 2), mid, p - s * (w / 2)]
            top.append([bm.verts.new(v + n * .003) for v in ring])
            bot.append([bm.verts.new(v - n * .003) for v in ring])
            if i < segs:
                p = p + fwd * step
                pitch -= droop * step
        for i in range(segs):
            for k in range(2):
                bm.faces.new((top[i][k], top[i][k + 1], top[i + 1][k + 1], top[i + 1][k]))
                bm.faces.new((bot[i][k], bot[i + 1][k], bot[i + 1][k + 1], bot[i][k + 1]))
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        return self.obj(bm, mat), p

    def cyl(self, a, b, r0, r1, mat, seg=6):
        a, b = Vector(a), Vector(b)
        d = b - a
        bm = bmesh.new()
        bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=seg, radius1=r0, radius2=max(r1, .002), depth=d.length)
        rot = Vector((0, 0, 1)).rotation_difference(d.normalized()).to_matrix()
        bmesh.ops.rotate(bm, verts=bm.verts, cent=(0, 0, 0), matrix=rot)
        bmesh.ops.translate(bm, verts=bm.verts, vec=(a + b) / 2)
        return self.obj(bm, mat)

    def blob(self, c, r, mat, seg=10, rings=6, rib=0, ribdepth=0.0, stripes=None, tilt=None, flat_bottom=None):
        bm = bmesh.new()
        bmesh.ops.create_uvsphere(bm, u_segments=seg, v_segments=rings, radius=1)
        for v in bm.verts:
            if rib:
                th = math.atan2(v.co.y, v.co.x)
                k = 1 - ribdepth * (.5 - .5 * math.cos(rib * th))
                v.co.x *= k; v.co.y *= k
            v.co = Vector((v.co.x * r[0], v.co.y * r[1], v.co.z * r[2]))
            if flat_bottom is not None and v.co.z < -flat_bottom: v.co.z = -flat_bottom
        if tilt: bmesh.ops.rotate(bm, verts=bm.verts, cent=(0, 0, 0), matrix=tilt)
        bmesh.ops.translate(bm, verts=bm.verts, vec=Vector(c))
        if stripes:  # alternate material by longitude: second material slot
            me = bpy.data.meshes.new(self.name)
            for f in bm.faces:
                cc = f.calc_center_median() - Vector(c)
                if tilt: cc = tilt.inverted() @ cc
                th = math.atan2(cc.z, cc.y)
                f.material_index = 1 if int((th + math.pi) / (2 * math.pi) * stripes[0]) % 2 else 0
            bm.to_mesh(me); bm.free()
            me.materials.append(MATS[mat]); me.materials.append(MATS[stripes[1]])
            ob = bpy.data.objects.new(self.name + "_p", me); self.col.objects.link(ob)
            return ob
        return self.obj(bm, mat)

    def mound(self, r=.2, h=.05):
        pass  # no soil mound: the tilled tile is the soil (a dark disc read as a shadow in game)

    def scatter(self, n, radius):
        pts = []
        for i in range(n):
            a = i / n * math.tau + self.rng.uniform(-.3, .3)
            d = radius * math.sqrt(self.rng.uniform(.15, 1))
            pts.append((math.cos(a) * d, math.sin(a) * d))
        return pts

    def sprout(self, n=2, length=.12, mat="Leaf_Light", shape="round", width=.07):
        self.mound()
        self.cyl((0, 0, 0), (0, 0, length * .55), .008, .006, "Leaf")
        y0 = self.rng.uniform(0, math.tau)
        for i in range(n):
            self.leaf((0, 0, length * .5), y0 + i * math.tau / n, length, width, math.radians(35), 1.5, mat, segs=3, shape=shape)

    def vine(self, yaw, length, mat="Leaf_Dark"):
        pts = [Vector((0, 0, .02))]
        a = yaw
        for i in range(5):
            a += self.rng.uniform(-.5, .5)
            pts.append(pts[-1] + Vector((math.cos(a), math.sin(a), 0)) * (length / 5))
        for p, q in zip(pts, pts[1:]): self.cyl(p, q, .012, .012, mat, seg=4)
        return pts


# ----- crops --------------------------------------------------------------------------------------
def wheat(p, s):
    if s == 1: return p.sprout(4, .16, "Leaf_Light", "blade", .025)
    p.mound(.24, .04)
    if s == 2:
        for i, (x, y) in enumerate(p.scatter(9, .14)):
            p.leaf((x, y, 0), p.rng.uniform(0, math.tau), p.rng.uniform(.34, .48), .035, math.radians(p.rng.uniform(68, 84)), 1.4, "Leaf", segs=4, shape="blade")
        return
    n, h0, h1 = (10, .68, .8) if s == 3 else (14, .84, 1.0)
    stem, head = ("Wheat_Green", "Leaf_Light") if s == 3 else ("Wheat", "Wheat_Dark")
    for i, (x, y) in enumerate(p.scatter(n, .2)):
        h = p.rng.uniform(h0, h1)
        lean = math.radians(p.rng.uniform(3, 11)); a = math.atan2(y, x)
        top = Vector((x + math.cos(a) * math.sin(lean) * h, y + math.sin(a) * math.sin(lean) * h, h * math.cos(lean)))
        p.cyl((x, y, 0), top, .011, .008, stem, seg=4)
        hl = .12 if s == 3 else .16
        d = (top - Vector((x, y, 0))).normalized()
        if s == 4:  # ripe ears bow over
            d = (d + Vector((math.cos(a), math.sin(a), 0)) * .5).normalized()
        for k in range(3):  # grains stacked in pairs
            c = top + d * (hl * (k + .5) / 3)
            off = Vector((-d.y, d.x, 0)).normalized() * (.012 if k % 2 else -.012)
            p.blob(c + off, (.026, .026, hl / 3.2), head, seg=4, rings=3,
                   tilt=Vector((0, 0, 1)).rotation_difference(d).to_matrix())
        if s == 4:
            for k in range(3):  # awns
                tip = top + d * hl
                p.leaf(tip, a + (k - 1) * .5, .1, .006, math.asin(max(min(d.z, 1), -1)) + .3, 0, "Wheat", segs=1, shape="blade", fold=0)
        p.leaf((x, y, .05), p.rng.uniform(0, math.tau), .25, .03, math.radians(50), 2.2, "Leaf" if s == 3 else "Wheat_Dark", segs=3, shape="blade")


def corn(p, s):
    if s == 1: return p.sprout(2, .18, "Leaf_Light", "blade", .05)
    p.mound(.2, .05)
    if s == 2:
        p.cyl((0, 0, 0), (0, 0, .3), .03, .02, "Leaf")
        y0 = p.rng.uniform(0, math.tau)
        for i in range(5):
            p.leaf((0, 0, .05 + i * .05), y0 + i * 2.4, .42 - i * .03, .07, math.radians(70 - i * 4), 2.0, "Leaf", segs=5, shape="blade", fold=.4)
        return
    H = 1.2 if s == 3 else 1.6
    p.cyl((0, 0, 0), (0, 0, H), .04, .022, "Leaf_Dark" if s == 3 else "Wheat_Green", seg=6)
    y0 = p.rng.uniform(0, math.tau)
    nl = 8 if s == 3 else 9
    for i in range(nl):
        z = .08 + i * (H * .72 / nl)
        mat = "Leaf" if s == 3 or i > 2 else "Wheat_Green"
        p.leaf((0, 0, z), y0 + i * math.pi + p.rng.uniform(-.4, .4), .5 - i * .022, .075, math.radians(55), 2.6, mat, segs=6, shape="blade", fold=.4, twist=.4)
    for k in range(6):  # tassel
        a = k / 6 * math.tau
        p.leaf((0, 0, H - .02), a, .16 if s == 4 else .08, .012, math.radians(65), 2.5, "Tassel" if s == 4 else "Leaf_Light", segs=2, shape="blade", fold=0)
    p.cyl((0, 0, H - .03), (0, 0, H + .1), .01, .004, "Tassel" if s == 4 else "Leaf_Light", seg=4)
    if s == 4:
        for k, (z, a) in enumerate(((.62, y0 + .9), (.9, y0 + .9 + math.pi))):
            d = Vector((math.cos(a) * .45, math.sin(a) * .45, 1)).normalized()
            base = Vector((math.cos(a) * .035, math.sin(a) * .035, z))
            c = base + d * .12
            tilt = Vector((0, 0, 1)).rotation_difference(d).to_matrix()
            p.blob(c, (.05, .05, .13), "Kernel", seg=8, rings=5, tilt=tilt)
            for j in range(3):  # husk leaves wrap the cob
                ha = j / 3 * math.tau
                side = tilt @ Vector((math.cos(ha) * .045, math.sin(ha) * .045, 0))
                p.leaf(base + side, a + (j - 1) * .6, .2, .07, math.asin(d.z) - .05, .9, "Husk", segs=3, shape="leaf", fold=.5)
            p.leaf(c + d * .13, a, .05, .02, math.asin(d.z) - .6, 3, "Tassel", segs=2, shape="blade", fold=0)


def carrot(p, s):
    if s == 1: return p.sprout(3, .12, "Leaf_Light", "leaf", .035)
    p.mound(.18, .05)
    n, L = {2: (5, .24), 3: (7, .38), 4: (9, .5)}[s]
    y0 = p.rng.uniform(0, math.tau)
    for i in range(n):
        a = y0 + i * math.tau / n + p.rng.uniform(-.2, .2)
        rise = math.radians(p.rng.uniform(62, 80)); l = L * p.rng.uniform(.85, 1.05)
        _, tip = p.leaf((0, 0, .02), a, l, .012, rise, 1.2, "Leaf", segs=4, shape="blade", fold=0)
        for k in range(3):  # feathery leaflets along the stem
            t = .45 + k * .2
            pitch = rise - 1.2 * l * t
            pt = Vector((math.cos(a) * math.cos(rise) * l * t, math.sin(a) * math.cos(rise) * l * t, .02 + math.sin(rise) * l * t))
            for sgn in (-1, 1):
                p.leaf(pt, a + sgn * .9, l * .22, .05, pitch - .2, 1.5, "Leaf_Dark" if k % 2 else "Leaf", segs=2, shape="leaf", fold=.2)
        p.leaf(tip, a, l * .2, .055, rise - 1.2 * l, 1.5, "Leaf", segs=2, shape="leaf", fold=.2)
    if s >= 3:  # the orange shoulder peeks out of the soil
        r = .045 if s == 3 else .075
        p.cyl((0, 0, -.0), (0, 0, .05 if s == 3 else .08), r, r * .7, "Carrot", seg=8)


def round_leaves(p, n, L, W, rise, droop, mats, r0=.0):
    y0 = p.rng.uniform(0, math.tau)
    for i in range(n):
        a = y0 + i * math.tau / n + p.rng.uniform(-.25, .25)
        base = Vector((math.cos(a) * r0, math.sin(a) * r0, .02))
        stemlen = L * .4
        stem_top = base + Vector((math.cos(a) * stemlen * .5, math.sin(a) * stemlen * .5, stemlen * .8))
        p.cyl(base, stem_top, .012, .01, "Leaf_Dark", seg=4)
        p.leaf(stem_top, a, L * p.rng.uniform(.85, 1.1), W, rise, droop, mats[i % len(mats)], segs=4, shape="round", fold=.35)


def pumpkin(p, s):
    if s == 1: return p.sprout(2, .12, "Leaf_Light", "round", .09)
    p.mound(.2, .04)
    y0 = p.rng.uniform(0, math.tau)
    for k in range(2 if s == 2 else 3): p.vine(y0 + k * 2.2, .3 + .08 * s)
    if s == 2:
        round_leaves(p, 4, .2, .2, math.radians(30), 1.6, ["Leaf", "Leaf_Dark"])
        p.cyl((.1, .05, .03), (.13, .06, .12), .008, .008, "Leaf")
        p.cyl((.13, .06, .12), (.15, .07, .18), .01, .05, "Flower", seg=5)
        return
    if s == 3:
        round_leaves(p, 5, .26, .26, math.radians(35), 1.4, ["Leaf", "Leaf_Dark"], r0=.05)
        p.blob((.16, -.08, .1), (.12, .12, .095), "Pumpkin_Young", seg=10, rings=6, rib=8, ribdepth=.12, flat_bottom=.08)
        p.cyl((-.12, .1, .03), (-.12, .1, .15), .008, .008, "Leaf")
        p.cyl((-.12, .1, .15), (-.12, .1, .2), .01, .05, "Flower", seg=5)
        return
    round_leaves(p, 4, .26, .26, math.radians(38), 1.3, ["Leaf", "Leaf_Dark"], r0=.25)
    p.blob((0, 0, .2), (.3, .3, .22), "Pumpkin", seg=16, rings=8, rib=8, ribdepth=.14, flat_bottom=.19)
    p.cyl((0, 0, .38), (.03, .02, .5), .035, .025, "Stalk", seg=6)
    p.leaf((.03, .02, .47), y0, .1, .015, -.2, 3, "Leaf_Dark", segs=3, shape="blade", fold=0)


def turnip(p, s):
    if s == 1: return p.sprout(2, .12, "Leaf_Light", "leaf", .05)
    p.mound(.17, .04)
    n, L, W = {2: (5, .24, .09), 3: (6, .34, .12), 4: (7, .44, .15)}[s]
    y0 = p.rng.uniform(0, math.tau)
    for i in range(n):
        a = y0 + i * math.tau / n + p.rng.uniform(-.2, .2)
        rise = math.radians(p.rng.uniform(58, 74))
        _, tip = p.leaf((0, 0, .04), a, L * .3, .02, rise, 0, "Turnip_Top", segs=1, shape="blade", fold=0)
        p.leaf(tip, a, L * .75, W, rise - .1, 1.6, "Leaf" if i % 2 else "Leaf_Dark", segs=4, shape="leaf", fold=.35)
    if s >= 3:
        r = .07 if s == 3 else .12
        p.blob((0, 0, r * .25), (r, r, r * .9), "Turnip", seg=10, rings=6)
        p.blob((0, 0, r * .55), (r * 1.03, r * 1.03, r * .62), "Turnip_Top", seg=10, rings=6, flat_bottom=r * .15)


def melon(p, s):
    if s == 1: return p.sprout(2, .12, "Leaf_Light", "round", .08)
    p.mound(.2, .04)
    y0 = p.rng.uniform(0, math.tau)
    for k in range(2 if s == 2 else 3): p.vine(y0 + k * 2.1, .3 + .08 * s)
    if s == 2:
        round_leaves(p, 4, .18, .17, math.radians(28), 1.6, ["Leaf", "Leaf_Dark"])
        p.cyl((-.08, .08, .02), (-.1, .1, .1), .008, .008, "Leaf")
        p.cyl((-.1, .1, .1), (-.11, .11, .14), .008, .035, "Flower", seg=5)
        return
    if s == 3:
        round_leaves(p, 5, .24, .2, math.radians(32), 1.5, ["Leaf", "Leaf_Dark"], r0=.05)
        p.blob((.15, .05, .08), (.12, .085, .08), "Melon", seg=12, rings=6, stripes=(10, "Melon_Stripe"), flat_bottom=.07)
        return
    round_leaves(p, 4, .3, .24, math.radians(45), 1.6, ["Leaf", "Leaf_Dark"], r0=.2)
    p.blob((0, 0, .19), (.3, .22, .2), "Melon", seg=16, rings=8, stripes=(12, "Melon_Stripe"), flat_bottom=.18)
    p.cyl((.28, 0, .2), (.34, .02, .26), .012, .008, "Stalk", seg=4)


def cabbage(p, s):
    if s == 1: return p.sprout(3, .1, "Leaf_Light", "round", .07)
    p.mound(.18, .04)
    if s == 2:
        y0 = p.rng.uniform(0, math.tau)
        for i in range(6):
            p.leaf((0, 0, .03), y0 + i * math.tau / 6, .17, .13, math.radians(48), -.8, "Cabbage" if i % 2 else "Cabbage_Outer", segs=4, shape="round", fold=.5)
        return
    y0 = p.rng.uniform(0, math.tau)
    no, L, W = (8, .24, .18) if s == 3 else (8, .3, .24)
    for i in range(no):
        p.leaf((0, 0, .03), y0 + i * math.tau / no, L, W, math.radians(30 if s == 4 else 38), .9, "Cabbage_Outer" if i % 2 else "Leaf", segs=4, shape="round", fold=.45)
    hr = .085 if s == 3 else .17
    p.blob((0, 0, hr * .95), (hr, hr, hr * .9), "Cabbage_Light", seg=10, rings=7)
    for i in range(5 if s == 4 else 3):  # wrapper leaves cupped round the head
        a = y0 + .3 + i * math.tau / (5 if s == 4 else 3)
        base = Vector((math.cos(a) * hr * .8, math.sin(a) * hr * .8, .03))
        p.leaf(base, a, hr * 1.9, hr * 1.4, math.radians(82), -3.2 / (hr * 6), "Cabbage", segs=4, shape="round", fold=.55)


KINDS = [("wheat", wheat), ("corn", corn), ("carrot", carrot), ("pumpkin", pumpkin), ("turnip", turnip), ("melon", melon), ("cabbage", cabbage)]


def join(col, name):
    obs = [o for o in col.objects if o.type == "MESH"]
    bpy.ops.object.select_all(action="DESELECT")
    for o in obs: o.select_set(True)
    bpy.context.view_layer.objects.active = obs[0]
    bpy.ops.object.join()
    ob = bpy.context.view_layer.objects.active; ob.name = name
    # flat shading: low-poly look
    for poly in ob.data.polygons: poly.use_smooth = False
    return ob


def export(ob, path):
    bpy.ops.object.select_all(action="DESELECT"); ob.select_set(True)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_apply=True, export_yup=True)


built = []
for ki, (kind, fn) in enumerate(KINDS):
    for s in (1, 2, 3, 4):
        p = Plant(f"{kind}_{s}", 1000 + ki * 10 + s)
        fn(p, s)
        ob = join(p.col, f"{kind}_{s}")
        export(ob, os.path.join(OUT, f"{kind}_{s}.glb"))
        zs = [v.co.z for v in ob.data.vertices]; xs = [v.co.x for v in ob.data.vertices]; ys = [v.co.y for v in ob.data.vertices]
        print("BUILT", kind, s, "h", round(max(zs), 2), "minz", round(min(zs), 3), "w", round(max(max(xs) - min(xs), max(ys) - min(ys)), 2), "tris", sum(len(f.vertices) - 2 for f in ob.data.polygons))
        built.append((kind, s, ob))

if RENDER:
    scene = bpy.context.scene
    bpy.ops.mesh.primitive_plane_add(size=60, location=(0, 0, -0.005))
    g = bpy.context.active_object; g.data.materials.append(MATS["Soil"])
    world = bpy.data.worlds.new("Sky"); scene.world = world; world.use_nodes = True
    world.node_tree.nodes["Background"].inputs["Color"].default_value = (.55, .7, .9, 1)
    sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN"))
    sun.data.energy = 3.5; sun.rotation_euler = (math.radians(45), math.radians(10), math.radians(-35))
    scene.collection.objects.link(sun)
    for kind, s, ob in built:
        ki = [k for k, _ in KINDS].index(kind)
        ob.location = ((ki - 3) * 1.2, (s - 2.5) * 1.25, 0)
    scene.render.engine = "CYCLES"; scene.cycles.samples = 48; scene.cycles.use_denoising = False
    scene.render.resolution_x, scene.render.resolution_y = 1500, 900
    scene.view_settings.view_transform = "Standard"
    cam = bpy.data.objects.new("Cam", bpy.data.cameras.new("Cam")); cam.data.lens = 32
    scene.collection.objects.link(cam)
    cam.location = (0, -7.6, 3.6)
    tgt = Vector((0, .6, .2)); d = tgt - cam.location
    cam.rotation_euler = (math.atan2(math.hypot(d.x, d.y), -d.z), 0, math.atan2(d.y, d.x) - math.pi / 2)
    scene.camera = cam; scene.render.filepath = os.path.join(OUT, "preview_crops.png")
    bpy.ops.render.render(write_still=True)
print("DONE")
