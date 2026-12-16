# Builds the player's walk-in house for Hearth and Harvest in Blender (run headless):
#   blender -b -P make_player_house.py -- <out_dir> [--render]
# Writes house_player.blend, house_player.glb (the shell, door opening left empty),
# house_player_door.glb (the door alone, origin on its hinge) and house_player.colliders.json
# (wall boxes in the model's ground plane, for per-wall collision in the engine).
# Units are world units (a farm tile is 2). The house is 4 x 4 tiles; the roof peak is ~7.4, like house_a.
# Blender is Z-up; the glTF exporter turns it Y-up. The front (door) faces Blender -Y = glTF +Z.
import bpy, bmesh, json, math, os, sys

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
OUT = os.path.abspath(argv[0] if argv else "out")
RENDER = "--render" in argv
os.makedirs(OUT, exist_ok=True)

# ---- Dimensions ------------------------------------------------------------------------------
HALF = 4.0          # outer half width/depth: 8 x 8 footprint
T = 0.3             # wall thickness
WALL_H = 4.2        # wall top
PLINTH = 0.6        # stone base height
FLOOR = 0.04        # floor top (the player's feet follow the terrain, so keep it near 0)
DOOR_W, DOOR_H = 1.6, 3.2
WIN_LO, WIN_HI, WIN_W = 1.6, 3.1, 1.2
PEAK = 7.4          # roof ridge height
OVER = 0.55         # roof overhang

# Colours sampled from the Quaternius houses (house_a.glb materials), so it sits with the village.
PALETTE = {
    "Main": (0.4385, 0.0999, 0.0589),        # roof
    "Walls": (0.4352, 0.4385, 0.3826),       # plaster
    "Stone": (0.2444, 0.2462, 0.2155),
    "Wood": (0.2462, 0.1444, 0.0538),
    "Wood_Light": (0.3757, 0.2432, 0.0975),
    "Ember": (1.0, 0.35, 0.08),
    "Timber": (0.13, 0.075, 0.035),
    "Plank_Dark": (0.17, 0.10, 0.045),
    "Stone_Light": (0.34, 0.33, 0.29),
    "Iron": (0.05, 0.05, 0.05),
    "Cloth": (0.42, 0.11, 0.07),
    "Cloth_Blue": (0.12, 0.17, 0.30),
    "Wool": (0.72, 0.66, 0.55),
    "Pot": (0.46, 0.26, 0.15),
    "Straw": (0.55, 0.43, 0.18),
}

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene

mats = {}
for name, rgb in PALETTE.items():
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    bsdf = m.node_tree.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (*rgb, 1)
    bsdf.inputs["Roughness"].default_value = 0.85
    if name == "Ember":
        bsdf.inputs["Emission Color"].default_value = (*rgb, 1)
        bsdf.inputs["Emission Strength"].default_value = 4.0
    mats[name] = m

house_col = bpy.data.collections.new("House"); scene.collection.children.link(house_col)
door_col = bpy.data.collections.new("Door"); scene.collection.children.link(door_col)
colliders = []   # [x0, z0, x1, z1] in glTF ground plane (x, z)


def box(name, x0, y0, z0, x1, y1, z1, mat, col=house_col, collide=False):
    if x1 - x0 < 1e-4 or y1 - y0 < 1e-4 or z1 - z0 < 1e-4:
        return None
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        v.co.x = x0 + (v.co.x + .5) * (x1 - x0)
        v.co.y = y0 + (v.co.y + .5) * (y1 - y0)
        v.co.z = z0 + (v.co.z + .5) * (z1 - z0)
    bm.to_mesh(mesh); bm.free()
    mesh.materials.append(mats[mat])
    ob = bpy.data.objects.new(name, mesh); col.objects.link(ob)
    if collide and z0 < 1.5:  # only what stands at body height blocks walking
        colliders.append([round(x0, 3), round(-y1, 3), round(x1, 3), round(-y0, 3)])  # Blender y -> glTF -z
    return ob


def prism(name, pts, mat, col=house_col):
    """Extruded polygon: pts are (a, z) in a vertical plane; returns verts via a lambda mapping."""
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    vs = [bm.verts.new(p) for p in pts]
    bm.faces.new(vs)
    bm.to_mesh(mesh); bm.free()
    mesh.materials.append(mats[mat])
    ob = bpy.data.objects.new(name, mesh); col.objects.link(ob)
    return ob


def wall_x(name, y0, y1, openings, zbase):
    """Wall running along X from -HALF..HALF between y0..y1. openings: (xa, xb, za, zb)."""
    xs = [-HALF] + [v for o in sorted(openings) for v in (o[0], o[1])] + [HALF]
    for i in range(0, len(xs), 2):  # solid spans between openings
        box(f"{name}_span{i}", xs[i], y0, zbase, xs[i + 1], y1, WALL_H, "Walls", collide=True)
    for k, (xa, xb, za, zb) in enumerate(openings):
        box(f"{name}_below{k}", xa, y0, zbase, xb, y1, za, "Walls", collide=za > 0.5)
        box(f"{name}_above{k}", xa, y0, zb, xb, y1, WALL_H, "Walls")


def wall_y(name, x0, x1, openings, zbase):
    ys = [-HALF + T] + [v for o in sorted(openings) for v in (o[0], o[1])] + [HALF - T]
    for i in range(0, len(ys), 2):
        box(f"{name}_span{i}", x0, ys[i], zbase, x1, ys[i + 1], WALL_H, "Walls", collide=True)
    for k, (ya, yb, za, zb) in enumerate(openings):
        box(f"{name}_below{k}", x0, ya, zbase, x1, yb, za, "Walls", collide=True)
        box(f"{name}_above{k}", x0, ya, zb, x1, yb, WALL_H, "Walls")


def window_frame_x(name, xa, xb, y0, y1):
    """Timber frame and a cross of mullions in an opening of a wall along X."""
    f = 0.1
    box(name + "_sill", xa - .1, y0 - .08, WIN_LO - .08, xb + .1, y1 + .08, WIN_LO, "Wood")
    box(name + "_head", xa - .1, y0 - .04, WIN_HI, xb + .1, y1 + .04, WIN_HI + .14, "Wood")
    box(name + "_l", xa - .1, y0 - .04, WIN_LO, xa, y1 + .04, WIN_HI, "Wood")
    box(name + "_r", xb, y0 - .04, WIN_LO, xb + .1, y1 + .04, WIN_HI, "Wood")
    m = (xa + xb) / 2; zm = (WIN_LO + WIN_HI) / 2; c = (y0 + y1) / 2
    box(name + "_mv", m - f / 2, c - .03, WIN_LO, m + f / 2, c + .03, WIN_HI, "Wood")
    box(name + "_mh", xa, c - .03, zm - f / 2, xb, c + .03, zm + f / 2, "Wood")


def window_frame_y(name, ya, yb, x0, x1):
    f = 0.1
    box(name + "_sill", x0 - .08, ya - .1, WIN_LO - .08, x1 + .08, yb + .1, WIN_LO, "Wood")
    box(name + "_head", x0 - .04, ya - .1, WIN_HI, x1 + .04, yb + .1, WIN_HI + .14, "Wood")
    box(name + "_l", x0 - .04, ya - .1, WIN_LO, x1 + .04, ya, WIN_HI, "Wood")
    box(name + "_r", x0 - .04, yb, WIN_LO, x1 + .04, yb + .1, WIN_HI, "Wood")
    m = (ya + yb) / 2; zm = (WIN_LO + WIN_HI) / 2; c = (x0 + x1) / 2
    box(name + "_mv", c - .03, m - f / 2, WIN_LO, c + .03, m + f / 2, WIN_HI, "Wood")
    box(name + "_mh", c - .03, ya, zm - f / 2, c + .03, yb, zm + f / 2, "Wood")


# ---- Base and floor --------------------------------------------------------------------------
# Stone plinth as a ring (so the inside stays walkable), plus the plank floor.
# Kept inside the wall's thickness (0.08 proud outside, 0.1 short of the inner face) so it never shows indoors.
box("plinth_front_l", -HALF - .08, -HALF - .08, 0, -DOOR_W / 2, -HALF + T - .1, PLINTH, "Stone")
box("plinth_front_r", DOOR_W / 2, -HALF - .08, 0, HALF + .08, -HALF + T - .1, PLINTH, "Stone")
box("plinth_back", -HALF - .08, HALF - T + .1, 0, HALF + .08, HALF + .08, PLINTH, "Stone")
box("plinth_left", -HALF - .08, -HALF + T - .1, 0, -HALF + .2, HALF - T + .1, PLINTH, "Stone")
box("plinth_right", HALF - .2, -HALF + T - .1, 0, HALF + .08, HALF - T + .1, PLINTH, "Stone")
box("floor", -HALF + T, -HALF + T, 0, HALF - T, HALF - T, FLOOR, "Wood_Light")
box("doorstep", -DOOR_W / 2 - .15, -HALF - .5, 0, DOOR_W / 2 + .15, -HALF + T, FLOOR, "Stone")
# floor boards: thin dark seams every 0.5
for i in range(1, 15):
    x = -HALF + T + i * 0.5
    if x < HALF - T:
        box(f"floor_seam{i}", x - .015, -HALF + T, FLOOR, x + .015, HALF - T, FLOOR + .006, "Wood")

# ---- Walls -----------------------------------------------------------------------------------
wx = 2.6  # window centre on the front and back walls
front_open = [(-DOOR_W / 2, DOOR_W / 2, 0, DOOR_H),
              (-wx - WIN_W / 2, -wx + WIN_W / 2, WIN_LO, WIN_HI),
              (wx - WIN_W / 2, wx + WIN_W / 2, WIN_LO, WIN_HI)]
# The front wall from the ground in the door gap, from the plinth elsewhere: simplest is from 0 everywhere,
# the plinth wraps it outside.
wall_x("wall_front", -HALF, -HALF + T, front_open, 0)
back_open = [(-WIN_W / 2 - 1.2, WIN_W / 2 - 1.2, WIN_LO, WIN_HI)]
wall_x("wall_back", HALF - T, HALF, back_open, 0)
left_open = [(-WIN_W / 2, WIN_W / 2, WIN_LO, WIN_HI)]
wall_y("wall_left", -HALF, -HALF + T, left_open, 0)
wall_y("wall_right", HALF - T, HALF, [], 0)   # the fireplace wall

for i, (xa, xb, za, zb) in enumerate(front_open[1:]):
    window_frame_x(f"win_front{i}", xa, xb, -HALF, -HALF + T)
window_frame_x("win_back", back_open[0][0], back_open[0][1], HALF - T, HALF)
window_frame_y("win_left", left_open[0][0], left_open[0][1], -HALF, -HALF + T)

# Door frame (posts + lintel), inside the opening's edges.
box("doorpost_l", -DOOR_W / 2 - .14, -HALF - .06, 0, -DOOR_W / 2, -HALF + T + .06, DOOR_H, "Wood")
box("doorpost_r", DOOR_W / 2, -HALF - .06, 0, DOOR_W / 2 + .14, -HALF + T + .06, DOOR_H, "Wood")
box("door_lintel", -DOOR_W / 2 - .2, -HALF - .08, DOOR_H, DOOR_W / 2 + .2, -HALF + T + .08, DOOR_H + .2, "Wood")

# Timber frame: corner posts and a top beam all round (half-timbered look of the Quaternius houses).
for sx in (-1, 1):
    for sy in (-1, 1):
        box(f"post_{sx}_{sy}", sx * HALF - .14 - (sx < 0) * .0, sy * HALF - .14, PLINTH,
            sx * HALF + .14, sy * HALF + .14, WALL_H, "Wood")
box("beam_front", -HALF - .1, -HALF - .1, WALL_H - .25, HALF + .1, -HALF + .12, WALL_H, "Wood")
box("beam_back", -HALF - .1, HALF - .12, WALL_H - .25, HALF + .1, HALF + .1, WALL_H, "Wood")
box("beam_left", -HALF - .1, -HALF, WALL_H - .25, -HALF + .12, HALF, WALL_H, "Wood")
box("beam_right", HALF - .12, -HALF, WALL_H - .25, HALF + .1, HALF, WALL_H, "Wood")
for x in (-1.4, 1.4):  # studs beside the door
    box(f"stud_front_{x}", x - .1, -HALF - .06, PLINTH, x + .1, -HALF + .02, WALL_H, "Wood")

# ---- Gables and roof (ridge along X) ---------------------------------------------------------
def gable(name, x0, x1):
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    prof = [(-HALF, WALL_H), (HALF, WALL_H), (0, PEAK - .35)]
    a = [bm.verts.new((x0, y, z)) for y, z in prof]
    b = [bm.verts.new((x1, y, z)) for y, z in prof]
    bm.faces.new(a[::-1]); bm.faces.new(b)
    for i in range(3):
        j = (i + 1) % 3
        bm.faces.new((a[i], a[j], b[j], b[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh); bm.free()
    mesh.materials.append(mats["Walls"])
    ob = bpy.data.objects.new(name, mesh); house_col.objects.link(ob)

gable("gable_left", -HALF, -HALF + T)
gable("gable_right", HALF - T, HALF)

def roof_slab(name, side):
    """A thick slab from the eave (beyond the wall, side = -1 front / +1 back) up to the ridge."""
    run = HALF + OVER
    rise = (PEAK - (WALL_H - .25)) * run / HALF
    th = 0.28
    ang = math.atan2(PEAK - WALL_H, HALF)
    nz, ny = math.cos(ang), side * math.sin(ang)  # outward normal (y, z) of the top face
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    eave = (side * run, PEAK - math.tan(ang) * run)
    ridge = (side * -0.02, PEAK)
    pts = []
    for (y, z) in (eave, ridge):
        pts.append((y, z)); pts.append((y - ny * th, z - nz * th))
    x0, x1 = -HALF - OVER, HALF + OVER
    v = {}
    for k, (y, z) in enumerate(pts):
        v[(k, 0)] = bm.verts.new((x0, y, z)); v[(k, 1)] = bm.verts.new((x1, y, z))
    # pts order: 0 eave top, 1 eave bottom, 2 ridge top, 3 ridge bottom
    quads = [(0, 2), (2, 3), (3, 1), (1, 0)]
    for a, b in quads:
        bm.faces.new((v[(a, 0)], v[(b, 0)], v[(b, 1)], v[(a, 1)]))
    bm.faces.new((v[(0, 0)], v[(1, 0)], v[(3, 0)], v[(2, 0)]))
    bm.faces.new((v[(0, 1)], v[(2, 1)], v[(3, 1)], v[(1, 1)]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh); bm.free()
    mesh.materials.append(mats["Main"])
    ob = bpy.data.objects.new(name, mesh); house_col.objects.link(ob)
    # shingle rows: thin strips along the slope for texture
    for r in range(1, 9):
        t = r / 9.0
        y = eave[0] + (ridge[0] - eave[0]) * t; z = eave[1] + (ridge[1] - eave[1]) * t
        box(f"{name}_row{r}", x0, min(y, y + side * .02) - .04, z - .02, x1, max(y, y + side * .02) + .04, z + .05, "Main")

roof_slab("roof_front", -1)
roof_slab("roof_back", 1)
box("ridge", -HALF - OVER - .05, -.18, PEAK - .12, HALF + OVER + .05, .18, PEAK + .12, "Wood")

# Exposed rafters and tie beams inside (the room is open to the roof: a lofty, cosy space).
for x in (-2.4, 0.0, 2.4):
    box(f"tie_{x}", x - .12, -HALF + T, WALL_H - .5, x + .12, HALF - T, WALL_H - .25, "Wood")
    box(f"kingpost_{x}", x - .1, -.1, WALL_H - .25, x + .1, .1, PEAK - .3, "Wood")

# ---- Chimney and fireplace (right wall) ------------------------------------------------------
CX = HALF  # chimney sits on the right wall, outside
box("chimney", CX - .1, 1.0, 0, CX + 1.0, 2.6, PEAK + .9, "Stone")
box("chimney_cap", CX - .2, .9, PEAK + .9, CX + 1.1, 2.7, PEAK + 1.05, "Stone")
# inside: a stone hearth against the right wall, with a fire box
FX0 = HALF - T - .9
box("hearth_base", FX0 - .2, .8, 0, HALF - T, 2.8, .25, "Stone", collide=True)
box("hearth_back", HALF - T - .25, .9, .25, HALF - T, 2.7, 2.6, "Stone")
box("hearth_l", FX0, .9, .25, HALF - T - .25, 1.15, 1.6, "Stone")
box("hearth_r", FX0, 2.45, .25, HALF - T - .25, 2.7, 1.6, "Stone")
box("hearth_top", FX0 - .1, .85, 1.6, HALF - T, 2.75, 1.85, "Stone")
box("hood", FX0 + .15, 1.0, 1.85, HALF - T, 2.6, WALL_H - .5, "Stone")
box("mantel", FX0 - .2, .8, 1.85, FX0 + .2, 2.8, 1.97, "Wood")
for i, y in enumerate((1.45, 1.8, 2.1)):
    box(f"log{i}", FX0 + .2, y - .12, .3, HALF - T - .35, y + .12, .52, "Wood")
box("embers", FX0 + .15, 1.25, .25, HALF - T - .3, 2.35, .3, "Ember")


# ---- Furniture -------------------------------------------------------------------------------
# A bed in the back-left corner, a chest at its foot, a table with stools by the front-left window,
# a cupboard on the back wall, barrels and a woodpile by the door, and a rug before the hearth.
# Every piece at body height adds a collider so the player walks round it.
_fn = [0]
def fb(x0, y0, z0, x1, y1, z1, mat):
    _fn[0] += 1
    box(f"furn{_fn[0]}", min(x0, x1), min(y0, y1), min(z0, z1), max(x0, x1), max(y0, y1), max(z0, z1), mat)
def solid(x0, y0, x1, y1):
    colliders.append([round(min(x0, x1), 3), round(-max(y0, y1), 3), round(max(x0, x1), 3), round(-min(y0, y1), 3)])

def bed(x0, y0, x1, y1):  # headboard against the back wall (+y)
    W, L = x1 - x0, y1 - y0
    def R(a0, a1, b0, b1, z0, z1, mat): fb(x0 + a0, y0 + b0, z0, x0 + a1, y0 + b1, z1, mat)
    for a in (0, W - .15):
        R(a, a + .15, 0, .15, 0, .95, "Timber")
        R(a, a + .15, L - .15, L, 0, 1.75, "Timber")
        R(a, a + .15, .15, L - .15, .3, .55, "Wood")
    R(.15, W - .15, L - .12, L - .03, .45, 1.55, "Wood")
    R(.15, W - .15, .03, .12, .3, .85, "Wood")
    R(.1, W - .1, .12, L - .12, .55, .82, "Wool")
    R(.05, W - .05, .1, L * .64, .5, .9, "Cloth_Blue")
    R(.06, W - .06, L * .64 - .25, L * .64, .82, .93, "Cloth_Blue")
    R(.25, W - .25, L - .8, L - .22, .82, 1.04, "Wool")
    solid(x0, y0, x1, y1)

def chest(x0, y0, x1, y1):
    fb(x0 + .03, y0 + .03, 0, x1 - .03, y1 - .03, .68, "Wood")
    fb(x0, y0, .68, x1, y1, .9, "Plank_Dark")
    for t in (.2, .8):
        x = x0 + (x1 - x0) * t
        fb(x - .05, y0 - .02, 0, x + .05, y1 + .02, .92, "Iron")
    fb((x0 + x1) / 2 - .08, y0 - .04, .5, (x0 + x1) / 2 + .08, y0, .72, "Iron")  # lock
    solid(x0, y0, x1, y1)

def table(x0, y0, x1, y1):
    fb(x0, y0, 1.12, x1, y1, 1.24, "Wood_Light")
    for x in (x0 + .1, x1 - .24):
        for y in (y0 + .1, y1 - .24):
            fb(x, y, 0, x + .14, y + .14, 1.12, "Timber")
    fb(x0 + .2, (y0 + y1) / 2 - .05, .3, x1 - .2, (y0 + y1) / 2 + .05, .4, "Timber")
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    fb(cx - .45, cy - .2, 1.24, cx - .15, cy + .1, 1.36, "Pot")
    fb(cx + .1, cy - .05, 1.24, cx + .45, cy + .2, 1.4, "Wood_Light")
    fb(cx + .05, cy - .1, 1.24, cx + .5, cy + .25, 1.27, "Wood")
    fb(cx - .1, cy + .25, 1.24, cx + .02, cy + .37, 1.5, "Wool")   # a candle
    fb(cx - .07, cy + .28, 1.5, cx - .01, cy + .34, 1.56, "Ember")
    solid(x0, y0, x1, y1)

def stool(cx, cy):
    fb(cx - .26, cy - .26, .66, cx + .26, cy + .26, .76, "Wood_Light")
    for dx, dy in ((-.18, -.18), (.12, -.18), (-.18, .12), (.12, .12)):
        fb(cx + dx, cy + dy, 0, cx + dx + .07, cy + dy + .07, .66, "Timber")

def cupboard(x0, y0, x1, y1, h=2.4):
    fb(x0, y0, 0, x0 + .08, y1, h, "Wood"); fb(x1 - .08, y0, 0, x1, y1, h, "Wood")
    fb(x0, y1 - .04, 0, x1, y1, h, "Plank_Dark")
    for z in (.1, .85, 1.6, h - .08):
        fb(x0, y0, z, x1, y1, z + .07, "Plank_Dark")
    items = [("Pot", .35), ("Stone_Light", .28), ("Pot", .42), ("Wool", .2), ("Pot", .3), ("Straw", .25)]
    k = 0
    for z in (.92, 1.67):
        for t in (.2, .5, .8):
            mat, hgt = items[k % len(items)]; k += 1
            cx, cy = x0 + (x1 - x0) * t, (y0 + y1) / 2
            fb(cx - .13, cy - .12, z, cx + .13, cy + .12, z + hgt, mat)
    solid(x0, y0, x1, y1)

def barrel(cx, cy, h=1.0, r=.32):
    fb(cx - r, cy - r * .7, 0, cx + r, cy + r * .7, h, "Wood")
    fb(cx - r * .7, cy - r, 0, cx + r * .7, cy + r, h, "Wood")
    for z in (.15, h - .22):
        fb(cx - r - .02, cy - r * .72, z, cx + r + .02, cy + r * .72, z + .07, "Iron")
        fb(cx - r * .72, cy - r - .02, z, cx + r * .72, cy + r + .02, z + .07, "Iron")
    solid(cx - r, cy - r, cx + r, cy + r)

I0 = -HALF + T  # inner faces
I1 = HALF - T
bed(I0 + .02, 1.05, I0 + 1.62, I1 - .02)
chest(I0 + .1, .2, I0 + 1.4, .82)
table(-3.2, -2.9, -1.75, -1.6)
stool(-2.47, -1.05); stool(-1.2, -2.25)
cupboard(.1, I1 - .5, 1.7, I1)
barrel(2.95, -3.1); barrel(2.2, -3.2, .85, .28)
fb(2.05, -3.48, .85, 2.35, -3.0, 1.0, "Straw")  # a sack on the small barrel
# woodpile beside the hearth
for i in range(3):
    for j in range(3 - i):
        y = -.45 + j * .32 + i * .16
        fb(2.7, y - .14, i * .26, I1 - .05, y + .14, i * .26 + .26, "Wood" if (i + j) % 2 else "Wood_Light")
solid(2.7, -.6, I1, .45)
# rug before the hearth, and a straw mat by the door
fb(-.6, .2, FLOOR, 2.0, 2.9, FLOOR + .02, "Cloth")
fb(-.4, .4, FLOOR + .02, 1.8, 2.7, FLOOR + .03, "Straw")
fb(-.9, -3.55, FLOOR, .9, -2.75, FLOOR + .02, "Straw")
# a shelf over the bed's foot on the left wall with two pots, and hooks with herbs by the window
fb(I0, 1.6, 2.1, I0 + .35, 2.9, 2.17, "Plank_Dark")
fb(I0 + .05, 1.8, 2.17, I0 + .3, 2.05, 2.5, "Pot"); fb(I0 + .05, 2.4, 2.17, I0 + .3, 2.65, 2.4, "Stone_Light")
for k, y in enumerate((-1.6, -1.25, -.9)):
    fb(I0, y - .03, 3.0, I0 + .12, y + .03, 3.05, "Iron")
    fb(I0 + .04, y - .09, 2.55, I0 + .2, y + .09, 3.0, "Straw" if k % 2 else "Wool")

# ---- Door (its own model, origin on the hinge) -----------------------------------------------
DW, DH, DT = DOOR_W - .04, DOOR_H - .03, 0.1
for i in range(4):
    w = DW / 4
    box(f"door_plank{i}", i * w + .005, -DT / 2, 0, (i + 1) * w - .005, DT / 2, DH, "Wood_Light", col=door_col)
for z in (0.5, DH - .5):
    box(f"door_rail{z:.1f}", .06, -DT / 2 - .06, z - .1, DW - .06, -DT / 2, z + .1, "Wood", col=door_col)
    box(f"door_rail_in{z:.1f}", .06, DT / 2, z - .1, DW - .06, DT / 2 + .06, z + .1, "Wood", col=door_col)
box("door_handle", DW - .3, -DT / 2 - .14, 1.45, DW - .22, -DT / 2 - .06, 1.65, "Stone", col=door_col)
box("door_handle_in", DW - .3, DT / 2 + .06, 1.45, DW - .22, DT / 2 + .14, 1.65, "Stone", col=door_col)
# hinge at x = 0 of the door model; placed in the house at the left door post, centred in the wall
DOOR_AT = (-DOOR_W / 2 + .02, -HALF + T / 2, 0.0)

# ---- Join per material, save, export ---------------------------------------------------------
def join(col, name):
    obs = [o for o in col.objects if o.type == "MESH"]
    bpy.ops.object.select_all(action="DESELECT")
    for o in obs: o.select_set(True)
    bpy.context.view_layer.objects.active = obs[0]
    bpy.ops.object.join()
    ob = bpy.context.view_layer.objects.active
    ob.name = name
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.object.mode_set(mode="OBJECT")
    return ob

house = join(house_col, "house_player")
door = join(door_col, "house_player_door")

def export(obj, path):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True,
                              export_apply=True, export_yup=True)

loc = door.location.copy()
door.location = (0, 0, 0)
export(house, os.path.join(OUT, "house_player.glb"))
export(door, os.path.join(OUT, "house_player_door.glb"))
door.location = DOOR_AT

meta = {
    "model": "house_player.glb",
    "units": "world units (farm tile = 2); glTF Y-up, door faces +Z",
    "footprint": [-HALF, -HALF, HALF, HALF],
    "height": PEAK + 1.05,
    "wallColliders": colliders,
    "door": {"model": "house_player_door.glb", "hinge": [DOOR_AT[0], 0.0, -DOOR_AT[1]],
             "width": DW, "height": DH, "openDeg": 100,
             "note": "door model's origin is its hinge; turning it +100 deg about +Y opens it inward"},
    "inside": {"min": [-HALF + T, -HALF + T], "max": [HALF - T, HALF - T], "floorY": FLOOR, "ceilingY": WALL_H - .5},
    "spots": {k: [round(v[0], 3), 0.0, round(-v[1], 3)] for k, v in {
        "bed": (-2.9, 2.4), "chest": (-3.05, .51), "table": (-2.47, -2.25), "fireplace": (FX0, 1.8),
        "insideDoor": (0, -HALF + 1.0), "outsideDoor": (0, -HALF - 1.2)}.items()},
}
with open(os.path.join(OUT, "house_player.colliders.json"), "w") as f:
    json.dump(meta, f, indent=2)

# ---- Preview renders -------------------------------------------------------------------------
if RENDER:
    door.rotation_euler = (0, 0, math.radians(100))  # open inward for the pictures
    bpy.ops.mesh.primitive_plane_add(size=60, location=(0, 0, -0.01))
    ground = bpy.context.active_object
    gm = bpy.data.materials.new("Grass"); gm.use_nodes = True
    gm.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.09, 0.25, 0.05, 1)
    ground.data.materials.append(gm)
    world = bpy.data.worlds.new("Sky"); scene.world = world; world.use_nodes = True
    world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.55, 0.7, 0.9, 1)
    world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.9
    sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN"))
    sun.data.energy = 3.5; sun.rotation_euler = (math.radians(50), math.radians(10), math.radians(-35))
    scene.collection.objects.link(sun)
    fire = bpy.data.objects.new("Fire", bpy.data.lights.new("Fire", "POINT"))
    fire.data.energy = 300; fire.data.color = (1, .55, .25); fire.location = (FX0 + .1, 1.8, .9)
    scene.collection.objects.link(fire)
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 96
    scene.cycles.use_denoising = False
    scene.render.resolution_x, scene.render.resolution_y = 1280, 720
    scene.view_settings.view_transform = "Standard"

    def shot(name, loc, target, lens=28):
        cam = bpy.data.objects.new(name, bpy.data.cameras.new(name))
        cam.data.lens = lens
        scene.collection.objects.link(cam)
        cam.location = loc
        d = [target[i] - loc[i] for i in range(3)]
        cam.rotation_euler = (math.atan2(math.hypot(d[0], d[1]), -d[2]), 0, math.atan2(d[1], d[0]) - math.pi / 2)
        scene.camera = cam
        scene.render.filepath = os.path.join(OUT, name + ".png")
        bpy.ops.render.render(write_still=True)

    shot("preview_outside", (-11, -14, 5.5), (0, 0, 3), 30)
    # Inside at the player's eye height (2.3) from the back-left corner, looking at the hearth and door.
    shot("preview_inside", (-3.2, 3.2, 2.3), (2.5, -1.5, 1.4), 18)
    shot("preview_doorway", (0, -9, 2.3), (0, 0, 1.8), 30)
    shot("preview_bed", (2.6, -2.6, 2.5), (-2.6, 1.8, .7), 17)
    door.rotation_euler = (0, 0, 0)

bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "house_player.blend"))
print("WROTE", OUT)
