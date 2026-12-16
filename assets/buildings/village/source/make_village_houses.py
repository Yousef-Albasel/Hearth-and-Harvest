# Medieval villager houses for Hearth and Harvest, built in Blender (run headless):
#   blender -b -P make_village_houses.py -- <out_dir> [--render] [--only name]
# Each house is hollow (walls, floor, door opening, open window holes) so it can become walk-in later.
# Per house it writes:
#   <name>.glb            the house with its door closed (what the village uses today)
#   <name>_shell.glb      the house without the door (for walk-in use)
#   <name>_door.glb       the door alone, origin on its hinge
#   <name>.json           wall colliders, door hinge, height, inside box
# Units are world units (farm tile = 2). Fits a farmstead slot: about 7-8.5 wide, 5 deep (houseDepth 5).
# Blender is Z-up; glTF export turns it Y-up. The front (door) faces Blender -Y = glTF +Z (towards the path).
import bpy, bmesh, json, math, os, random, sys
from mathutils import Matrix, Vector

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
OUT = os.path.abspath(argv[0] if argv else "out")
RENDER = "--render" in argv
ONLY = argv[argv.index("--only") + 1] if "--only" in argv else None
os.makedirs(OUT, exist_ok=True)

PALETTE = {  # flat colours in the Quaternius range, warmer and more weathered
    "Plaster": (0.56, 0.50, 0.38),
    "Timber": (0.13, 0.075, 0.035),
    "Wood": (0.246, 0.144, 0.054),
    "Wood_Light": (0.3757, 0.2432, 0.0975),
    "Plank_Dark": (0.17, 0.10, 0.045),
    "Stone": (0.2444, 0.2462, 0.2155),
    "Stone_Light": (0.34, 0.33, 0.29),
    "Stone_Dark": (0.16, 0.16, 0.14),
    "Thatch": (0.36, 0.27, 0.12),
    "Thatch_Dark": (0.31, 0.23, 0.10),
    "Thatch_Light": (0.42, 0.32, 0.15),
    "Tile": (0.4385, 0.0999, 0.0589),
    "Tile_Dark": (0.33, 0.07, 0.04),
    "Slate": (0.13, 0.14, 0.16),
    "Slate_Light": (0.19, 0.20, 0.22),
    "Iron": (0.05, 0.05, 0.05),
    "Ember": (1.0, 0.35, 0.08),
    "Cloth": (0.42, 0.11, 0.07),        # blankets
    "Wool": (0.72, 0.66, 0.55),         # mattress, pillow
    "Pot": (0.46, 0.26, 0.15),          # clay pots and bowls
    "Sailcloth": (0.80, 0.74, 0.62),
}
T = 0.3          # wall thickness
FLOOR = 0.04
DOOR_W, DOOR_H = 1.5, 3.1
WIN_LO, WIN_HI, WIN_W = 1.7, 2.9, 0.85   # small medieval windows


def make_materials():
    mats = {}
    for name, rgb in PALETTE.items():
        m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
        m.use_nodes = True
        b = m.node_tree.nodes["Principled BSDF"]
        b.inputs["Base Color"].default_value = (*rgb, 1)
        b.inputs["Roughness"].default_value = 0.9
        if name == "Ember":
            b.inputs["Emission Color"].default_value = (*rgb, 1)
            b.inputs["Emission Strength"].default_value = 4.0
        mats[name] = m
    return mats


class Builder:
    def __init__(self, name, mats, seed):
        self.name, self.mats = name, mats
        self.rng = random.Random(seed)
        self.house = bpy.data.collections.new(name); bpy.context.scene.collection.children.link(self.house)
        self.doorc = bpy.data.collections.new(name + "_door"); bpy.context.scene.collection.children.link(self.doorc)
        self.rotorc = bpy.data.collections.new(name + "_rotor"); bpy.context.scene.collection.children.link(self.rotorc)
        self.rotor = None   # (hub position, rpm) when the building has turning sails
        self.colliders = []

    # -- primitives -------------------------------------------------------------------------
    def _obj(self, bm, mat, col):
        mesh = bpy.data.meshes.new(self.name)
        bm.to_mesh(mesh); bm.free()
        mesh.materials.append(self.mats[mat])
        ob = bpy.data.objects.new(self.name + "_part", mesh)
        (col or self.house).objects.link(ob)
        return ob

    def box(self, x0, y0, z0, x1, y1, z1, mat, col=None, collide=False):
        x0, x1 = min(x0, x1), max(x0, x1); y0, y1 = min(y0, y1), max(y0, y1); z0, z1 = min(z0, z1), max(z0, z1)
        if x1 - x0 < 1e-3 or y1 - y0 < 1e-3 or z1 - z0 < 1e-3:
            return
        bm = bmesh.new(); bmesh.ops.create_cube(bm, size=1.0)
        for v in bm.verts:
            v.co = Vector((x0 + (v.co.x + .5) * (x1 - x0), y0 + (v.co.y + .5) * (y1 - y0), z0 + (v.co.z + .5) * (z1 - z0)))
        self._obj(bm, mat, col)
        if collide and z0 < 1.5:
            self.colliders.append([round(x0, 3), round(-y1, 3), round(x1, 3), round(-y0, 3)])

    def beam(self, a, b, w, d, mat, normal):
        """A square timber from point a to b (3D), w across, d deep along `normal`."""
        a, b, n = Vector(a), Vector(b), Vector(normal).normalized()
        axis = (b - a); L = axis.length; axis.normalize()
        side = axis.cross(n).normalized()
        bm = bmesh.new(); bmesh.ops.create_cube(bm, size=1.0)
        M = Matrix((side, n, axis)).transposed()  # columns: side, normal, axis
        for v in bm.verts:
            local = Vector((v.co.x * w, v.co.y * d, (v.co.z + .5) * L))
            v.co = a + M @ local
        return self._obj(bm, mat, None)

    def poly_prism(self, pts, axis, a0, a1, mat):
        """Extrude a polygon in the plane normal to `axis` ('x' or 'y') from a0 to a1. pts: (u, z)."""
        bm = bmesh.new()
        def P(u, z, a): return (a, u, z) if axis == "x" else (u, a, z)
        A = [bm.verts.new(P(u, z, a0)) for u, z in pts]
        B = [bm.verts.new(P(u, z, a1)) for u, z in pts]
        bm.faces.new(A[::-1]); bm.faces.new(B)
        n = len(pts)
        for i in range(n):
            j = (i + 1) % n
            bm.faces.new((A[i], A[j], B[j], B[i]))
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        self._obj(bm, mat, None)

    # -- walls ------------------------------------------------------------------------------
    # A wall is described by its side ('front','back','left','right'), the outer plane, the span along it
    # (u0..u1), its height (z0..z1) and openings [(kind, u_center, width, z_lo, z_hi)].
    def wall(self, side, plane, u0, u1, z0, z1, openings, mat, collide=True):
        def wb(ua, ub, za, zb, c):
            if side in ("front", "back"):
                s = -1 if side == "front" else 1
                self.box(ua, s * plane, za, ub, s * (plane - T), zb, mat, collide=c)
            else:
                s = -1 if side == "left" else 1
                self.box(s * plane, ua, za, s * (plane - T), ub, zb, mat, collide=c)
        ops = sorted(openings, key=lambda o: o[1])
        cuts = [u0]
        for o in ops: cuts += [o[1] - o[2] / 2, o[1] + o[2] / 2]
        cuts.append(u1)
        for i in range(0, len(cuts), 2):
            wb(cuts[i], cuts[i + 1], z0, z1, collide)
        for kind, c, w, zl, zh in ops:
            wb(c - w / 2, c + w / 2, z0, max(z0, zl), collide and zl > .5)
            wb(c - w / 2, c + w / 2, min(z1, zh), z1, False)

    def face_box(self, side, plane, ua, ub, za, zb, d0, d1, mat, col=None):
        """Box on a wall's outer face: d0..d1 is the distance outward from the outer plane (negative = into it)."""
        if side == "front": self.box(ua, -plane - d0, za, ub, -plane - d1, zb, mat, col)
        elif side == "back": self.box(ua, plane + d0, za, ub, plane + d1, zb, mat, col)
        elif side == "left": self.box(-plane - d0, ua, za, -plane - d1, ub, zb, mat, col)
        else: self.box(plane + d0, ua, za, plane + d1, ub, zb, mat, col)

    def face_point(self, side, plane, u, z, d):
        if side == "front": return (u, -plane - d, z)
        if side == "back": return (u, plane + d, z)
        if side == "left": return (-plane - d, u, z)
        return (plane + d, u, z)

    def normal(self, side):
        return {"front": (0, -1, 0), "back": (0, 1, 0), "left": (-1, 0, 0), "right": (1, 0, 0)}[side]

    # -- surface styles ---------------------------------------------------------------------
    def stones(self, side, plane, u0, u1, z0, z1, openings, light=False):
        """Rubble courses proud of the face, skipping openings; quoins at the ends."""
        z = z0
        course = 0
        while z < z1 - .05:
            h = min(self.rng.uniform(.28, .4), z1 - z)
            u = u0 + (0 if course % 2 == 0 else -self.rng.uniform(.15, .3))
            while u < u1:
                L = self.rng.uniform(.35, .75)
                a, b = max(u, u0), min(u + L, u1)
                hole = any(a < o[1] + o[2] / 2 + .02 and b > o[1] - o[2] / 2 - .02 and z < o[4] and z + h > o[3] for o in openings)
                if b - a > .12 and not hole:
                    mat = self.rng.choice(["Stone", "Stone", "Stone_Light", "Stone_Dark"]) if not light else \
                        self.rng.choice(["Stone_Light", "Stone_Light", "Stone"])
                    self.face_box(side, plane, a + .025, b - .025, z + .025, z + h - .025, -.01, self.rng.uniform(.03, .07), mat)
                u += L
            z += h; course += 1
        for end in (u0, u1):  # quoins: big alternating corner stones
            zz = z0; k = 0
            while zz < z1 - .1:
                h = min(.45, z1 - zz); L = .55 if k % 2 == 0 else .35
                a, b = (end, end + L) if end == u0 else (end - L, end)
                self.face_box(side, plane, a, b, zz + .02, zz + h - .02, -.01, .09, "Stone_Light")
                zz += h; k += 1

    def timber_frame(self, side, plane, u0, u1, z0, z1, openings, braces=True):
        """Half-timbering on a plastered face: posts, sill, rail, plate, studs and diagonal braces."""
        n = self.normal(side)
        d = (.0, .06)
        self.face_box(side, plane, u0, u1, z0, z0 + .2, *d, "Timber")          # sill beam
        self.face_box(side, plane, u0, u1, z1 - .22, z1, *d, "Timber")         # top plate
        for u in (u0, u1):
            self.face_box(side, plane, u - .1 if u == u1 else u, u if u == u1 else u + .1, z0, z1, *d, "Timber")
        rail = WIN_LO - .05
        # rail between openings at window-sill height
        cuts = [u0]
        for o in sorted(openings, key=lambda o: o[1]):
            if o[0] == "door":
                cuts += [o[1] - o[2] / 2 - .12, o[1] + o[2] / 2 + .12]
        cuts.append(u1)
        for i in range(0, len(cuts), 2):
            self.face_box(side, plane, cuts[i], cuts[i + 1], rail - .08, rail + .08, *d, "Timber")
        # posts beside every opening
        for kind, c, w, zl, zh in openings:
            for u in (c - w / 2 - .12, c + w / 2):
                self.face_box(side, plane, u, u + .12, z0, z1, *d, "Timber")
            if kind == "window":
                self.face_box(side, plane, c - w / 2 - .12, c + w / 2 + .12, zh, zh + .12, *d, "Timber")
        # studs and braces in the bays without openings
        span = u1 - u0
        nb = max(2, round(span / 1.3))
        for i in range(1, nb):
            u = u0 + span * i / nb
            if any(abs(u - o[1]) < o[2] / 2 + .3 for o in openings): continue
            self.face_box(side, plane, u - .06, u + .06, z0, z1, *d, "Timber")
        if braces:
            for end, sgn in ((u0 + .1, 1), (u1 - .1, -1)):
                bu = end + sgn * 1.1
                if any(abs(bu - o[1]) < o[2] / 2 + .2 or abs(end - o[1]) < o[2] / 2 + .2 for o in openings):
                    continue
                a = self.face_point(side, plane, end, z0 + .2, .03)
                b = self.face_point(side, plane, bu, rail, .03)
                self.beam(a, b, .13, .06, "Timber", n)
                a = self.face_point(side, plane, end, z1 - .22, .03)
                b = self.face_point(side, plane, bu, rail + .08, .03)
                self.beam(a, b, .13, .06, "Timber", n)

    def planks(self, side, plane, u0, u1, z0, z1, openings):
        u = u0
        k = 0
        while u < u1 - .02:
            w = min(self.rng.uniform(.22, .32), u1 - u)
            mat = "Wood" if k % 3 else "Plank_Dark"
            segs = [(z0, z1)]
            for kind, c, ow, zl, zh in openings:
                if u < c + ow / 2 and u + w > c - ow / 2:
                    segs = [(a, b) for a0, b0 in segs for a, b in ((a0, min(b0, zl)), (max(a0, zh), b0)) if b - a > .05]
            for a, b in segs:
                self.face_box(side, plane, u + .012, u + w - .012, a, b, -.01, .04, mat)
            u += w; k += 1
        for zz in (z0 + .3, z1 - .25):  # horizontal battens
            self.face_box(side, plane, u0, u1, zz - .07, zz + .07, .04, .09, "Timber")

    def window(self, side, plane, c, w, zl, zh, shutters=True):
        self.face_box(side, plane, c - w / 2 - .1, c + w / 2 + .1, zl - .1, zl, -.05, .1, "Wood")  # sill
        self.face_box(side, plane, c - w / 2 - .1, c + w / 2 + .1, zh, zh + .14, -.05, .07, "Timber")  # lintel
        for u in (c - w / 2 - .08, c + w / 2):
            self.face_box(side, plane, u, u + .08, zl, zh, -.05, .05, "Wood")
        # mullion bars set back in the hole (no glass; medieval)
        mid = -T / 2
        self.face_box(side, plane, c - .035, c + .035, zl, zh, mid - .03, mid + .03, "Timber")
        self.face_box(side, plane, c - w / 2, c + w / 2, (zl + zh) / 2 - .035, (zl + zh) / 2 + .035, mid - .03, mid + .03, "Timber")
        if shutters:
            for sgn in (-1, 1):
                ua = c + sgn * (w / 2 + .1)
                ub = ua + sgn * (w / 2)
                self.face_box(side, plane, min(ua, ub), max(ua, ub), zl - .02, zh + .02, .05, .1, "Wood_Light")
                for zz in (zl + .15, zh - .15):
                    self.face_box(side, plane, min(ua, ub) + .03, max(ua, ub) - .03, zz - .04, zz + .04, .1, .12, "Iron")

    def door_frame(self, side, plane, c, mat="Timber"):
        self.face_box(side, plane, c - DOOR_W / 2 - .16, c - DOOR_W / 2, 0, DOOR_H + .05, -.05, .08, mat)
        self.face_box(side, plane, c + DOOR_W / 2, c + DOOR_W / 2 + .16, 0, DOOR_H + .05, -.05, .08, mat)
        self.face_box(side, plane, c - DOOR_W / 2 - .3, c + DOOR_W / 2 + .3, DOOR_H, DOOR_H + .28, -.05, .1, mat)

    def door(self, plane, c):
        """Plank door with iron straps, in its own collection, origin at the hinge (left edge, wall centre)."""
        col = self.doorc
        DW, DH, DT = DOOR_W - .04, DOOR_H - .03, .1
        n = 5
        for i in range(n):
            w = DW / n
            self.box(i * w + .006, -DT / 2, 0, (i + 1) * w - .006, DT / 2, DH, "Plank_Dark" if i % 2 else "Wood", col)
        for z in (.45, DH / 2, DH - .45):
            self.box(.04, -DT / 2 - .03, z - .06, DW - .25, -DT / 2, z + .06, "Iron", col)       # strap hinges
            self.box(.04, DT / 2, z - .1, DW - .04, DT / 2 + .05, z + .1, "Wood", col)          # inside ledges
        self.box(DW - .28, -DT / 2 - .12, 1.4, DW - .2, -DT / 2 - .03, 1.62, "Iron", col)      # ring pull
        self.box(DW - .28, DT / 2 + .05, 1.4, DW - .2, DT / 2 + .14, 1.62, "Iron", col)
        self.door_at = (c - DOOR_W / 2 + .02, -(plane - T / 2), 0.0)

    # -- roof -------------------------------------------------------------------------------
    def roof(self, ridge, half_len, half_span, eave_z, peak, over, style, end_over=None):
        """Gable roof. ridge: 'x' or 'y'. half_len along the ridge, half_span across it."""
        end_over = over if end_over is None else end_over
        thick = {"thatch": .55, "tile": .22, "slate": .18}[style]
        main, alt = {"thatch": ("Thatch", "Thatch_Dark"), "tile": ("Tile", "Tile_Dark"), "slate": ("Slate", "Slate_Light")}[style]
        slope = (peak - eave_z) / half_span
        L = half_len + end_over
        for s in (-1, 1):
            run = half_span + over
            ez = peak - slope * run
            # profile in (v, z) across the ridge: top eave, top ridge, bottom ridge, bottom eave
            ang = math.atan(slope)
            nz, nv = math.cos(ang), s * math.sin(ang)
            pts = [(s * run, ez), (s * .01, peak), (s * .01 - nv * thick, peak - nz * thick), (s * run - nv * thick, ez - nz * thick)]
            if s > 0: pts = pts[::-1]
            if ridge == "x":
                self.poly_prism(pts, "x", -L, L, main)
            else:
                self.poly_prism([(v, z) for v, z in pts], "y", -L, L, main)
            self.cover(ridge, s, L, run, ez, peak, ang, style)
        # ridge cap
        cap = .45 if style == "thatch" else .16
        if ridge == "x": self.box(-L - .02, -cap, peak - .1, L + .02, cap, peak + cap * .8, alt if style == "thatch" else "Timber" if style == "tile" else "Slate_Light")
        else: self.box(-cap, -L - .02, peak - .1, cap, L + .02, peak + cap * .8, alt if style == "thatch" else "Timber" if style == "tile" else "Slate_Light")
        if style == "thatch":  # thick rounded eave lip
            for s in (-1, 1):
                run = half_span + over; ez = peak - slope * run
                if ridge == "x": self.box(-L, s * run - .25, ez - .2, L, s * run + .05 * s, ez + .1, "Thatch_Dark")
                else: self.box(s * run - .25, -L, ez - .2, s * run + .05 * s, L, ez + .1, "Thatch_Dark")
        return slope

    def cover(self, ridge, s, L, run, ez, peak, ang, style):
        """Lay individual tiles / slates / thatch bundles over one roof side, staggered and jittered."""
        nrm = Vector((0, s * math.sin(ang), math.cos(ang))) if ridge == "x" else Vector((s * math.sin(ang), 0, math.cos(ang)))
        def P(u, t, lift):
            v = s * run * (1 - t); z = ez + (peak - ez) * t
            p = Vector((u, v, z)) if ridge == "x" else Vector((v, u, z))
            return p + nrm * lift
        if style == "thatch":
            # Stepped thick layers, each a full-length rounded mass with its lip showing, and straw streaks
            # running down the slope on top.
            layers = 4
            for k in range(layers):
                t0 = k / layers - (.04 if k == 0 else 0)
                d = .3
                lift = .12 + k * .16 + d / 2
                ob = self.beam(P(0, t0, lift) - Vector((0, 0, 0)), P(0, 1.0, lift), 2 * L + .1, d,
                               ["Thatch", "Thatch_Light", "Thatch", "Thatch_Light"][k], nrm)
                # beam runs along the slope; its width spans the ridge length
                m = ob.modifiers.new("soft", "BEVEL"); m.width = .13; m.segments = 3
                t1 = (k + 1) / layers if k < layers - 1 else 1.0
                top = .12 + k * .16 + d + .012
                for i in range(int(2 * L * 14)):
                    u = self.rng.uniform(-L + .1, L - .1)
                    a0 = self.rng.uniform(max(0, t0 + .02), t1 - .05); a1 = min(t1, a0 + self.rng.uniform(.05, .14))
                    self.beam(P(u, a0, top), P(u, a1, top), self.rng.uniform(.035, .06), .025,
                              self.rng.choice(["Thatch_Dark", "Thatch_Dark", "Thatch_Light"]), nrm)
            return
        if style == "thatch":  # long thick courses, low contrast, bevelled soft below
            rows, wmin, wmax, depth, mats = 6, 1.4, 2.6, (.26, .34), ["Thatch", "Thatch", "Thatch", "Thatch_Dark", "Thatch_Light"]
        elif style == "tile":
            rows, wmin, wmax, depth, mats = 14, .36, .4, (.05, .07), ["Tile", "Tile", "Tile_Dark"]
        else:
            rows, wmin, wmax, depth, mats = 15, .3, .5, (.035, .05), ["Slate", "Slate", "Slate_Light"]
        overlap = .7 if style == "thatch" else .3
        for r in range(rows):
            t0 = r / rows; t1 = min(1.0, (r + 1 + overlap) / rows)
            u = -L - (wmax * .5 if r % 2 else 0)
            while u < L:
                w = self.rng.uniform(wmin, wmax)
                a, b2 = max(u, -L), min(u + w, L)
                if b2 - a > .08:
                    d = self.rng.uniform(*depth)
                    lift = .01 + d / 2 + (r % 2) * .015 + (.04 if style == "thatch" else 0)
                    gap = .015 if style != "thatch" else 0
                    c = (a + b2) / 2
                    tt0 = t0 - (self.rng.uniform(0, .02) if style != "thatch" else self.rng.uniform(.0, .05))
                    ob = self.beam(P(c, max(0, tt0) - (.03 if r == 0 else 0), lift), P(c, t1, lift), (b2 - a) - gap + (.08 if style == "thatch" else 0), d,
                                   self.rng.choice(mats), nrm)
                    if style == "thatch":
                        m = ob.modifiers.new("soft", "BEVEL"); m.width = .1; m.segments = 2
                u += w

    def gable(self, ridge, end_plane, half_span, eave_z, peak, mat):
        """Triangular wall at both ridge ends, inside the roof."""
        pts = [(-half_span, eave_z), (half_span, eave_z), (0, peak - .2)]
        axis = "x" if ridge == "x" else "y"
        for s in (-1, 1):
            a0, a1 = s * end_plane, s * (end_plane - T)
            self.poly_prism(pts, axis, min(a0, a1), max(a0, a1), mat)

    def gable_timber(self, ridge, end_plane, half_span, eave_z, peak):
        for s in (-1, 1):
            side = ("left" if s < 0 else "right") if ridge == "x" else ("front" if s < 0 else "back")
            n = self.normal(side)
            top = peak - .25
            self.face_box(side, end_plane, -.07, .07, eave_z, top, 0, .06, "Timber")
            for sg in (-1, 1):
                a = self.face_point(side, end_plane, sg * half_span * .9, eave_z + .05, .03)
                b = self.face_point(side, end_plane, 0, top, .03)
                self.beam(a, b, .14, .06, "Timber", n)
                a = self.face_point(side, end_plane, sg * half_span * .45, eave_z, .03)
                b = self.face_point(side, end_plane, sg * half_span * .15, eave_z + (top - eave_z) * .7, .03)
                self.beam(a, b, .11, .06, "Timber", n)

    def chimney(self, x0, y0, x1, y1, top):
        self.box(x0, y0, 0, x1, y1, top, "Stone")
        self.box(x0 - .1, y0 - .1, top, x1 + .1, y1 + .1, top + .15, "Stone_Light")
        self.box(x0 + .2, y0 + .2, top + .15, x1 - .2, y1 - .2, top + .4, "Stone_Dark")
        # rubble courses on all four faces
        z = 0; k = 0
        while z < top - .1:
            h = min(self.rng.uniform(.25, .38), top - z)
            for face in range(4):
                lo_, hi_ = (x0, x1) if face < 2 else (y0, y1)
                u = lo_ - (self.rng.uniform(.1, .25) if k % 2 else 0)
                while u < hi_:
                    L = self.rng.uniform(.3, .6); a, b2 = max(u, lo_), min(u + L, hi_)
                    if b2 - a > .1:
                        m = self.rng.choice(["Stone", "Stone_Light", "Stone_Dark", "Stone"])
                        e = self.rng.uniform(.03, .06)
                        if face == 0: self.box(a + .02, y0 - e, z + .02, b2 - .02, y0 + .01, z + h - .02, m)
                        elif face == 1: self.box(a + .02, y1 - .01, z + .02, b2 - .02, y1 + e, z + h - .02, m)
                        elif face == 2: self.box(x0 - e, a + .02, z + .02, x0 + .01, b2 - .02, z + h - .02, m)
                        else: self.box(x1 - .01, a + .02, z + .02, x1 + e, b2 - .02, z + h - .02, m)
                    u += L
            z += h; k += 1

    def hearth(self, side, plane, c):
        """Inside fireplace against a side wall (left/right), centred at u = c."""
        s = -1 if side == "left" else 1
        inner = s * (plane - T)
        x_in = inner - s * .75
        self.box(inner, c - 1.0, 0, x_in - s * .15, c + 1.0, .2, "Stone", collide=True)
        self.box(inner, c - .9, .2, inner - s * .2, c + .9, 2.4, "Stone")
        self.box(inner, c - .9, .2, x_in, c - .7, 1.4, "Stone")
        self.box(inner, c + .7, .2, x_in, c + .9, 1.4, "Stone")
        self.box(inner, c - .95, 1.4, x_in - s * .1, c + .95, 1.6, "Stone_Light")
        self.box(inner, c - .8, 1.6, x_in + s * .15, c + .8, 3.2, "Stone")
        for i, y in enumerate((-.3, 0, .3)):
            self.box(inner - s * .25, c + y - .1, .22, x_in + s * .1, c + y + .1, .42, "Wood")
        self.box(inner - s * .25, c - .45, .2, x_in + s * .1, c + .45, .24, "Ember")

    # -- furniture (baked into the house; each piece collides) -------------------------------
    def solid(self, x0, y0, x1, y1):
        self.colliders.append([round(min(x0, x1), 3), round(-max(y0, y1), 3), round(max(x0, x1), 3), round(-min(y0, y1), 3)])

    def bed(self, x0, y0, x1, y1, head):
        """Wooden bed in the rectangle; head: '+y', '-y', '+x' or '-x' (the wall its headboard is against)."""
        W = (x1 - x0) if head in ("+y", "-y") else (y1 - y0)
        L = (y1 - y0) if head in ("+y", "-y") else (x1 - x0)
        def P(a, b):
            if head == "+y": return (x0 + a, y0 + b)
            if head == "-y": return (x0 + a, y1 - b)
            if head == "+x": return (x0 + b, y0 + a)
            return (x1 - b, y0 + a)
        def R(a0, a1, b0, b1, z0, z1, mat):
            p, q = P(a0, b0), P(a1, b1)
            self.box(p[0], p[1], z0, q[0], q[1], z1, mat)
        for a in (0, W - .15):
            R(a, a + .15, 0, .15, 0, .95, "Timber")             # foot posts
            R(a, a + .15, L - .15, L, 0, 1.65, "Timber")        # head posts
            R(a, a + .15, .15, L - .15, .3, .55, "Wood")         # side rails
        R(.15, W - .15, L - .12, L - .03, .45, 1.45, "Wood")     # headboard
        R(.15, W - .15, .03, .12, .3, .85, "Wood")               # footboard
        R(.1, W - .1, .12, L - .12, .55, .82, "Wool")            # mattress
        R(.05, W - .05, .1, L * .64, .5, .9, "Cloth")            # blanket, draped over the sides
        R(.06, W - .06, L * .64 - .25, L * .64, .82, .93, "Cloth")  # folded edge
        R(.25, W - .25, L - .8, L - .22, .82, 1.04, "Wool")      # pillow
        self.solid(x0, y0, x1, y1)

    def chest(self, x0, y0, x1, y1):
        self.box(x0 + .03, y0 + .03, 0, x1 - .03, y1 - .03, .68, "Wood")
        self.box(x0, y0, .68, x1, y1, .9, "Plank_Dark")
        long_x = (x1 - x0) >= (y1 - y0)
        for t in (.2, .8):
            if long_x:
                x = x0 + (x1 - x0) * t
                self.box(x - .05, y0 - .02, 0, x + .05, y1 + .02, .92, "Iron")
            else:
                y = y0 + (y1 - y0) * t
                self.box(x0 - .02, y - .05, 0, x1 + .02, y + .05, .92, "Iron")
        self.solid(x0, y0, x1, y1)

    def table(self, x0, y0, x1, y1):
        self.box(x0, y0, 1.12, x1, y1, 1.24, "Wood_Light")
        for x in (x0 + .1, x1 - .24):
            for y in (y0 + .1, y1 - .24):
                self.box(x, y, 0, x + .14, y + .14, 1.12, "Timber")
        if (x1 - x0) >= (y1 - y0): self.box(x0 + .2, (y0 + y1) / 2 - .05, .3, x1 - .2, (y0 + y1) / 2 + .05, .4, "Timber")
        else: self.box((x0 + x1) / 2 - .05, y0 + .2, .3, (x0 + x1) / 2 + .05, y1 - .2, .4, "Timber")
        cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
        self.box(cx - .25, cy - .2, 1.24, cx + .05, cy + .1, 1.36, "Pot")       # a bowl
        self.box(cx + .2, cy - .05, 1.24, cx + .55, cy + .2, 1.4, "Wood_Light")  # a loaf on a board
        self.box(cx + .15, cy - .1, 1.24, cx + .6, cy + .25, 1.27, "Wood")
        self.solid(x0, y0, x1, y1)

    def stool(self, cx, cy):
        self.box(cx - .26, cy - .26, .66, cx + .26, cy + .26, .76, "Wood_Light")
        for dx, dy in ((-.18, -.18), (.12, -.18), (-.18, .12), (.12, .12)):
            self.box(cx + dx, cy + dy, 0, cx + dx + .07, cy + dy + .07, .66, "Timber")

    def cupboard(self, x0, y0, x1, y1, h=2.2):
        """Open shelves against a wall, with pots and a jug."""
        long_x = (x1 - x0) >= (y1 - y0)
        if long_x:
            self.box(x0, y0, 0, x0 + .08, y1, h, "Wood"); self.box(x1 - .08, y0, 0, x1, y1, h, "Wood")
        else:
            self.box(x0, y0, 0, x1, y0 + .08, h, "Wood"); self.box(x0, y1 - .08, 0, x1, y1, h, "Wood")
        for z in (.1, .8, 1.5, h - .08):
            self.box(x0, y0, z, x1, y1, z + .07, "Plank_Dark")
        for z in (.87, 1.57):
            n = 3
            for k in range(n):
                t = (k + .5) / n
                if long_x: cx, cy = x0 + (x1 - x0) * t, (y0 + y1) / 2
                else: cx, cy = (x0 + x1) / 2, y0 + (y1 - y0) * t
                hgt = self.rng.uniform(.25, .45)
                self.box(cx - .12, cy - .12, z, cx + .12, cy + .12, z + hgt, self.rng.choice(["Pot", "Pot", "Stone_Light"]))
        self.solid(x0, y0, x1, y1)

    def cone(self, x, y, z0, z1, r0, r1, mat, seg=8, col=None, rot=math.pi / 8):
        bm = bmesh.new()
        bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=seg, radius1=r0, radius2=max(r1, .001), depth=z1 - z0)
        bmesh.ops.rotate(bm, verts=bm.verts, cent=(0, 0, 0), matrix=Matrix.Rotation(rot, 3, "Z"))
        bmesh.ops.translate(bm, verts=bm.verts, vec=(x, y, (z0 + z1) / 2))
        return self._obj(bm, mat, col)

    def floor(self, hw, hd):
        self.box(-hw + T, -hd + T, 0, hw - T, hd - T, FLOOR, "Wood_Light")
        x = -hw + T + .45
        while x < hw - T - .05:
            self.box(x - .015, -hd + T, FLOOR, x + .015, hd - T, FLOOR + .006, "Wood")
            x += .45

    def plinth(self, hw, hd, h, door_u):
        for side, plane, u0, u1 in (("front", hd, -hw, hw), ("back", hd, -hw, hw), ("left", hw, -hd, hd), ("right", hw, -hd, hd)):
            if side == "front":
                self.face_box(side, plane, u0 - .1, door_u - DOOR_W / 2 - .16, 0, h, -.12, .1, "Stone")
                self.face_box(side, plane, door_u + DOOR_W / 2 + .16, u1 + .1, 0, h, -.12, .1, "Stone")
            else:
                self.face_box(side, plane, u0 - .1, u1 + .1, 0, h, -.12, .1, "Stone")
        self.box(door_u - DOOR_W / 2 - .2, -hd - .6, 0, door_u + DOOR_W / 2 + .2, -hd + T, FLOOR + .02, "Stone_Light")


# ---- The five houses -------------------------------------------------------------------------------

def house_common(b, hw, hd, wall_h, front_ops, back_ops, left_ops, right_ops, wall_mat):
    b.floor(hw, hd)
    b.wall("front", hd, -hw, hw, 0, wall_h, front_ops, wall_mat)
    b.wall("back", hd, -hw, hw, 0, wall_h, back_ops, wall_mat)
    b.wall("left", hw, -hd + T, hd - T, 0, wall_h, left_ops, wall_mat)
    b.wall("right", hw, -hd + T, hd - T, 0, wall_h, right_ops, wall_mat)
    # tie beams inside
    for x in (-hw * .5, hw * .5):
        b.box(x - .1, -hd + T, wall_h - .45, x + .1, hd - T, wall_h - .25, "Timber")


def W(c, w=WIN_W, lo=WIN_LO, hi=WIN_HI): return ("window", c, w, lo, hi)
def D(c): return ("door", c, DOOR_W, 0, DOOR_H)


def thatched_cottage(b):
    hw, hd, wh, peak = 3.4, 2.5, 3.7, 7.6
    fo = [D(-.6), W(1.9)]; bo = [W(-1.2)]; lo = [W(0)]; ro = []
    house_common(b, hw, hd, wh, fo, bo, lo, ro, "Plaster")
    b.plinth(hw, hd, .5, -.6)
    for side, plane, u0, u1, ops in (("front", hd, -hw, hw, fo), ("back", hd, -hw, hw, bo), ("left", hw, -hd, hd, lo), ("right", hw, -hd, hd, ro)):
        b.timber_frame(side, plane, u0, u1, .5, wh, ops)
    for side, plane, ops in (("front", hd, fo), ("back", hd, bo), ("left", hw, lo)):
        for o in ops:
            if o[0] == "window": b.window(side, plane, o[1], o[2], o[3], o[4])
    b.door_frame("front", hd, -.6); b.door(hd, -.6)
    b.gable("x", hw, hd, wh, peak, "Plaster"); b.gable_timber("x", hw, hd, wh, peak)
    b.roof("x", hw, hd, wh, peak, .55, "thatch", end_over=.5)
    b.chimney(hw, -.6, hw + .9, .6, peak + .7)
    b.hearth("right", hw, 0)


def stone_cottage(b):
    hw, hd, wh, peak = 3.3, 2.5, 3.6, 7.8
    fo = [D(.5), W(-1.7)]; bo = [W(1.0)]; lo = []; ro = [W(0)]
    house_common(b, hw, hd, wh, fo, bo, lo, ro, "Stone")
    for side, plane, u0, u1, ops in (("front", hd, -hw, hw, fo), ("back", hd, -hw, hw, bo), ("left", hw, -hd, hd, lo), ("right", hw, -hd, hd, ro)):
        b.stones(side, plane, u0, u1, 0, wh, ops)
    for side, plane, ops in (("front", hd, fo), ("back", hd, bo), ("right", hw, ro)):
        for o in ops:
            if o[0] == "window": b.window(side, plane, o[1], o[2], o[3], o[4], shutters=True)
    b.door_frame("front", hd, .5, mat="Stone_Light"); b.door(hd, .5)
    b.gable("x", hw, hd, wh, peak, "Stone")
    for side in ("left", "right"):  # stone courses on the gables, stepping in with the slope
        z = wh
        while z < peak - .5:
            half = hd * (peak - .2 - z) / (peak - .2 - wh) - .15
            if half > .3: b.stones(side, hw, -half, half, z, min(z + .4, peak), [])
            z += .4
    b.roof("x", hw, hd, wh, peak, .4, "slate", end_over=.25)
    b.chimney(-hw - .9, -.7, -hw, .7, peak + .8)
    b.hearth("left", hw, 0)


def jettied_townhouse(b):
    hw, hd, wh, up, J, peak = 3.2, 2.4, 3.5, 6.6, .45, 9.6
    fo = [D(-1.0), W(1.3)]; bo = [W(0)]; lo = [W(-.6)]; ro = []
    house_common(b, hw, hd, wh, fo, bo, lo, ro, "Stone")
    for side, plane, u0, u1, ops in (("front", hd, -hw, hw, fo), ("back", hd, -hw, hw, bo), ("left", hw, -hd, hd, lo), ("right", hw, -hd, hd, ro)):
        b.stones(side, plane, u0, u1, 0, wh, ops)
    for side, plane, ops in (("front", hd, fo), ("back", hd, bo), ("left", hw, lo)):
        for o in ops:
            if o[0] == "window": b.window(side, plane, o[1], o[2], o[3], o[4], shutters=False)
    b.door_frame("front", hd, -1.0); b.door(hd, -1.0)
    b.box(-hw + T, -hd + T, wh - .05, hw - T, hd - T, wh + .15, "Wood")   # ceiling of the ground room
    # joist ends carrying the jetty, front and back
    for s in (-1, 1):
        x = -hw + .2
        while x < hw:
            b.box(x - .1, s * hd, wh - .05, x + .1, s * (hd + J + .05), wh + .2, "Timber")
            x += .55
        b.box(-hw - .05, s * (hd + J - .02), wh + .2, hw + .05, s * (hd + J + .08), wh + .42, "Timber")
    # upper storey: plaster and timber, jettied front and back
    uhd = hd + J
    uf = [W(-1.4, .8, wh + 1.2, wh + 2.3), W(1.4, .8, wh + 1.2, wh + 2.3)]
    ub = [W(0, .8, wh + 1.2, wh + 2.3)]
    b.wall("front", uhd, -hw, hw, wh + .2, up, uf, "Plaster", collide=False)
    b.wall("back", uhd, -hw, hw, wh + .2, up, ub, "Plaster", collide=False)
    b.wall("left", hw, -uhd + T, uhd - T, wh + .2, up, [], "Plaster", collide=False)
    b.wall("right", hw, -uhd + T, uhd - T, wh + .2, up, [], "Plaster", collide=False)
    global WIN_LO
    saved = WIN_LO; WIN_LO = wh + 1.2
    for side, plane, u0, u1, ops in (("front", uhd, -hw, hw, uf), ("back", uhd, -hw, hw, ub), ("left", hw, -uhd, uhd, []), ("right", hw, -uhd, uhd, [])):
        b.timber_frame(side, plane, u0, u1, wh + .2, up, ops)
    WIN_LO = saved
    for side, ops in (("front", uf), ("back", ub)):
        for o in ops: b.window(side, uhd, o[1], o[2], o[3], o[4], shutters=True)
    # front-facing gable (ridge along y) over the jettied storey
    b.gable("y", uhd, hw, up, peak, "Plaster"); b.gable_timber("y", uhd, hw, up, peak)
    b.roof("y", uhd, hw, up, peak, .45, "tile", end_over=.35)
    b.chimney(hw, .4, hw + .8, 1.4, peak + .4)


def longhouse(b):
    hw, hd, wh, peak = 4.1, 2.5, 3.6, 7.6
    fo = [D(0), W(-2.6, .7), W(2.6, .7)]; bo = [W(-1.5, .7)]; lo = []; ro = [W(0, .7)]
    house_common(b, hw, hd, wh, fo, bo, lo, ro, "Wood")
    b.plinth(hw, hd, .35, 0)
    for side, plane, u0, u1, ops in (("front", hd, -hw, hw, fo), ("back", hd, -hw, hw, bo), ("left", hw, -hd, hd, lo), ("right", hw, -hd, hd, ro)):
        b.planks(side, plane, u0, u1, .35, wh, ops)
        for u in (u0, u1):  # corner posts
            b.face_box(side, plane, u - .12 if u == u1 else u - .05, u + .05 if u == u1 else u + .12, 0, wh + .1, .02, .16, "Timber")
    for side, plane, ops in (("front", hd, fo), ("back", hd, bo), ("right", hw, ro)):
        for o in ops:
            if o[0] == "window": b.window(side, plane, o[1], o[2], o[3], o[4], shutters=True)
    b.door_frame("front", hd, 0); b.door(hd, 0)
    b.gable("x", hw, hd, wh, peak, "Wood")
    for side in ("left", "right"):  # vertical boards on the gables
        u = -hd
        while u < hd:
            ztop = wh + (peak - .3 - wh) * (1 - abs(u + .13) / hd)
            if ztop > wh + .1: b.face_box(side, hw, u + .012, u + .25, wh, ztop, -.01, .04, "Plank_Dark" if int(u * 4) % 2 else "Wood")
            u += .26
    b.roof("x", hw, hd, wh, peak, .5, "thatch", end_over=.6)
    b.box(-.5, -.45, peak + .1, .5, .45, peak + .7, "Thatch_Dark")          # smoke louvre on the ridge
    b.box(-.4, -.5, peak + .7, .4, .5, peak + .85, "Thatch")
    # crossed gable horns (a carved touch on longhouses)
    for s in (-1, 1):
        x = s * (hw + .6)
        b.beam((x, -1.2, peak - .9), (x, .35, peak + .6), .14, .12, "Timber", (s, 0, 0))
        b.beam((x, 1.2, peak - .9), (x, -.35, peak + .6), .14, .12, "Timber", (s, 0, 0))
    # an open hearth in the middle of the floor, ringed by stones
    for i in range(10):
        a = i / 10 * math.tau
        b.box(math.cos(a) * .7 - .14, 1.0 + math.sin(a) * .7 - .14, 0, math.cos(a) * .7 + .14, 1.0 + math.sin(a) * .7 + .14, .22, "Stone_Light")
    b.box(-.35, .65, FLOOR, .35, 1.35, .1, "Ember")


def farmhouse_shed(b):
    hw, hd, wh, peak = 3.3, 2.5, 3.8, 7.7
    fo = [D(-1.1), W(1.4)]; bo = [W(0)]; lo = [W(.3)]; ro = []
    house_common(b, hw, hd, wh, fo, bo, lo, ro, "Plaster")
    b.plinth(hw, hd, .7, -1.1)
    for side, plane, u0, u1, ops in (("front", hd, -hw, hw, fo), ("back", hd, -hw, hw, bo), ("left", hw, -hd, hd, lo), ("right", hw, -hd, hd, ro)):
        b.timber_frame(side, plane, u0, u1, .7, wh, ops, braces=True)
    for side, plane, ops in (("front", hd, fo), ("back", hd, bo), ("left", hw, lo)):
        for o in ops:
            if o[0] == "window": b.window(side, plane, o[1], o[2], o[3], o[4], shutters=True)
    b.door_frame("front", hd, -1.1); b.door(hd, -1.1)
    # flower box under the front window
    b.box(1.4 - .55, -hd - .35, WIN_LO - .45, 1.4 + .55, -hd - .02, WIN_LO - .15, "Wood")
    for i in range(5):
        b.box(1.0 + i * .2, -hd - .3, WIN_LO - .15, 1.12 + i * .2, -hd - .08, WIN_LO + .05, "Thatch" if i % 2 else "Tile")
    b.gable("x", hw, hd, wh, peak, "Plaster"); b.gable_timber("x", hw, hd, wh, peak)
    b.roof("x", hw, hd, wh, peak, .5, "tile", end_over=.4)
    b.chimney(-hw - .85, .2, -hw, 1.3, peak + .6)
    b.hearth("left", hw, .75)
    # lean-to woodshed on the right: posts, a sloping plank roof, a stack of logs
    x0, x1 = hw, hw + 1.8
    for y in (-hd + .2, hd - .2):
        b.box(x1 - .2, y - .1, 0, x1, y + .1, 2.6, "Timber")
    b.beam((x0 + .05, -hd - .3, 3.5), (x1 + .4, -hd - .3, 2.55), .14, .14, "Timber", (0, -1, 0))
    b.beam((x0 + .05, hd + .3, 3.5), (x1 + .4, hd + .3, 2.55), .14, .14, "Timber", (0, 1, 0))
    y = -hd - .3
    while y < hd + .3:
        b.beam((x0 + .05, y + .14, 3.62), (x1 + .45, y + .14, 2.67), .27, .06, "Wood" if int(y * 4) % 2 else "Plank_Dark", (.35, 0, 1))
        y += .28
    for row in range(4):
        for k in range(6 - row % 2):
            yy = -hd + .6 + k * .6 + (row % 2) * .3
            b.box(x0 + .15, yy - .25, .02 + row * .48, x1 - .3, yy + .25, .48 + row * .48, "Wood_Light" if (k + row) % 3 else "Wood")


def stone_thatch(b):
    hw, hd, wh, peak = 3.2, 2.5, 3.4, 7.4
    fo = [D(.9), W(-1.5)]; bo = [W(.5)]; lo = [W(0)]; ro = []
    house_common(b, hw, hd, wh, fo, bo, lo, ro, "Stone")
    for side, plane, u0, u1, ops in (("front", hd, -hw, hw, fo), ("back", hd, -hw, hw, bo), ("left", hw, -hd, hd, lo), ("right", hw, -hd, hd, ro)):
        b.stones(side, plane, u0, u1, 0, wh, ops)
    for side, plane, ops in (("front", hd, fo), ("back", hd, bo), ("left", hw, lo)):
        for o in ops:
            if o[0] == "window": b.window(side, plane, o[1], o[2], o[3], o[4], shutters=True)
    b.door_frame("front", hd, .9, mat="Stone_Light"); b.door(hd, .9)
    b.gable("x", hw, hd, wh, peak, "Stone")
    for side in ("left", "right"):
        z = wh
        while z < peak - .5:
            half = hd * (peak - .2 - z) / (peak - .2 - wh) - .15
            if half > .3: b.stones(side, hw, -half, half, z, min(z + .4, peak), [])
            z += .4
    b.roof("x", hw, hd, wh, peak, .55, "thatch", end_over=.45)
    b.chimney(hw, -.6, hw + .9, .6, peak + .6)
    b.hearth("right", hw, 0)


def tall_timber(b):
    hw, hd, wh, up, J, peak = 3.0, 2.4, 3.5, 6.6, .45, 9.4
    fo = [D(.8), W(-1.6)]; bo = [W(.6)]; lo = []; ro = [W(0)]
    house_common(b, hw, hd, wh, fo, bo, lo, ro, "Plaster")
    b.plinth(hw, hd, .5, .8)
    for side, plane, u0, u1, ops in (("front", hd, -hw, hw, fo), ("back", hd, -hw, hw, bo), ("left", hw, -hd, hd, lo), ("right", hw, -hd, hd, ro)):
        b.timber_frame(side, plane, u0, u1, .5, wh, ops)
    for side, plane, ops in (("front", hd, fo), ("back", hd, bo), ("right", hw, ro)):
        for o in ops:
            if o[0] == "window": b.window(side, plane, o[1], o[2], o[3], o[4], shutters=True)
    b.door_frame("front", hd, .8); b.door(hd, .8)
    b.box(-hw + T, -hd + T, wh - .05, hw - T, hd - T, wh + .15, "Wood")
    for s in (-1, 1):
        x = -hw + .2
        while x < hw:
            b.box(x - .1, s * hd, wh - .05, x + .1, s * (hd + J + .05), wh + .2, "Timber")
            x += .55
    uhd = hd + J
    uf = [W(-1.3, .8, wh + 1.2, wh + 2.3), W(1.3, .8, wh + 1.2, wh + 2.3)]
    ub = [W(0, .8, wh + 1.2, wh + 2.3)]
    b.wall("front", uhd, -hw, hw, wh + .2, up, uf, "Plaster", collide=False)
    b.wall("back", uhd, -hw, hw, wh + .2, up, ub, "Plaster", collide=False)
    b.wall("left", hw, -uhd + T, uhd - T, wh + .2, up, [], "Plaster", collide=False)
    b.wall("right", hw, -uhd + T, uhd - T, wh + .2, up, [], "Plaster", collide=False)
    global WIN_LO
    saved = WIN_LO; WIN_LO = wh + 1.2
    for side, plane, u0, u1, ops in (("front", uhd, -hw, hw, uf), ("back", uhd, -hw, hw, ub), ("left", hw, -uhd, uhd, []), ("right", hw, -uhd, uhd, [])):
        b.timber_frame(side, plane, u0, u1, wh + .2, up, ops)
    WIN_LO = saved
    for side, ops in (("front", uf), ("back", ub)):
        for o in ops: b.window(side, uhd, o[1], o[2], o[3], o[4], shutters=True)
    b.gable("x", hw, uhd, up, peak, "Plaster"); b.gable_timber("x", hw, uhd, up, peak)
    b.roof("x", hw, uhd, up, peak, .45, "slate", end_over=.35)
    b.chimney(-hw - .8, -.5, -hw, .5, peak + .5)
    b.hearth("left", hw, 0)


def plank_cabin(b):
    hw, hd, wh, peak = 3.0, 2.3, 3.5, 7.0
    fo = [D(-.4), W(1.5, .7)]; bo = [W(-1.0, .7)]; lo = [W(0, .7)]; ro = []
    house_common(b, hw, hd, wh, fo, bo, lo, ro, "Wood")
    b.plinth(hw, hd, .35, -.4)
    for side, plane, u0, u1, ops in (("front", hd, -hw, hw, fo), ("back", hd, -hw, hw, bo), ("left", hw, -hd, hd, lo), ("right", hw, -hd, hd, ro)):
        b.planks(side, plane, u0, u1, .35, wh, ops)
        for u in (u0, u1):
            b.face_box(side, plane, u - .12 if u == u1 else u - .05, u + .05 if u == u1 else u + .12, 0, wh + .1, .02, .16, "Timber")
    for side, plane, ops in (("front", hd, fo), ("back", hd, bo), ("left", hw, lo)):
        for o in ops:
            if o[0] == "window": b.window(side, plane, o[1], o[2], o[3], o[4], shutters=True)
    b.door_frame("front", hd, -.4); b.door(hd, -.4)
    b.gable("x", hw, hd, wh, peak, "Wood")
    for side in ("left", "right"):
        u = -hd
        while u < hd:
            ztop = wh + (peak - .3 - wh) * (1 - abs(u + .13) / hd)
            if ztop > wh + .1: b.face_box(side, hw, u + .012, u + .25, wh, ztop, -.01, .04, "Plank_Dark" if int(u * 4) % 2 else "Wood")
            u += .26
    b.roof("x", hw, hd, wh, peak, .5, "tile", end_over=.4)
    b.chimney(hw, -.5, hw + .8, .5, peak + .5)
    b.hearth("right", hw, 0)
    # a rain barrel and a bench by the door
    b.cone(-hw + .6, -hd - .7, 0, 1.1, .45, .42, "Wood", seg=10)
    b.box(.6, -hd - .75, .55, 1.0 + .9, -hd - .3, .65, "Wood_Light")
    for x in (.7, 1.75):
        b.box(x, -hd - .7, 0, x + .12, -hd - .35, .55, "Timber")


def windmill(b):
    """Stone tower, timber body, thatched cap; the sails are a separate model that turns (b.rotorc)."""
    # stone tower in courses, tapering
    z, k = 0.0, 0
    b.cone(0, 0, 0, .45, 3.05, 3.0, "Stone_Dark")
    while z < 7.0:
        h = .42
        r0 = 2.85 - .09 * z; r1 = 2.85 - .09 * (z + h)
        b.cone(0, 0, z, z + h, r0 + (.03 if k % 2 else 0), r1 + (.03 if k % 2 else 0), "Stone" if k % 2 else "Stone_Light")
        z += h; k += 1
    # door and small windows on the front (Blender -y)
    b.box(-.75, -2.9, 0, .75, -2.5, 3.0, "Stone_Light")
    b.box(-.6, -2.95, 0, .6, -2.55, 2.75, "Wood")
    for x in (-.35, .15):
        b.box(x, -2.99, 0, x + .2, -2.94, 2.75, "Plank_Dark")
    for z0 in (.6, 1.6, 2.4):
        b.box(-.6, -3.0, z0, .45, -2.95, z0 + .1, "Iron")
    for (x, z0) in ((0, 4.6), (0, 6.2)):
        b.box(x - .3, -2.75, z0, x + .3, -2.35, z0 + .7, "Timber")
        b.box(x - .22, -2.78, z0 + .08, x + .22, -2.7, z0 + .62, "Stone_Dark")
    # gallery around the body
    b.cone(0, 0, 7.0, 7.18, 3.1, 3.1, "Plank_Dark")
    for i in range(16):
        a = i / 16 * math.tau
        b.box(math.cos(a) * 2.95 - .06, math.sin(a) * 2.95 - .06, 7.18, math.cos(a) * 2.95 + .06, math.sin(a) * 2.95 + .06, 8.1, "Timber")
    for i in range(8):
        a0, a1 = i / 8 * math.tau, (i + 1) / 8 * math.tau
        p0 = (math.cos(a0) * 2.95, math.sin(a0) * 2.95, 8.0); p1 = (math.cos(a1) * 2.95, math.sin(a1) * 2.95, 8.0)
        b.beam(p0, p1, .1, .1, "Timber", (0, 0, 1))
    # timber body with corner battens
    b.cone(0, 0, 7.0, 10.3, 2.25, 1.95, "Wood")
    for i in range(8):
        a = i / 8 * math.tau
        b.beam((math.cos(a) * 2.27, math.sin(a) * 2.27, 7.0), (math.cos(a) * 1.97, math.sin(a) * 1.97, 10.3), .16, .1, "Timber", (math.cos(a), math.sin(a), 0))
    b.cone(0, 0, 10.2, 10.45, 2.35, 2.35, "Timber")
    # thatched cap
    ob = b.cone(0, 0, 10.4, 13.6, 2.6, .12, "Thatch", seg=12)
    m = ob.modifiers.new("soft", "BEVEL"); m.width = .12; m.segments = 2
    b.cone(0, 0, 13.4, 14.1, .25, .05, "Timber")
    # axle housing and axle toward the sails
    b.box(-.75, -2.75, 9.4, .75, -1.6, 11.0, "Wood")
    b.beam((-.85, -2.85, 10.95), (0, -2.85, 11.55), .1, 1.35, "Thatch_Dark", (0, 0, 1))
    b.beam((.85, -2.85, 10.95), (0, -2.85, 11.55), .1, 1.35, "Thatch_Dark", (0, 0, 1))
    HUB = (0.0, -3.25, 10.2)
    b.beam((0, -1.6, HUB[2]), (0, HUB[1] + .2, HUB[2]), .35, .35, "Timber", (0, 0, 1))
    # sails, built around the origin (the hub), in the x-z plane facing -y
    def sb(x0, y0, z0, x1, y1, z1, mat): b.box(x0, y0, z0, x1, y1, z1, mat, col=b.rotorc)
    def sbeam(p, q, w, d, mat, n=(0, -1, 0)):
        ob = b.beam(p, q, w, d, mat, n)
        for c in list(ob.users_collection): c.objects.unlink(ob)
        b.rotorc.objects.link(ob)
    sb(-.35, -.35, -.35, .35, .25, .35, "Timber")
    ob = b.cone(0, -.55, -.2, .2, .3, .1, "Iron", seg=8, col=b.rotorc)
    ob.rotation_euler = (math.pi / 2, 0, 0)
    for k in range(4):
        a = math.pi / 4 + k * math.pi / 2
        d = Vector((math.cos(a), 0, math.sin(a))); perp = Vector((-math.sin(a), 0, math.cos(a)))
        sbeam(d * .2, d * 6.6, .26, .2, "Timber")
        r0, r1, w0, w1 = 1.3, 6.3, .15, 1.55
        sbeam(d * r0 + perp * w1, d * r1 + perp * w1, .1, .1, "Wood", (0, -1, 0))
        sbeam(d * r1 + perp * w0, d * r1 + perp * w1, .1, .1, "Wood", (0, -1, 0))
        r = r0
        while r <= r1 + .01:
            sbeam(d * r + perp * w0 + Vector((0, -.05, 0)), d * r + perp * w1 + Vector((0, -.05, 0)), .06, .06, "Wood", (0, -1, 0))
            r += .5
        cloth = sbeam(d * (r0 + .05) + perp * ((w0 + w1) / 2) + Vector((0, .1, 0)), d * (r1 - .05) + perp * ((w0 + w1) / 2) + Vector((0, .1, 0)),
                      w1 - w0 - .05, .03, "Sailcloth", (0, -1, 0))
    b.rotor = (HUB, 5.0)


FURNISH = {
    "house_thatch": lambda b: (b.bed(-3.1, -.7, -1.6, 2.2, "+y"), b.chest(-3.05, -1.45, -2.05, -.8), b.table(0, .6, 1.4, 1.8),
                               b.stool(-.35, 1.2), b.stool(1.75, 1.2), b.cupboard(-1.4, 1.8, -.2, 2.2)),
    "house_stone": lambda b: (b.bed(1.5, -.7, 3.0, 2.2, "+y"), b.chest(2.0, -1.45, 3.0, -.8), b.table(-1.0, .6, .4, 1.6),
                              b.stool(-1.35, 1.1), b.stool(.75, 1.1), b.cupboard(-.1, 1.8, 1.2, 2.2)),
    "house_jetty": lambda b: (b.hearth("right", 3.2, .9), b.bed(-2.9, .6, 0, 2.1, "-x"), b.chest(-2.9, -.5, -2.3, .45),
                              b.table(.5, -1.2, 1.7, -.1), b.stool(.15, -.65), b.stool(1.1, .35)),
    "house_long": lambda b: (b.bed(-3.8, -.7, -2.3, 2.2, "+y"), b.bed(2.3, -.7, 3.8, 2.2, "+y"), b.chest(-3.7, -1.45, -2.7, -.8),
                             b.chest(2.7, -1.45, 3.7, -.8), b.table(1.0, -1.9, 2.1, -.9), b.stool(1.55, -.55), b.cupboard(1.0, 1.85, 2.1, 2.2)),
    "house_shed": lambda b: (b.bed(1.5, -.7, 3.0, 2.2, "+y"), b.chest(2.0, -1.45, 3.0, -.8), b.table(-.6, .6, .8, 1.6),
                             b.stool(-.95, 1.1), b.stool(1.15, 1.1), b.cupboard(-1.9, 1.8, -.9, 2.2)),
    "house_stonethatch": lambda b: (b.bed(-2.9, -.7, -1.4, 2.2, "+y"), b.chest(-2.85, -1.45, -1.85, -.8), b.table(-.5, .7, .9, 1.6),
                                    b.stool(-.85, 1.15), b.stool(1.25, 1.15), b.cupboard(.3, 1.8, 1.3, 2.2)),
    "house_tall": lambda b: (b.bed(1.2, -.6, 2.7, 2.1, "+y"), b.chest(.0, 1.55, .9, 2.1), b.table(-1.2, -.6, -.1, .5),
                             b.stool(-.65, -1.0), b.stool(.2, 0)),
    "house_cabin": lambda b: (b.bed(-2.7, -.6, -1.2, 2.0, "+y"), b.chest(-2.65, -1.35, -1.65, -.75), b.table(-.4, .6, .9, 1.5),
                              b.stool(-.75, 1.05), b.stool(1.25, 1.05)),
}

HOUSES = [
    ("house_thatch", thatched_cottage, 11),
    ("house_stone", stone_cottage, 22),
    ("house_jetty", jettied_townhouse, 33),
    ("house_long", longhouse, 44),
    ("house_shed", farmhouse_shed, 55),
    ("house_stonethatch", stone_thatch, 66),
    ("house_tall", tall_timber, 77),
    ("house_cabin", plank_cabin, 88),
    ("windmill", windmill, 99),
]


def join(col, name):
    obs = [o for o in col.objects if o.type == "MESH"]
    bpy.ops.object.select_all(action="DESELECT")
    for o in obs: o.select_set(True)
    bpy.context.view_layer.objects.active = obs[0]
    bpy.ops.object.convert(target="MESH")  # applies the thatch bevels
    bpy.ops.object.join()
    ob = bpy.context.view_layer.objects.active
    ob.name = name
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.object.mode_set(mode="OBJECT")
    return ob


def export(objs, path):
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs: o.select_set(True)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_apply=True, export_yup=True)


def setup_render():
    scene = bpy.context.scene
    bpy.ops.mesh.primitive_plane_add(size=200, location=(0, 0, -0.01))
    ground = bpy.context.active_object; ground.name = "Ground"
    gm = bpy.data.materials.new("Grass"); gm.use_nodes = True
    gm.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.09, 0.25, 0.05, 1)
    ground.data.materials.append(gm)
    world = bpy.data.worlds.new("Sky"); scene.world = world; world.use_nodes = True
    world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.55, 0.7, 0.9, 1)
    world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.9
    sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN"))
    sun.data.energy = 3.5; sun.rotation_euler = (math.radians(50), math.radians(10), math.radians(-35))
    scene.collection.objects.link(sun)
    scene.render.engine = "CYCLES"; scene.cycles.samples = 64; scene.cycles.use_denoising = False
    scene.render.resolution_x, scene.render.resolution_y = 960, 640
    scene.view_settings.view_transform = "Standard"


def shot(path, loc, target, lens):
    scene = bpy.context.scene
    cam = bpy.data.objects.new("Cam", bpy.data.cameras.new("Cam")); cam.data.lens = lens
    scene.collection.objects.link(cam)
    cam.location = loc
    d = [target[i] - loc[i] for i in range(3)]
    cam.rotation_euler = (math.atan2(math.hypot(d[0], d[1]), -d[2]), 0, math.atan2(d[1], d[0]) - math.pi / 2)
    scene.camera = cam; scene.render.filepath = path
    bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(cam)


bpy.ops.wm.read_factory_settings(use_empty=True)
mats = make_materials()
built = []
for name, fn, seed in HOUSES:
    if ONLY and ONLY != name: continue
    b = Builder(name, mats, seed)
    fn(b)
    if name in FURNISH: FURNISH[name](b)
    house = join(b.house, name)
    if b.rotor:  # the windmill: one model for the tower, one for the sails (origin on the hub)
        door = join(b.rotorc, name + "_sails")
        export([house], os.path.join(OUT, name + ".glb"))
        export([door], os.path.join(OUT, name + "_sails.glb"))
        door.location = b.rotor[0]
        hub, rpm = b.rotor
        lo = Vector((1e9, 1e9, 1e9)); hi = -lo
        for v in house.data.vertices:
            lo = Vector(map(min, lo, v.co)); hi = Vector(map(max, hi, v.co))
        meta = {"model": name + ".glb", "height": round(hi.z - lo.z, 3),
                "rotor": {"model": name + "_sails.glb", "pivot": [hub[0], hub[2], -hub[1]], "axis": [0, 0, 1], "rpm": rpm,
                          "note": "origin of the sails model is the hub; it turns about the axis (model space, glTF Y-up)"}}
        with open(os.path.join(OUT, name + ".json"), "w") as f: json.dump(meta, f, indent=2)
        built.append((name, house, door, lo, hi))
        print("BUILT", name, "height", round(hi.z - lo.z, 2))
        continue
    door = join(b.doorc, name + "_door")
    export([house], os.path.join(OUT, name + "_shell.glb"))
    export([door], os.path.join(OUT, name + "_door.glb"))
    door.location = b.door_at
    export([house, door], os.path.join(OUT, name + ".glb"))
    lo = Vector((1e9, 1e9, 1e9)); hi = -lo
    for o in (house, door):
        for v in o.data.vertices:
            w = o.matrix_world @ v.co
            lo = Vector(map(min, lo, w)); hi = Vector(map(max, hi, w))
    meta = {"model": name + ".glb", "shell": name + "_shell.glb",
            "units": "world units (farm tile = 2); glTF Y-up, door faces +Z",
            "bounds": {"min": [round(lo.x, 3), round(lo.z, 3), round(-hi.y, 3)], "max": [round(hi.x, 3), round(hi.z, 3), round(-lo.y, 3)]},
            "height": round(hi.z - lo.z, 3),
            "wallColliders": b.colliders,
            "door": {"model": name + "_door.glb", "hinge": [round(b.door_at[0], 3), 0.0, round(-b.door_at[1], 3)],
                     "openDeg": 100, "note": "origin of the door model is its hinge; turning it +100 deg about +Y opens it inward"}}
    with open(os.path.join(OUT, name + ".json"), "w") as f:
        json.dump(meta, f, indent=2)
    built.append((name, house, door, lo, hi))
    print("BUILT", name, "height", round(hi.z - lo.z, 2), "size", round(hi.x - lo.x, 2), "x", round(hi.y - lo.y, 2))

bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "village_houses.blend"))

if RENDER:
    setup_render()
    for name, house, door, lo, hi in built:
        for o in bpy.data.objects:
            if o.type == "MESH" and o.name != "Ground": o.hide_render = o not in (house, door)
        shot(os.path.join(OUT, "preview_" + name + ".png"), (-10.5, -13.5, 5.2), (0, 0, 3.2), 30)
    # interior of the thatched cottage: hearth glow and the furniture, at eye height
    th = [x for x in built if x[0] == "house_thatch"]
    if th:
        name, house, door, lo, hi = th[0]
        for o in bpy.data.objects:
            if o.type == "MESH" and o.name != "Ground": o.hide_render = o not in (house, door)
        fire = bpy.data.objects.new("Fire", bpy.data.lights.new("Fire", "POINT"))
        fire.data.energy = 250; fire.data.color = (1, .55, .25); fire.location = (2.5, 0, .8)
        bpy.context.scene.collection.objects.link(fire)
        lamp = bpy.data.objects.new("Fill", bpy.data.lights.new("Fill", "POINT"))
        lamp.data.energy = 120; lamp.data.color = (1, .8, .6); lamp.location = (0, -1.0, 3.0)
        bpy.context.scene.collection.objects.link(lamp)
        shot(os.path.join(OUT, "preview_inside_thatch.png"), (1.9, -1.9, 2.3), (-2.2, 1.6, .7), 16)
        bpy.data.objects.remove(fire); bpy.data.objects.remove(lamp)
    # line-up of everything, two rows
    per_row = 5
    for i, (name, house, door, lo, hi) in enumerate(built):
        row, col = divmod(i, per_row)
        dx = (col - (per_row - 1) / 2) * 11.5
        dy = row * 16
        door.location.x = door.location.x - house.location.x + dx
        door.location.y = door.location.y - house.location.y + dy
        house.location.x = dx; house.location.y = dy
        house.hide_render = door.hide_render = False
    shot(os.path.join(OUT, "preview_lineup.png"), (-8, -40, 16), (0, 8, 3.5), 30)
print("DONE")
