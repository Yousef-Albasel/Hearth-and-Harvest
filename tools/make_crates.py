"""Builds assets/props/made/crate_<crop>.glb: an open slatted harvest crate filled with one crop.
Parts are Kenney CC0 models already in assets/ (Food Kit, Nature Kit); the crate itself is made here.
Run: pip install trimesh numpy  &&  python tools/make_crates.py assets assets/props/made
Width is along x (the game holds it between the palms with grip "carry", see assets/world/activities.json)."""
import sys, math, numpy as np, trimesh
from trimesh.transformations import rotation_matrix, translation_matrix, scale_matrix, concatenate_matrices as cat
A = sys.argv[1]; OUT = sys.argv[2]
def load(p):
    s = trimesh.load(A + '/' + p, force='scene')
    return s
def place(scene, src, size, at, yaw=0, lay=False, axis='y'):
    """Add src scaled so its largest extent is `size`, base at `at`."""
    m = load(src)
    lo, hi = m.bounds; ext = hi - lo
    M = translation_matrix(-np.array([(lo[0]+hi[0])/2, lo[1], (lo[2]+hi[2])/2]))
    s = size / ext.max()
    M = cat(scale_matrix(s), M)
    if lay:  # lie on its side (long axis along x)
        M = cat(translation_matrix([ext[1]*s/2, ext[0]*s/2, 0]), rotation_matrix(math.pi/2, [0,0,1]), M)
    M = cat(translation_matrix(at), rotation_matrix(yaw, [0,1,0]), M)
    for name, g in m.geometry.items():
        for node in m.graph.geometry_nodes.get(name, [name]):
            T, _ = m.graph[node]
            for part in flat_parts(g):
                scene.add_geometry(part, transform=cat(M, T))
def flat_parts(g):
    """Textured parts (Kenney's shared color palette) become one mesh per flat color, no texture:
    a texture embedded in the crate rendered as rainbow stripes in the game."""
    vis = g.visual
    image = getattr(getattr(vis, 'material', None), 'baseColorTexture', None) if vis.kind == 'texture' else None
    if image is None or vis.uv is None or len(vis.uv) != len(g.vertices):
        return [g.copy()]
    uv = vis.uv[g.faces].mean(axis=1)
    colors = trimesh.visual.color.uv_to_color(uv, image)
    keys = [tuple(int(c) for c in col[:3]) for col in colors]
    parts = []
    for key in sorted(set(keys)):
        faces = [i for i, k in enumerate(keys) if k == key]
        part = g.submesh([faces], append=True)
        part.visual = trimesh.visual.TextureVisuals(material=trimesh.visual.material.PBRMaterial(
            baseColorFactor=[*key, 255], metallicFactor=0, roughnessFactor=1))
        parts.append(part)
    return parts
WOOD = trimesh.visual.material.PBRMaterial(baseColorFactor=[150, 104, 62, 255], metallicFactor=0, roughnessFactor=1)
DARK = trimesh.visual.material.PBRMaterial(baseColorFactor=[110, 74, 42, 255], metallicFactor=0, roughnessFactor=1)
W, D, H = .5, .36, .24   # an open slatted harvest crate, wider than deep (carried across the chest)
def board(s, ext, at, mat):
    b = trimesh.creation.box(extents=ext); b.apply_translation(at)
    b.visual = trimesh.visual.TextureVisuals(material=mat); s.add_geometry(b)
def crate(fill):
    s = trimesh.Scene()
    t = .018
    board(s, [W, t, D], [0, t/2, 0], DARK)                       # bottom
    for y in (.06, .17):                                         # two slats per side, a gap between
        for z in (-D/2 + t/2, D/2 - t/2): board(s, [W, .07, t], [0, y, z], WOOD)
        for x in (-W/2 + t/2, W/2 - t/2): board(s, [t, .07, D], [x, y, 0], WOOD)
    for x in (-W/2 + .02, W/2 - .02):                            # corner posts
        for z in (-D/2 + .02, D/2 - .02): board(s, [.04, H, .04], [x, H/2, z], DARK)
    rng = np.random.default_rng(len(fill))
    for (src, size, x, z, y, yaw, lay) in fill:
        place(s, src, size, [x, y, z], yaw, lay)
    return s
F='props/kenney_food/'; N='nature/kenney/'
top = .13
def grid(src, size, n, lay=False, jitter=.012, rows=2, y=None):
    out=[]; cols=(n+rows-1)//rows
    for i in range(n):
        r, c = divmod(i, cols)
        x = -W/2 + .07 + (W - .14) * (c + .5) / cols
        z = -D/2 + .07 + (D - .14) * (r + .5) / rows
        out.append((src, size, x + jitter*((i*7)%3-1), z + jitter*((i*5)%3-1), (top if y is None else y) + .02*(i%2), 1.3*i, lay))
    return out
sets = {
 'carrot':  grid(F+'carrot.glb', .22, 8, lay=True, rows=4) + grid(F+'carrot.glb', .22, 4, lay=True, rows=4, y=top+.06),
 'corn':    grid(F+'corn.glb', .16, 6) + grid(F+'corn.glb', .16, 3, rows=1, y=top+.07),
 'pumpkin': grid(F+'pumpkin.glb', .2, 2, rows=1),
 'cabbage': grid(F+'cabbage.glb', .15, 6) + grid(F+'cabbage.glb', .14, 2, rows=1, y=top+.07),
 'turnip':  grid(N+'crop_turnip.glb', .2, 8),
 'melon':   grid(N+'crop_melon.glb', .24, 3, rows=1),
 'wheat':   grid(N+'crops_wheatStageB.glb', .3, 6),
 'mixed':   grid(F+'cabbage.glb', .14, 2, rows=1) + [(F+'corn.glb', .15, .0, -.08, top+.03, 1, False), (F+'pumpkin.glb', .15, .0, .08, top, .5, False)]
            + grid(F+'carrot.glb', .2, 2, lay=True, rows=2, y=top+.08),
}
for name, fill in sets.items():
    sc = crate(fill)
    sc.export(f'{OUT}/crate_{name}.glb')
    print(name, sc.bounds.round(3).tolist())
