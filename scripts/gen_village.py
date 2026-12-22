#!/usr/bin/env python3
"""Lays out the village and writes shared/village.json.

Client (rendering, prediction) and server (movement checks, shots, bots) both
read that file, so this script is the only place the map is defined.
Coordinates are metres, +x east, +z south (towards the default camera), y up.
"""
import json, math, os, random

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
G = json.load(open(os.path.join(ROOT, "shared/game.json")))
PROPS = {p["id"]: (i, p) for i, p in enumerate(G["props"])}
R = random.Random(2412)
HALF = G["world_half"]

# kind, x, z, rot(deg, front faces +z at 0, +x at 90), width, depth, floors, wall, roof
B = [
    ("tavern",   -18, -12,  90,  9.0, 11.0, 2, "timber",  "brown"),
    ("chapel",     1, -25,   0,  7.5, 12.0, 1, "stone",   "slate"),
    ("bakery",   -15,   9,  90,  7.5,  9.0, 2, "plaster", "red"),
    ("toyshop",   17, -11,   0,  9.0,  8.0, 2, "plaster", "green"),
    ("cottage",   15,  10, -90,  7.0,  8.0, 1, "plaster", "brown"),
    ("cottage",    5,  20, 180,  7.0,  7.0, 2, "timber",  "red"),
    ("cottage",  -10,  23, 180,  7.5,  7.0, 1, "plaster", "slate"),
    ("cottage",  -28,   5,  90,  6.5,  7.5, 1, "stone",   "brown"),
    ("barn",      26, -25,   0,  9.0, 10.0, 1, "plank",   "red"),
    ("windmill", -27, -26,  45,  5.6,  5.6, 3, "stone",   "brown"),
    ("cottage",   27,  21, -90,  7.0,  8.0, 2, "plaster", "brown"),
    ("cottage",  -26,  20,  90,  7.0,  9.0, 2, "plaster", "red"),
    ("smithy",    13, -26,   0,  6.5,  7.0, 1, "stone",   "slate"),
    ("cottage",  -12, -27,   0,  7.5,  7.5, 2, "plaster", "slate"),
]
STALLS = [  # x, z, rot, colour
    (-7.6, -4.2, 90, 0), (-7.8, 3.6, 90, 1), (4.6, -8.2, 0, 1),
    (-3.2, -8.6, 0, 0), (8.6, 2.8, -90, 0), (2.4, 9.0, 180, 1), (8.4, -3.6, -90, 1),
]
POND = [28.0, 1.5, 6.2, 5.4]
PATHS = [  # width, stone(1)/dirt(0), points
    (3.4, 1, [(0, -8), (1, -13), (1, -19)]),
    (3.4, 1, [(-8, -1), (-15, -2.5), (-22, 0), (-24.5, 5)]),
    (3.0, 1, [(8, 0), (14, 1), (20.5, 2)]),
    (3.2, 1, [(0, 8), (-2, 14), (-2, 24), (-3, 38)]),
    (3.0, 1, [(7, -5), (12, -6), (17, -6)]),
    (2.4, 0, [(17, -6), (23, -10), (26, -19)]),
    (2.4, 0, [(-22, 0), (-21, 12), (-21, 19)]),
    (2.4, 0, [(-2, 15), (5, 15.5), (12, 15.5), (21, 17), (22, 21)]),
    (2.4, 0, [(-2, 16), (-10, 18), (-21, 14)]),
    (2.4, 0, [(1, -18), (-6, -21.5), (-12, -22), (-22, -22)]),
    (2.4, 0, [(1, -18), (8, -21), (13, -21.5), (26, -19)]),
    (2.2, 0, [(-22, 0), (-26, -8), (-25, -20)]),
    (3.0, 0, [(26, -19), (33, -14), (40, -13)]),
]
FENCES = [
    [(20, 7.5), (24, 8.5), (30, 8.8)], [(33.5, -5), (34.5, 0), (34, 6)],
    [(-31, 11), (-22.8, 11)], [(-31, 11), (-31, 15)],
    [(20, -18.5), (20, -30)], [(-6, 28), (-6, 31), (6, 31)],
    [(9.5, 26), (20, 27)], [(-34, -4), (-31, -12)], [(-20, -31), (-6, -32.5)],
]
WELL = (-4.5, -15.5)
GARLANDS = [  # strings of bulbs or bunting between two points: x,y,z,x,y,z,kind
    (-12.6, 5.6, -9, -0.6, 6.0, -1, 0), (12.8, 5.2, -7.6, 0.8, 6.2, -0.8, 0),
    (-10.8, 5.2, 8, -0.8, 5.8, 0.8, 0), (11.3, 4.2, 9, 0.9, 5.6, 0.9, 0),
    (-12.8, 5.0, -15, -2.6, 4.4, -21, 1), (12.6, 5.0, -14, 4.6, 4.4, -20.5, 1),
    (1.8, 4.8, 16.6, -6.4, 3.8, 19.6, 1), (-12.7, 5.4, -8, -11.0, 5.0, 6, 1),
    (12.7, 5.2, -8, 11.5, 4.0, 7.5, 1),
]

def obb_gap(x, z, bx, bz, rot, hw, hd):
    a = math.radians(rot); c, s = math.cos(a), math.sin(a)
    dx, dz = x - bx, z - bz
    lx, lz = dx * c - dz * s, dx * s + dz * c
    ox, oz = max(abs(lx) - hw, 0), max(abs(lz) - hd, 0)
    if ox == 0 and oz == 0:
        return max(abs(lx) - hw, abs(lz) - hd)
    return math.hypot(ox, oz)

def to_world(bx, bz, rot, lx, lz):
    a = math.radians(rot); c, s = math.cos(a), math.sin(a)
    return bx + lx * c + lz * s, bz - lx * s + lz * c

boxes = []   # x, z, rot, half width, half depth, top
circles = [] # x, z, r, top (scenery only: props get theirs from their kind)
buildings = []
for i, (kind, x, z, rot, w, d, fl, wall, roof) in enumerate(B):
    buildings.append(dict(kind=kind, x=x, z=z, rot=rot, w=w, d=d, floors=fl, wall=wall, roof=roof, seed=100 + i))
    if kind == "windmill":
        circles.append([x, z, 2.9, 50])
    else:
        boxes.append([x, z, rot, w / 2, d / 2, 50])
    if kind == "chapel":
        tx, tz = to_world(x, z, rot, 0, d / 2 + 1.2)
        boxes.append([tx, tz, rot, 1.9, 1.7, 50])
    if kind == "tavern":  # balcony posts
        for lx in (-w / 2 + .3, 0, w / 2 - .3):
            px, pz = to_world(x, z, rot, lx, d / 2 + 2.3)
            circles.append([round(px, 2), round(pz, 2), .16, 50])
for x, z, rot, _ in STALLS:
    boxes.append([x, z, rot, 1.35, .55, .9])
circles.append([0, 0, 1.7, 50])
circles.append([WELL[0], WELL[1], .95, .85])
fence_segs = []
for line in FENCES:
    for (x0, z0), (x1, z1) in zip(line, line[1:]):
        fence_segs.append([x0, z0, x1, z1])
        L = math.hypot(x1 - x0, z1 - z0)
        boxes.append([(x0 + x1) / 2, (z0 + z1) / 2, math.degrees(math.atan2(-(z1 - z0), x1 - x0)), L / 2, .1, .95])

props = []
def seg_dist(x, z, a, b):
    ax, az = a; bx, bz = b
    t = max(0, min(1, ((x - ax) * (bx - ax) + (z - az) * (bz - az)) / ((bx - ax) ** 2 + (bz - az) ** 2)))
    return math.hypot(x - ax - t * (bx - ax), z - az - t * (bz - az))
def path_gap(x, z):
    return min(seg_dist(x, z, a, b) - w / 2 for w, _, pts in PATHS for a, b in zip(pts, pts[1:]))
def clear(x, z, r, gap=.12, limit=HALF - 1):
    if abs(x) > limit or abs(z) > limit: return False
    if any(obb_gap(x, z, *b[:5]) < r + gap for b in boxes): return False
    if any(math.hypot(x - c[0], z - c[1]) < r + c[2] + gap for c in circles): return False
    if any(math.hypot(x - p[1], z - p[2]) < r + G["props"][p[0]]["r"] + gap for p in props): return False
    return True
def pond_gap(x, z): return math.hypot((x - POND[0]) / POND[2], (z - POND[1]) / POND[3])
def put(kind, x, z, rot=None, force=False):
    i, p = PROPS[kind]
    if not force and not clear(x, z, p["r"]): return False
    props.append([i, round(x, 2), round(z, 2), round(R.uniform(0, 360) if rot is None else rot, 1)])
    return True

# Lampposts first: they light the paths.
for x, z in [(-6, -7), (6.4, -6.6), (-6, 7), (6.6, 6.4), (-1.6, -14.5), (3.4, -16.5), (-13, -4.8), (-20, 2.2), (13, 3.2),
             (19.5, 4.2), (-4.2, 14.5), (.4, 23), (-4.6, 29), (13.5, -4.2), (22.6, -8), (8, 13.6), (18.6, 18.5),
             (-18.6, 14), (-9, -20), (8, -19), (-23.6, -9), (22.4, -17.5), (-23, -19.5), (-12, 17)]:
    put("lamppost", x, z, 45)
# Set pieces around the plaza tree.
for i in range(16):
    a = i / 16 * math.tau
    put(["gift_small", "gift_large", "gift_small", "nutcracker"][i % 4], math.cos(a) * 2.6, math.sin(a) * 2.6, math.degrees(-a) + 90)
for a in (45, 135, 225, 315):
    put("bench", math.cos(math.radians(a)) * 5.4, math.sin(math.radians(a)) * 5.4, 90 - a)
# Around every stall.
for x, z, rot, _ in STALLS:
    for lx, lz, kinds in [(-1.75, .1, "barrel crate milk_churn"), (1.8, .1, "barrel sack crate"), (-.8, 1.0, "basket bucket"),
                          (.7, 1.05, "basket gift_small lantern"), (.2, -1.2, "crate sack"), (-1.7, -1.1, "crate barrel")]:
        px, pz = to_world(x, z, rot, lx, lz); put(R.choice(kinds.split()), px, pz, rot + R.choice([0, 0, 90, 12, -8]))
# Along building walls, themed per building.
THEME = {
    "tavern": "barrel barrel crate bench milk_churn logs lantern", "chapel": "bench lantern bush candy_cane potted_fir",
    "bakery": "sack basket gingerbread milk_churn crate bucket", "toyshop": "nutcracker gift_large gift_small snowglobe sled candy_cane sack",
    "cottage": "potted_fir logs barrel bucket sled bush mailbox lantern snowman gift_small basket",
    "barn": "hay hay hay bucket milk_churn crate stump", "windmill": "sack hay crate sack bucket barrel", "smithy": "logs barrel bucket crate stump lantern",
}
for b in buildings:
    hw, hd = b["w"] / 2, b["d"] / 2
    kinds = THEME[b["kind"]].split()
    for _ in range(15):
        side = R.randrange(4); k = R.choice(kinds); r = PROPS[k][1]["r"]
        out = R.uniform(.35, .8) + r
        if side < 2: lx, lz = R.uniform(-hw, hw), (hd + out) * (1 if side == 0 else -1)
        else: lx, lz = (hw + out) * (1 if side == 2 else -1), R.uniform(-hd, hd)
        if side == 0 and abs(lx) < 1.1: continue  # keep doors usable
        if b["kind"] == "windmill": lx *= 1.15; lz *= 1.15
        x, z = to_world(b["x"], b["z"], b["rot"], lx, lz)
        put(k, x, z, b["rot"] + R.choice([0, 90, 180, 10, -14]))
# Little scenes.
for k, x, z in [("snowman", 21.5, 5.3), ("snowman", 23.4, 7.2), ("snowman", -8.5, 14.8), ("snowman", 9, -14), ("snowman", -29.5, 13), ("snowman", 14, 21),
                ("sled", 21, 6.6), ("sled", 25.4, 8), ("sled", 10.2, -13), ("mailbox", 3.8, -13.2), ("mailbox", -11.5, 1.4), ("gingerbread", 11, -9),
                ("gingerbread", -9.6, 12), ("snowglobe", 10.4, 6.6), ("snowglobe", -5.6, -11.6), ("candy_cane", -.9, 11), ("candy_cane", -2.9, 11.2),
                ("candy_cane", 9.9, 1.8), ("candy_cane", 10.1, -1.6), ("candy_cane", -9.9, -2.9), ("candy_cane", -10, .9),
                ("nutcracker", -1, -12), ("nutcracker", 2.6, -12)]:
    put(k, x, z, 45 + R.uniform(-30, 30))
# Loose scatter over the grass.
tries = 0
while len(props) < 268 and tries < 6000:
    tries += 1
    x, z = R.uniform(-33, 33), R.uniform(-33, 33)
    if path_gap(x, z) < .5 or math.hypot(x, z) < 11 or pond_gap(x, z) < 1.15: continue
    k = R.choice("bush bush bush stump logs potted_fir hay crate snowman barrel gift_small bush stump sled basket candy_cane lantern".split())
    if put(k, x, z) and R.random() < .45:
        for _ in range(3): put(R.choice(["crate", "barrel", "bush", "stump", "gift_small"]), x + R.uniform(-1.4, 1.4), z + R.uniform(-1.4, 1.4))

# Trees: groves inside, then a wall of forest outside the walkable square.
trees = []  # x, z, scale, variant, rot
def tree(x, z, s, v):
    trees.append([round(x, 2), round(z, 2), round(s, 2), v, R.randrange(360)])
    if abs(x) < HALF + 1 and abs(z) < HALF + 1: circles.append([round(x, 2), round(z, 2), round(.34 * s, 2), 50])
for _ in range(5000):
    if len(trees) >= 74: break
    x, z = R.uniform(-35, 35), R.uniform(-35, 35)
    if path_gap(x, z) < 1 or math.hypot(x, z) < 12.5 or pond_gap(x, z) < 1.25: continue
    if any(math.hypot(x - t[0], z - t[1]) < 2.3 for t in trees): continue
    if any(obb_gap(x, z, *b[:5]) < 1.5 for b in boxes if b[5] > 2): continue
    # Keep big crowns off the camera side (+x,+z) of front doors.
    if clear(x, z, 1.0): tree(x, z, R.uniform(.8, 1.3), R.choice([0, 0, 1, 1, 2, 3]))
g = 2.7
n = int(56 / g)
for i in range(-n, n + 1):
    for j in range(-n, n + 1):
        x, z = i * g + R.uniform(-.9, .9), j * g + R.uniform(-.9, .9)
        if max(abs(x), abs(z)) < HALF + 1.2 or path_gap(x, z) < .6: continue
        tree(x, z, R.uniform(1.0, 1.6), R.choice([0, 0, 0, 1, 1, 2]))

for b in boxes: b[:] = [round(v, 3) for v in b]
out = dict(half=HALF, pond=POND, well=WELL, paths=[dict(w=w, stone=s, pts=p) for w, s, p in PATHS], buildings=buildings,
           stalls=[list(s) for s in STALLS], fences=fence_segs, garlands=[list(g) for g in GARLANDS],
           props=props, trees=trees, boxes=boxes, circles=circles)
json.dump(out, open(os.path.join(ROOT, "shared/village.json"), "w"), separators=(",", ":"))
from collections import Counter
print(len(props), "props", len(trees), "trees", len(boxes), "boxes", len(circles), "circles")
print(Counter(G["props"][p[0]]["id"] for p in props))
