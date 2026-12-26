# Places the castle, houses, windmills, wells, the stone bridge, props, dry-stone walls and
# vegetation sets into Tools/world_data/placements.json, which Tools/build_world.py turns into map actors.
# Run: python Tools/place_village.py

import json
import math
import os
import random

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA = os.path.join(ROOT, "Tools", "world_data")
world = json.load(open(os.path.join(DATA, "world.json"), encoding="utf-8"))
prefabs = json.load(open(os.path.join(DATA, "prefabs.json"), encoding="utf-8"))["prefabs"]

RNG = random.Random(4242)
RIVER_HALF = float(world["river_half_width_m"])
HALF = float(world["half_m"])
ROADS = world["roads"]
POIS = world["pois"]
STARTS = world["player_starts"]
NPCS = world["npcs"]
FIELDS = world["fields"]
LAKE = world["lake"]
BRIDGE = world["bridge"]
CASTLE = world["castle"]
river_n_pts = world["river_north"]
river_s_pts = world["river_south"]


def interp_river(pts, y):
    ys = [p[1] for p in pts]
    t = (y - ys[0]) / (ys[1] - ys[0])
    i = max(0, min(len(pts) - 2, int(math.floor(t))))
    f = max(0.0, min(1.0, t - i))
    return pts[i][0] * (1 - f) + pts[i + 1][0] * f


def seg_dist(px, py, ax, ay, bx, by):
    vx, vy = bx - ax, by - ay
    l2 = vx * vx + vy * vy
    t = max(0.0, min(1.0, ((px - ax) * vx + (py - ay) * vy) / l2)) if l2 > 0 else 0.0
    return math.hypot(px - (ax + t * vx), py - (ay + t * vy))


def road_dist(x, y):
    best = 1e9
    for line in ROADS:
        for (ax, ay), (bx, by) in zip(line[:-1], line[1:]):
            if abs(ax - x) > 120 and abs(bx - x) > 120 and abs(ay - y) > 120 and abs(by - y) > 120:
                continue
            d = seg_dist(x, y, ax, ay, bx, by)
            if d < best:
                best = d
    return best


def lake_q(x, y):
    a = math.radians(LAKE["yaw"])
    dx, dy = x - LAKE["cx"], y - LAKE["cy"]
    u = dx * math.cos(a) + dy * math.sin(a)
    v = -dx * math.sin(a) + dy * math.cos(a)
    q0 = math.sqrt((u / LAKE["rx"]) ** 2 + (v / LAKE["ry"]) ** 2)
    ang = math.atan2(v, u)
    wob = 1.0 + 0.085 * math.sin(3.0 * ang + 0.7) + 0.045 * math.sin(5.0 * ang + 2.1) + 0.03 * math.sin(8.0 * ang + 0.3)
    return q0 * wob


# Extra tributaries added 2026-12 (the old north/south rivers are handled analytically below).
NEW_RIVERS = [rv for rv in world.get("rivers", []) if rv.get("name") not in ("north", "south")]


def stream_dist(x, y, rv):
    """Distance in metres to a stream centreline (segments far away are skipped)."""
    best = 1e9
    pts = rv["pts"]
    for (ax, ay), (bx, by) in zip(pts[:-1], pts[1:]):
        if (ax - x) * (bx - x) > 0.0 and abs(ax - x) > 90.0 and abs(bx - x) > 90.0:
            continue
        if (ay - y) * (by - y) > 0.0 and abs(ay - y) > 90.0 and abs(by - y) > 90.0:
            continue
        d = seg_dist(x, y, ax, ay, bx, by)
        if d < best:
            best = d
    return best


def water_dist(x, y):
    """Approximate distance in metres to open water (negative when inside)."""
    q = lake_q(x, y)
    d = (q - 0.86) * 170.0
    if -335.0 < y < 800.0:
        d = min(d, abs(x - interp_river(river_n_pts, y)) - RIVER_HALF)
    if -930.0 < y < -360.0:
        d = min(d, abs(x - interp_river(river_s_pts, y)) - (RIVER_HALF + 1.0))
    for rv in NEW_RIVERS:
        d = min(d, stream_dist(x, y, rv) - float(rv["half_width_m"]) - 1.0)
    return d


def in_field(x, y, margin=0.0, skip_meadow=False):
    for fld in FIELDS:
        if skip_meadow and fld["kind"] == 3:
            continue
        a = math.radians(fld["yaw"])
        dx, dy = x - fld["cx"], y - fld["cy"]
        u = dx * math.cos(a) + dy * math.sin(a)
        v = -dx * math.sin(a) + dy * math.cos(a)
        if abs(u) < fld["w"] * 0.5 + margin and abs(v) < fld["d"] * 0.5 + margin:
            return True
    return False


def prefab_radius(pf):
    return math.hypot(pf["fx"], pf["fy"]) / 100.0


def prefab_yaw_for_road(pf, tangent_deg):
    if pf["fy"] > pf["fx"]:
        return tangent_deg + 90.0
    return tangent_deg


prefab_pool = ["geb_01", "geb_00", "geb_08", "geb_05", "geb_07", "geb_06", "geb_09", "geb_10", "geb_06", "geb_05",
               "geb_00", "geb_10", "geb_09", "geb_07", "geb_08"]

SETTLEMENTS = [
    {"name": "dorf", "cx": 170.0, "cy": -320.0, "rx": 98.0, "ry": 84.0, "clear": 27.0, "target": 16, "ring": 6, "road_max": 78.0},
    {"name": "burgdorf", "cx": 56.0, "cy": 92.0, "rx": 32.0, "ry": 28.0, "clear": 11.0, "target": 4, "ring": 1, "road_max": 28.0},
    {"name": "muehle", "cx": 410.0, "cy": 95.0, "rx": 60.0, "ry": 54.0, "clear": 11.0, "target": 4, "ring": 0, "road_max": 40.0},
    {"name": "seedorf", "cx": -72.0, "cy": -506.0, "rx": 52.0, "ry": 46.0, "clear": 9.0, "target": 6, "ring": 2, "road_max": 36.0},
    {"name": "fischerdorf", "cx": -500.0, "cy": -190.0, "rx": 42.0, "ry": 36.0, "clear": 8.0, "target": 4, "ring": 1, "road_max": 28.0},
]

placed = []  # (x, y, r, prefab, yaw, settlement)
structures = []


def can_place(x, y, r, pad, min_road=None):
    cx, cy, rx, ry = pad["cx"], pad["cy"], pad["rx"], pad["ry"]
    rho = math.hypot((x - cx) / rx, (y - cy) / ry)
    if rho > 0.80:
        return False
    if math.hypot(x - cx, y - cy) < pad["clear"] + r * 0.45:
        return False
    road_need = (min_road if min_road is not None else 3.4)
    if road_dist(x, y) < r + road_need:
        return False
    for ox, oy in ((r * 0.72, 0), (-r * 0.72, 0), (0, r * 0.72), (0, -r * 0.72)):
        if road_dist(x + ox, y + oy) < 2.6:
            return False
        if water_dist(x + ox, y + oy) < 7.0:
            return False
        if in_field(x + ox, y + oy, 1.0):
            return False
    if water_dist(x, y) < 8.0 + r:
        return False
    if abs(x) > HALF - 40 or abs(y) > HALF - 40:
        return False
    if math.hypot(x - CASTLE["x"], y - CASTLE["y"]) < r + 46.0:
        return False
    for (px, py, pr, _pid, _pyaw, _pset) in placed:
        if math.hypot(x - px, y - py) < r + pr + 2.2:
            return False
    for ps in STARTS:
        if math.hypot(x - ps["x"], y - ps["y"]) < r + 3.0:
            return False
    for npc in NPCS:
        if math.hypot(x - npc["x"], y - npc["y"]) < r + 2.5:
            return False
    return True


def add_structure(prefab, x, y, yaw, pad_name, z=None, use_z=False):
    pf = prefabs[prefab]
    r = prefab_radius(pf)
    placed.append((x, y, r, prefab, yaw, pad_name))
    entry = {"prefab": prefab, "x": round(x, 2), "y": round(y, 2), "yaw": round(yaw % 360.0, 1), "settlement": pad_name}
    if use_z:
        entry["use_z"] = True
        entry["z"] = round(z, 2)
    structures.append(entry)


# --- fixed landmarks ---------------------------------------------------------------------------
# Windmills: mill hamlet (geb_02) and the farm hill above the fields (geb_03).
add_structure("geb_02", 410.0, 97.0, 25.0, "muehle")
add_structure("geb_03", 196.0, 200.0, -20.0, "osthuegel")
# Wells (prefab brunnen) on the village squares.
add_structure("brunnen", 170.0, -318.0, 0.0, "dorf")
add_structure("brunnen", 56.0, 88.0, 35.0, "burgdorf")
add_structure("brunnen", -72.0, -504.0, 0.0, "seedorf")

# --- castle "Die Feste der Krone" on the crag --------------------------------------------------
CATH = "/Game/Abandoned_Cathedral/Assets/"
MESH = {
    "tower_1": CATH + "tower_1/Static_Mesh/SM_tower_1",
    "tower_2": CATH + "tower_2/Static_Mesh/SM_Tower_2",
    "tower_4": CATH + "Tower_4/Static_Mesh/SM_tower_4",
    "tower_5": CATH + "tower_5/Static_Mesh/SM_tower_5",
    "tower_6": CATH + "tower_6/Static_Mesh/SM_tower_6",
    "wall_1": CATH + "Wall_1/Static_Mesh/SM_wall_1",
    "arch_1": CATH + "arch_1-2/Static_Mesh/SM_arch_1_",
    "cone": "/Engine/BasicShapes/Cone",
}
TOWER_H = {"tower_1": 10.2, "tower_2": 8.0, "tower_4": 8.98, "tower_5": 8.99, "tower_6": 5.05}


def c_actor(mesh, dx, dy, dz, scale, yaw=0.0, collision=None):
    if isinstance(scale, (int, float)):
        scale = (scale, scale, scale)
    a = [mesh, round(dx * 100.0, 1), round(dy * 100.0, 1), round(dz * 100.0, 1), 0.0, round(yaw, 2), 0.0,
         round(scale[0], 4), round(scale[1], 4), round(scale[2], 4)]
    if collision:
        a.append(collision)
    return a


def add_tower(actors, x, y, base, sb, top, st, spire_d, spire_h, yaw=0.0):
    actors.append(c_actor(MESH[base], x, y, 0.0, sb, yaw))
    ztop = TOWER_H[base] * sb * 0.975
    if top:
        actors.append(c_actor(MESH[top], x, y, ztop, st, yaw + 12.0))
        ztop += TOWER_H[top] * st * 0.97
    if spire_h > 0.0:
        actors.append(c_actor(MESH["cone"], x, y, ztop + spire_h * 0.5, (spire_d, spire_d, spire_h), yaw, collision="none"))


def add_castle_wall(actors, a, b):
    ax, ay = a
    bx, by = b
    dx, dy = bx - ax, by - ay
    length = math.hypot(dx, dy)
    if length < 0.5:
        return
    n = max(1, int(round(length / 3.9)))
    seg = length / n
    ang = math.degrees(math.atan2(dy, dx)) - 90.0
    ux, uy = dx / length, dy / length
    for k in range(n):
        px = ax + ux * (k * seg)
        py = ay + uy * (k * seg)
        actors.append(c_actor(MESH["wall_1"], px, py, 0.0, (1.45, seg / 4.04, 1.75), ang))


def build_castle_prefab():
    actors = []
    # Curtain wall ring; the front edge (local -Y) keeps a gap for the gatehouse.
    ring = [(-26.0, -15.0), (-8.6, -21.0), (8.6, -21.0), (26.0, -15.0), (29.0, 0.0), (25.0, 16.0),
            (13.0, 22.0), (-13.0, 22.0), (-25.0, 16.0), (-29.0, 0.0)]
    for a, b in zip(ring, ring[1:] + ring[:1]):
        if a == (-8.6, -21.0) and b == (8.6, -21.0):
            continue
        add_castle_wall(actors, a, b)

    # Gatehouse: two towers and a big pointed arch (walk-through, no collision on the arch).
    add_tower(actors, -8.2, -22.8, "tower_2", 1.08, "tower_6", 1.00, 7.2, 5.0, 20.0)
    add_tower(actors, 8.2, -22.8, "tower_2", 1.08, "tower_6", 1.00, 7.2, 5.0, 200.0)
    actors.append(c_actor(MESH["arch_1"], 5.05, -22.8, 0.0, (1.35, 2.05, 1.50), 90.0, collision="none"))

    # Corner towers with tall conical slate roofs.
    add_tower(actors, -25.5, 16.5, "tower_4", 1.12, "tower_5", 1.00, 6.8, 6.0, 15.0)
    add_tower(actors, 25.0, 15.5, "tower_4", 1.05, "tower_6", 1.05, 7.0, 5.2, 75.0)
    add_tower(actors, -26.5, -14.5, "tower_2", 1.15, "tower_6", 1.05, 6.8, 4.8, 110.0)
    add_tower(actors, 26.5, -14.0, "tower_4", 1.00, "tower_6", 1.05, 6.4, 5.2, 160.0)

    # Central keep (Bergfried) - tallest tower, visible from the whole valley.
    add_tower(actors, 0.0, 7.5, "tower_4", 1.38, "tower_5", 1.15, 7.4, 7.8, 35.0)
    # Two flanking towers inside the walls.
    add_tower(actors, -15.0, 9.0, "tower_1", 1.25, None, 1.0, 9.0, 7.0, 55.0)
    add_tower(actors, 15.0, 5.0, "tower_2", 1.30, "tower_6", 1.00, 7.2, 5.8, 130.0)

    return {"actors": actors, "fx": 3300.0, "fy": 2700.0, "height": 3100.0, "count": len(actors), "kind": "burg",
            "roofs": [], "src": [CASTLE["x"], CASTLE["y"]]}


prefabs["burg"] = build_castle_prefab()
structures.append({"prefab": "burg", "x": CASTLE["x"], "y": CASTLE["y"], "yaw": CASTLE["yaw"], "settlement": "burg",
                   "use_z": True, "z": round(CASTLE["z"] - 0.15, 2), "scale": 1.06})
placed.append((CASTLE["x"], CASTLE["y"], 45.0, "burg", CASTLE["yaw"], "burg"))
print("castle: %d actors" % prefabs["burg"]["count"])

# --- stone bridge across the lake outflow (Abandoned Cathedral kit) ----------------------------
DECK_DZ = 600.0
DECK_Z = 8.5 + DECK_DZ / 100.0 - 2.2   # base_z + deck offset (see BRIDGE_BASE_Z in build_world_data)
bridge_actors = []
n_tiles = 13
step = 4.06
for i in range(n_tiles):
    dx = -(n_tiles - 1) * step * 0.5 + i * step
    bridge_actors.append(["/Game/Abandoned_Cathedral/Assets/floor_1/Static_Mesh/SM_floor_1", round(dx * 100.0, 1), 0.0,
                          DECK_DZ, 0.0, 0.0, 0.0, 1.03, 1.08, 1.0])
for pdx in (-16.0, 0.0, 16.0):
    for pdy in (-165.0, 165.0):
        bridge_actors.append(["/Game/Abandoned_Cathedral/Assets/arch_1-2/Static_Mesh/SM_arch_pillar_1", pdx * 100.0, pdy,
                              0.0, 0.0, 0.0, 0.0, 1.15, 1.5, 2.55])
for side in (-212.0, 212.0):
    n_rails = 19
    for i in range(n_rails):
        dx = -(n_rails - 1) * 2.85 * 0.5 + i * 2.85
        bridge_actors.append(["/Game/Abandoned_Cathedral/Assets/handrail_1-5/Static_Mesh/SM_handrail_1", round(dx * 100.0, 1), side,
                              DECK_DZ + 9.0, 0.0, 90.0, 0.0, 0.95, 0.95, 1.0])
prefabs["bruecke"] = {"actors": bridge_actors, "fx": 2700.0, "fy": 250.0, "height": 780.0, "count": len(bridge_actors),
                      "kind": "bruecke", "roofs": [], "src": [BRIDGE["cx"], BRIDGE["cy"]]}
structures.append({"prefab": "bruecke", "x": BRIDGE["cx"], "y": BRIDGE["cy"], "yaw": BRIDGE["yaw"], "settlement": "bruecke",
                   "use_z": True, "z": round(float(BRIDGE["base_z"]), 2)})
placed.append((BRIDGE["cx"], BRIDGE["cy"], 34.0, "bruecke", BRIDGE["yaw"], "bruecke"))
placed.append((POIS["bruecke_ost"]["x"], POIS["bruecke_ost"]["y"], 8.0, "reserved", 0.0, "reserved"))
placed.append((POIS["bruecke_west"]["x"], POIS["bruecke_west"]["y"], 8.0, "reserved", 0.0, "reserved"))

# --- settlement houses -------------------------------------------------------------------------
pool_cursor = 0
for pad in SETTLEMENTS:
    name = pad["name"]
    count = sum(1 for s in structures if s.get("settlement") == name and prefabs[s["prefab"]].get("kind") == "haus")
    ring_target = pad["ring"]
    ring_added = 0
    if ring_target > 0:
        for ang_deg in range(0, 360, 9):
            if ring_added >= ring_target:
                break
            ang = math.radians(ang_deg + (17 if name == "dorf" else 0))
            for _ in range(len(prefab_pool)):
                pid = prefab_pool[pool_cursor % len(prefab_pool)]
                pf = prefabs[pid]
                r = prefab_radius(pf)
                radius = pad["clear"] + r + 2.0
                x = pad["cx"] + math.cos(ang) * radius
                y = pad["cy"] + math.sin(ang) * radius * 0.86
                yaw = math.degrees(ang) + 90.0
                if can_place(x, y, r, pad, min_road=2.2):
                    add_structure(pid, x, y, yaw, name)
                    ring_added += 1
                    count += 1
                    pool_cursor += 1
                    break
                pool_cursor += 1
    guard = 0
    while count < pad["target"] and guard < 40:
        guard += 1
        added_this_round = False
        for line in ROADS:
            for (ax, ay), (bx, by) in zip(line[:-1], line[1:]):
                seg_len = math.hypot(bx - ax, by - ay)
                if seg_len < 1.0:
                    continue
                tx, ty = (bx - ax) / seg_len, (by - ay) / seg_len
                nx, ny = -ty, tx
                tangent = math.degrees(math.atan2(ty, tx))
                steps = int(seg_len // 7.0)
                for s in range(steps + 1):
                    if count >= pad["target"]:
                        break
                    px, py = ax + tx * (s * 7.0 + 3.5), ay + ty * (s * 7.0 + 3.5)
                    rho = math.hypot((px - pad["cx"]) / pad["rx"], (py - pad["cy"]) / pad["ry"])
                    if rho > 0.76:
                        continue
                    if math.hypot(px - pad["cx"], py - pad["cy"]) > pad["road_max"]:
                        continue
                    for side in (1.0, -1.0):
                        if count >= pad["target"]:
                            break
                        tried = 0
                        while tried < 3:
                            pid = prefab_pool[(pool_cursor + tried * 3) % len(prefab_pool)]
                            pf = prefabs[pid]
                            r = prefab_radius(pf)
                            off = r + 5.2
                            x = px + nx * side * off
                            y = py + ny * side * off
                            yaw = prefab_yaw_for_road(pf, tangent) + (0.0 if side > 0 else 180.0)
                            tried += 1
                            if can_place(x, y, r, pad):
                                add_structure(pid, x, y, yaw, name)
                                count += 1
                                added_this_round = True
                                pool_cursor += 1
                                break
        if not added_this_round:
            break
    print("%-12s houses=%d" % (name, count))

# --- props -------------------------------------------------------------------------------------
M = "/Game/Megascans/3D_Assets/"
PROP_MESHES = {
    "barrelA": M + "WoodenBarrelA/SM_WoodenBarrelA",
    "barrelB": M + "WoodenBarrelB/SM_WoodenBarrelB",
    "bench": M + "OldWoodenBench/SM_OldWoodenBench",
    "table": M + "OldWoodenTable/SM_OldWoodenTable",
    "hitch": M + "HorseHitchingPost/SM_HorseHitchingPost",
    "trough": M + "OldWoodenTrough/SM_OldWoodenTrough",
    "box": M + "WoodenBox/SM_WoodenBox",
    "wheelbarrow": M + "WoodenWheelbarrow/SM_WoodenWheelbarrow",
    "bucket": M + "OldWoodenBucketA/SM_OldWoodenBucketA",
    "chest": M + "OldWoodenChest/SM_OldWoodenChest",
    "sign": "/Game/Meshes/Townsign/SM_Townsign",
    "fence1": "/Game/Meshes/Houses/MODULAR_ASSETS/SM_HouseFence_01",
    "fence2": "/Game/Meshes/Houses/MODULAR_ASSETS/SM_HouseFence_02",
    "fence3": "/Game/Meshes/Houses/MODULAR_ASSETS/SM_HouseFence_03",
    "log": M + "TreeLog/SM_TreeLog",
    "stump": M + "OldStump/SM_OldStump",
    "logpile": M + "TreeLog/SM_TreeLog",
    "scarecrow": M + "OldWoodenPole/SM_OldWoodenPole",
}
props = []


def prop_ok(x, y, clear=1.6):
    if water_dist(x, y) < 6.0:
        return False
    if road_dist(x, y) < clear:
        return False
    for (px, py, pr, pid, pyaw, pset) in placed:
        if pid == "reserved":
            continue
        rr = 0.8 if pid in ("brunnen",) else pr * 0.62
        if pid == "bruecke":
            rr = 3.0
        if pid in ("burg",):
            rr = 12.0
        if math.hypot(x - px, y - py) < rr + 0.5:
            return False
    for p in props:
        if math.hypot(x - p["x"], y - p["y"]) < 1.3:
            return False
    for ps in STARTS:
        if math.hypot(x - ps["x"], y - ps["y"]) < 2.5:
            return False
    return True


def add_prop(key, x, y, yaw=0.0, scale=1.0):
    if not prop_ok(x, y):
        return False
    props.append({"mesh": PROP_MESHES[key], "x": round(x, 2), "y": round(y, 2), "yaw": round(yaw % 360.0, 1), "scale": round(scale, 3)})
    return True


# Main square of the Dorf (well at 170, -318).
for (key, dx, dy, yaw, sc) in [
    ("bench", -5.0, -6.5, 20, 1.15), ("bench", 5.5, 2.5, 200, 1.1), ("table", 8.5, -6.0, 75, 1.05),
    ("barrelA", 3.0, -9.5, 15, 1.5), ("barrelA", 4.2, -9.0, 80, 1.35), ("barrelB", 9.8, 3.6, 40, 1.05),
    ("hitch", -10.5, 4.0, 100, 1.0), ("trough", -12.0, 8.0, 15, 1.0), ("box", 10.8, -4.0, 30, 1.25),
    ("sign", -15.0, -1.5, 160, 1.0), ("wheelbarrow", 12.0, -0.5, 110, 1.4),
]:
    add_prop(key, 170.0 + dx, -316.0 + dy, yaw, sc)

rng2 = random.Random(77)
prop_keys = ["barrelA", "barrelB", "box", "bucket", "chest", "wheelbarrow", "bench", "trough"]
for s in structures:
    if s.get("settlement") not in ("dorf", "burgdorf", "muehle", "seedorf", "fischerdorf"):
        continue
    pf = prefabs[s["prefab"]]
    if pf.get("kind") != "haus":
        continue
    r = prefab_radius(pf)
    n = 2 if rng2.random() < 0.55 else 1
    for _ in range(n):
        for attempt in range(6):
            ang = rng2.uniform(0, 2 * math.pi)
            d = r * 0.92 + rng2.uniform(0.4, 1.4)
            x = s["x"] + math.cos(ang) * d
            y = s["y"] + math.sin(ang) * d
            key = prop_keys[rng2.randrange(len(prop_keys))]
            sc = {"barrelA": 1.45, "barrelB": 1.05, "box": 1.25, "bucket": 1.0, "chest": 1.6, "wheelbarrow": 1.45,
                  "bench": 1.15, "trough": 1.0}[key]
            if add_prop(key, x, y, rng2.uniform(0, 360), sc):
                break

# Milestone props near the hero path, castle forecourt, bridge and hamlets.
for (key, x, y, yaw, sc) in [
    ("sign", 100.0, -66.0, 120, 1.0),
    ("hitch", -34.0, 139.0, 10, 1.0),
    ("sign", 64.0, 80.0, 20, 1.0),
    ("sign", -104.0, -488.0, 300, 1.0),
    ("sign", 398.0, 78.0, 60, 1.0),
    ("logpile", 22.0, 44.0, 30, 0.9),
    ("stump", 28.0, 52.0, 0, 1.5),
    ("log", 30.0, 58.0, 110, 0.55),
    ("barrelA", 52.0, 84.0, 0, 1.4),
    ("bench", -46.0, 140.0, 120, 1.1),
    ("trough", -30.0, 134.0, 40, 1.0),
    ("barrelB", -86.0, -516.0, 30, 1.0),
    ("wheelbarrow", -60.0, -516.0, 200, 1.4),
    ("bench", -488.0, -180.0, 80, 1.1),
    ("barrelA", -496.0, -202.0, 10, 1.3),
    ("logpile", 118.0, 432.0, 15, 0.9),
    ("stump", 128.0, 424.0, 0, 1.6),
    ("chest", 20.0, 46.0, 40, 1.3),
    ("barrelA", 24.0, 40.0, 70, 1.2),
]:
    add_prop(key, x, y, yaw, sc)
print("props placed:", len(props))

# --- dry-stone walls along the hero path and field edges ----------------------------------------
wall_runs = [
    [(72.0, 4.0), (68.0, 16.0), (63.0, 30.0), (58.0, 46.0), (62.0, 64.0), (62.0, 80.0)],
    [(-52.0, 41.0), (-22.0, 46.0), (8.0, 52.0)],
    [(37.0, 52.0), (40.0, 64.0), (43.0, 78.0)],
    [(29.0, -148.0), (33.0, -130.0), (37.0, -112.0)],
    [(60.0, -232.0), (64.0, -216.0), (68.0, -200.0)],
    [(-60.0, 353.0), (-28.0, 357.0), (4.0, 360.0)],
]
walls = []
wall_rng = random.Random(909)
for run in wall_runs:
    for (ax, ay), (bx, by) in zip(run[:-1], run[1:]):
        length = math.hypot(bx - ax, by - ay)
        yaw = math.degrees(math.atan2(by - ay, bx - ax))
        n = max(1, int(round(length / 3.25)))
        for k in range(n):
            t = (k + 0.5) / n
            x = ax + (bx - ax) * t + wall_rng.uniform(-0.25, 0.25)
            y = ay + (by - ay) * t + wall_rng.uniform(-0.25, 0.25)
            walls.append([round(x, 2), round(y, 2), round(wall_rng.uniform(0.92, 1.08), 3),
                          round(yaw + wall_rng.uniform(-4.0, 4.0), 1), wall_rng.randrange(0, 4)])
print("dry-stone walls:", len(walls))

# --- vegetation mesh sets ----------------------------------------------------------------------
SPRUCE = "/Game/ThirdParty/PN_interactiveSpruceForest/Meshes/"
CATHF = "/Game/Abandoned_Cathedral/Foliage/Nanite_Foliage/"
NAN = "/Game/Nanite_Env_Bundle_1/StunningNaturalPlace/Meshes/"
MG = "/Game/Megascans/3D_Plants/"
MGA = "/Game/Megascans/3D_Assets/"
vegetation = {
    "trees": [
        [CATHF + "Birch_1-2/Static_Mesh/SM_Birch_02"],                                          # 0 giant broadleaf
        [CATHF + "Birch_1-2/Static_Mesh/SM_Birch_01", NAN + "Foliage/Trees/S_Pine_Type_1_Medium_1",
         SPRUCE + "half/high/spruce_half_01", SPRUCE + "half/high/spruce_half_03",
         CATHF + "Birch_1-2/Static_Mesh/SM_Birch_01", SPRUCE + "half/high/spruce_half_02"],     # 1 mixed
        [SPRUCE + "full/high/spruce_full_01", SPRUCE + "full/high/spruce_full_02", SPRUCE + "full/high/spruce_full_03",
         NAN + "Foliage/Trees/S_Pine_Type_1_Medium_1", SPRUCE + "half/high/spruce_half_01",
         SPRUCE + "half/high/spruce_half_02"],                                                  # 2 conifers
    ],
    "bushes": [
        [NAN + "Foliage/Bush/S_Bush_Type_1_Small_1", NAN + "Foliage/Bush/S_Bush_Type_1_Small_2",
         NAN + "Foliage/Bush/S_Bush_Type_1_Small_3", NAN + "Foliage/Bush/S_Bush_Type_1_Small_4",
         NAN + "Foliage/Bush/S_Bush_Type_1_Small_5", CATHF + "Bush_1-2/Static_Mesh/SM_Bush_01",
         CATHF + "Bush_1-2/Static_Mesh/SM_Bush_02"],
    ],
    "rocks": [
        [NAN + "Rocks/S_Rock_Type_1_with_Moss_1", NAN + "Rocks/S_Rock_Type_1_with_Moss_3",
         NAN + "Rocks/S_Rock_Type_1_with_Moss_4", NAN + "Rocks/S_Rock_Type_2_Medium_2",
         NAN + "Rocks/S_Rock_Type_2_Medium_3", NAN + "Rocks/S_Rock_Type_4_Large_4"],
        [MGA + "IcelandicBoulder/SM_IcelandicBoulder", MGA + "GraniteRockAssembly/SM_GraniteRockAssembly",
         MGA + "MossyRocksA/SM_MossyRocksA", MGA + "IcelandicMossyRock/SM_IcelandicMossyRock",
         MGA + "MossyRock/SM_MossyRock"],
    ],
    "cliffs": [
        [NAN + "Cliffs/S_Cliff_Type_10_Medium_1", NAN + "Cliffs/S_Cliff_Type_12_Medium_1",
         NAN + "Cliffs/S_Cliff_Type_15_Medium_1", NAN + "Cliffs/S_Cliff_Type_2_Medium_1",
         NAN + "Cliffs/S_Cliff_Type_5_Medium_1", NAN + "Cliffs/S_Cliff_Type_9_Medium_1"],
    ],
    "grass": [
        [CATHF + "Grass_1-3/Static_Mesh/SM_grass_01", CATHF + "Grass_1-3/Static_Mesh/SM_grass_02",
         CATHF + "Grass_1-3/Static_Mesh/SM_grass_03"],
        [NAN + "Foliage/Grass/S_Grass_Type_1_Medium_1", NAN + "Foliage/Grass/S_Grass_Type_1_Medium_2",
         NAN + "Foliage/Grass/S_Grass_Type_1_Medium_3", NAN + "Foliage/Grass/S_Grass_Type_1_Small_6",
         MG + "ThatchingGrass/SM_ThatchingGrass00_V2", MG + "ThatchingGrass/SM_ThatchingGrass00_V10"],
    ],
    "crops": [
        [MG + "WheatGrassA/SM_WheatGrass00_V2", MG + "WheatGrassA/SM_WheatGrass00_V4", MG + "WheatGrassA/SM_WheatGrass00_V5",
         MG + "WheatGrassB/SM_WheatGrass01_V1", MG + "WheatGrassB/SM_WheatGrass01_V2", MG + "WheatGrassB/SM_WheatGrass01_V3",
         MG + "WheatGrassB/SM_WheatGrass01_V4"],
        [CATHF + "Grass_1-3/Static_Mesh/SM_grass_02", CATHF + "Grass_1-3/Static_Mesh/SM_grass_03",
         CATHF + "Grass_1-3/Static_Mesh/SM_grass_01"],
        [MG + "ThatchingGrass/SM_ThatchingGrass00_V6", MG + "ThatchingGrass/SM_ThatchingGrass00_V13",
         MG + "ThatchingGrass/SM_ThatchingGrass00_V18", MG + "DryPlantSetA/SM_DryPlantSet_V1",
         MG + "DryPlantSetA/SM_DryPlantSet_V2", MG + "DryPlantSetA/SM_DryPlantSet_V3"],
    ],
    "flowers": [
        [MG + "Crownbeard/SM_Crownbeard_00", MG + "Crownbeard/SM_Crownbeard_01", MG + "Crownbeard/SM_Crownbeard_02",
         MG + "Crownbeard/SM_Crownbeard_03"],
        [MG + "WhiteEverlasting/SM_WhiteEverlasting_00", MG + "WhiteEverlasting/SM_WhiteEverlasting_01",
         MG + "WhiteEverlasting/SM_WhiteEverlasting_02", MG + "WhiteEverlasting/SM_WhiteEverlasting_03",
         MG + "WhiteEverlasting/SM_WhiteEverlasting_04", MG + "WhiteEverlasting/SM_WhiteEverlasting_06",
         MG + "WhiteEverlasting/SM_WhiteEverlasting_07", MG + "WhiteEverlasting/SM_WhiteEverlasting_08"],
        [MG + "LeafyDandelions/SM_LeafyDandelions_00", MG + "LeafyDandelions/SM_LeafyDandelions_01",
         MG + "LeafyDandelions/SM_LeafyDandelions_02"],
    ],
    "ferns": [
        [MG + "FernB/SM_FernB_00", MG + "FernB/SM_FernB_01", MG + "FernB/SM_FernB_02", MG + "FernB/SM_FernB_03",
         MG + "FernB/SM_FernB_04"],
    ],
    "bushes_dz": 0.0,
    "rocks_dz": -0.10,
    "cliffs_dz": -1.05,
    "grass_dz": -0.02,
    "crops_dz": -0.02,
    "flowers_dz": -0.01,
    "ferns_dz": -0.02,
}

used = sorted(set(s["prefab"] for s in structures))
out = {
    "prefabs": {k: prefabs[k] for k in used},
    "structures": structures,
    "props": props,
    "walls": walls,
    "wall_meshes": [M + "MossyStoneWallA/SM_MossyStoneWallA", M + "MossyStoneWallB/SM_MossyStoneWallB",
                    M + "MossyStoneWallC/SM_MossyStoneWallC_00", M + "MossyStoneWallC/SM_MossyStoneWallC_01"],
    "vegetation": vegetation,
}
with open(os.path.join(DATA, "placements.json"), "w", encoding="utf-8") as f:
    json.dump(out, f)
print("structures:", len(structures), "prefabs used:", used)
for s in structures:
    pf = prefabs[s["prefab"]]
    print("  %-8s %-10s (%7.1f, %7.1f) yaw=%5.1f  size=%.1fx%.1f m" % (
        s["prefab"], s["settlement"], s["x"], s["y"], s["yaw"], pf["fx"] / 100, pf["fy"] / 100))
