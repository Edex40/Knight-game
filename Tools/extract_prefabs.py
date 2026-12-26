# Extracts building prefabs (assembled houses, windmill, well) from the actor dump of the
# Quixel "Medieval Village Megascans Sample" map.
# Input:  Saved/sample_external_sm.jsonl (written by Tools/_tmp_dump_ext.py via the C++ helper)
# Output: Tools/world_data/prefabs.json
# Run:    python Tools/extract_prefabs.py

import json, math, os
from collections import Counter, defaultdict

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
rows = []
for line in open(os.path.join(ROOT, "Saved", "sample_external_sm.jsonl"), encoding="utf-8"):
    d = json.loads(line)
    if d.get("summary"):
        continue
    d["name"] = d["mesh"].split("/")[-1].split(".")[0]
    rows.append(d)

wings = [r for r in rows if "/WindmillWings/" in r["mesh"]]
house = []
for r in rows:
    if "/Game/Meshes/Houses/" not in r["mesh"]:
        continue
    bx, by, bz, ex, ey, ez = r["bounds"]
    if max(ex, ey, ez) > 1600 or abs(bx) > 6000 or abs(by) > 10000:
        continue
    house.append(r)
print("house actors:", len(house))


def cluster(items, margin):
    k = len(items)
    p = list(range(k))

    def f(a):
        while p[a] != a:
            p[a] = p[p[a]]
            a = p[a]
        return a

    CELL = 600.0
    grid = defaultdict(list)
    for i, r in enumerate(items):
        bx, by, bz, ex, ey, ez = r["bounds"]
        for gx in range(int((bx - ex - margin) // CELL), int((bx + ex + margin) // CELL) + 1):
            for gy in range(int((by - ey - margin) // CELL), int((by + ey + margin) // CELL) + 1):
                grid[(gx, gy)].append(i)
    for i, r in enumerate(items):
        bx, by, bz, ex, ey, ez = r["bounds"]
        for j in grid[(int(bx // CELL), int(by // CELL))]:
            if j <= i:
                continue
            r2 = items[j]
            bx2, by2, _, ex2, ey2, _ = r2["bounds"]
            if abs(bx - bx2) <= ex + ex2 + margin and abs(by - by2) <= ey + ey2 + margin:
                a, b = f(i), f(j)
                if a != b:
                    p[a] = b
    cl = defaultdict(list)
    for i in range(k):
        cl[f(i)].append(i)
    return cl


def make_prefab(items):
    minx = min(r["bounds"][0] - r["bounds"][3] for r in items)
    maxx = max(r["bounds"][0] + r["bounds"][3] for r in items)
    miny = min(r["bounds"][1] - r["bounds"][4] for r in items)
    maxy = max(r["bounds"][1] + r["bounds"][4] for r in items)
    bottoms = sorted(r["bounds"][2] - r["bounds"][5] for r in items)
    base_z = bottoms[max(0, int(len(bottoms) * 0.2))]
    cx, cy = (minx + maxx) * 0.5, (miny + maxy) * 0.5
    actors = []
    top = -1e9
    for r in items:
        actors.append([
            r["mesh"].split(".")[0],
            round(r["loc"][0] - cx, 1), round(r["loc"][1] - cy, 1), round(r["loc"][2] - base_z, 1),
            round(r["rot"][0], 2), round(r["rot"][1], 2), round(r["rot"][2], 2),
            round(r["scale"][0], 4), round(r["scale"][1], 4), round(r["scale"][2], 4),
        ])
        top = max(top, r["bounds"][2] + r["bounds"][5] - base_z)
    return {
        "actors": actors,
        "fx": round((maxx - minx) * 0.5, 1), "fy": round((maxy - miny) * 0.5, 1),
        "height": round(top, 1), "count": len(actors),
    }


clusters = cluster(house, 20.0)
sizes = sorted(((len(v), k) for k, v in clusters.items()), reverse=True)
prefabs = {}
idx = 0
for size, k in sizes:
    if size < 18:
        continue
    items = [house[i] for i in clusters[k]]
    pf = make_prefab(items)
    if pf["fx"] > 1600 or pf["fy"] > 1600:
        print("skip huge cluster", pf["fx"], pf["fy"])
        continue
    cx = sum(i["bounds"][0] for i in items) / len(items)
    cy = sum(i["bounds"][1] for i in items) / len(items)
    # attach windmill wings near this cluster
    attached = []
    for w in list(wings):
        if abs(w["bounds"][0] - cx) < pf["fx"] + 350 and abs(w["bounds"][1] - cy) < pf["fy"] + 350:
            attached.append(w)
            wings.remove(w)
    if attached:
        allitems = items + attached
        # recompute pivot without changing XY bounds of the building
        pf = make_prefab(items)
        minx = min(r["bounds"][0] - r["bounds"][3] for r in items)
        maxx = max(r["bounds"][0] + r["bounds"][3] for r in items)
        miny = min(r["bounds"][1] - r["bounds"][4] for r in items)
        maxy = max(r["bounds"][1] + r["bounds"][4] for r in items)
        bottoms = sorted(r["bounds"][2] - r["bounds"][5] for r in items)
        base_z = bottoms[max(0, int(len(bottoms) * 0.2))]
        cx0, cy0 = (minx + maxx) * 0.5, (miny + maxy) * 0.5
        for w in attached:
            pf["actors"].append([
                w["mesh"].split(".")[0], round(w["loc"][0] - cx0, 1), round(w["loc"][1] - cy0, 1), round(w["loc"][2] - base_z, 1),
                round(w["rot"][0], 2), round(w["rot"][1], 2), round(w["rot"][2], 2),
                round(w["scale"][0], 4), round(w["scale"][1], 4), round(w["scale"][2], 4),
            ])
            pf["height"] = round(max(pf["height"], w["bounds"][2] + w["bounds"][5] - base_z), 1)
        pf["count"] = len(pf["actors"])
        pf["kind"] = "muehle"
    else:
        pf["kind"] = "haus"
    roofs = sorted(set(r["name"] for r in items if "/Roofs/" in r["mesh"] or "/RoofConst" in r["mesh"] or "Roof_" in r["name"] or "Roof0" in r["name"]))
    pf["roofs"] = roofs[:4]
    pf["src"] = [round(cx), round(cy)]
    name = "geb_%02d" % idx
    prefabs[name] = pf
    print("%s kind=%-6s n=%3d size=%.1fx%.1f m h=%.1f m src=(%.0f,%.0f) roofs=%s" % (name, pf["kind"], pf["count"], pf["fx"] / 100, pf["fy"] / 100, pf["height"] / 100, cx, cy, roofs[:3]))
    idx += 1

# Well prefab from the assembled well in the sample map
well_items = [r for r in rows if ("/Game/Meshes/Well/" in r["mesh"] or "/Game/Meshes/WellHole/" in r["mesh"])]
if well_items:
    cxw = sum(r["loc"][0] for r in well_items if "Hole" not in r["mesh"]) / max(1, len([r for r in well_items if "Hole" not in r["mesh"]]))
    cyw = sum(r["loc"][1] for r in well_items if "Hole" not in r["mesh"]) / max(1, len([r for r in well_items if "Hole" not in r["mesh"]]))
    sel = [r for r in well_items if math.hypot(r["loc"][0] - cxw, r["loc"][1] - cyw) < 400]
    base = min(r["bounds"][2] - r["bounds"][5] for r in sel) + 30.0
    actors = []
    for r in sel:
        actors.append([r["mesh"].split(".")[0], round(r["loc"][0] - cxw, 1), round(r["loc"][1] - cyw, 1), round(r["loc"][2] - base, 1),
                       round(r["rot"][0], 2), round(r["rot"][1], 2), round(r["rot"][2], 2),
                       round(r["scale"][0], 4), round(r["scale"][1], 4), round(r["scale"][2], 4)])
    prefabs["brunnen"] = {"actors": actors, "fx": 230.0, "fy": 230.0, "height": 400.0, "count": len(actors), "kind": "brunnen", "roofs": [], "src": [round(cxw), round(cyw)]}
    print("brunnen n=%d" % len(actors))

out = {"prefabs": prefabs}
with open(os.path.join(ROOT, "Tools", "world_data", "prefabs.json"), "w", encoding="utf-8") as f:
    json.dump(out, f)
print("wrote prefabs.json:", len(prefabs))
