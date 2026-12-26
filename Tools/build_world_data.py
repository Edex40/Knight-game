# Generates the terrain heightmap, ground mask and placement data for the open world map
# "Das Tal der Krone" (/Game/Maps/KronenfallTal).
# Style reference: rolling medieval valley with a castle on a rocky crag, patchwork fields,
# dense mixed forest, a lake in a forested gorge with a stone bridge, and high snowy mountains.
# Run with the normal Python interpreter (numpy + Pillow):
#   python Tools/build_world_data.py
# Outputs:
#   Tools/world_data/heightmap.r16   16-bit heightmap (1009 x 1009)
#   Tools/world_data/ground_mask.png 1024 x 1024 mask
#        R = dirt (roads, squares, castle courtyard), G = forest floor,
#        B = gravel banks (lake/river), A = field type (0.30 green crop, 0.62 wheat, 0.95 plowed)
#   Tools/world_data/world.json      POIs, roads, vegetation candidates, player starts, NPC spots
#   Saved/world_preview.png          top-down preview for review

import json
import math
import os

import numpy as np
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_DIR = os.path.join(ROOT, "Tools", "world_data")
os.makedirs(OUT_DIR, exist_ok=True)
os.makedirs(os.path.join(ROOT, "Saved"), exist_ok=True)

HALF = 1008.0            # map spans [-1008, +1008] metres (2016 m x 2016 m)
SIZE = 2.0 * HALF
QUAD_M = 2.0
VERTS = int(SIZE / QUAD_M) + 1   # 1009
RIVER_HALF = 11.0
WATER_Z = 8.0
rng = np.random.default_rng(20261225)

# Lake in the south-west: (cx, cy, rx, ry, yaw_deg, depth_at_centre)
LAKE = (-230.0, -310.0, 235.0, 135.0, 15.0)
LAKE_DEPTH = 10.5
CASTLE = (-60.0, 170.0, 36.0)   # x, y, yaw_deg (gate faces local -Y -> towards the spawn side)
BRIDGE_Y = -470.0
BRIDGE_HALF_LEN = 26.0
BRIDGE_BASE_Z = WATER_Z - 2.2
BRIDGE_DECK_Z = WATER_Z + 3.8


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def lake_q(x, y):
    """Normalised elliptical distance to the lake (1.0 = nominal shore)."""
    cx, cy, rx, ry, yaw = LAKE
    a = math.radians(yaw)
    dx, dy = x - cx, y - cy
    u = dx * math.cos(a) + dy * math.sin(a)
    v = -dx * math.sin(a) + dy * math.cos(a)
    q0 = np.sqrt((u / rx) ** 2 + (v / ry) ** 2)
    # irregular shoreline with bays and headlands
    ang = np.arctan2(v, u)
    wobble = 1.0 + 0.085 * np.sin(3.0 * ang + 0.7) + 0.045 * np.sin(5.0 * ang + 2.1) + 0.03 * np.sin(8.0 * ang + 0.3)
    return q0 * wobble


def river_north_x(y):
    return -370.0 - 45.0 * np.sin((y + 230.0) / 180.0) + 30.0 * np.sin((y + 230.0) / 70.0) - 0.10 * (y + 230.0)


def river_south_x(y):
    return -95.0 + 70.0 * np.sin((y + 400.0) / 160.0) + 18.0 * np.sin((y + 400.0) / 55.0)


# Extra tributaries (added 2026-12): control points in metres, resampled to 12 m polylines.
# Both routes follow the low valley floors found in the heightmap (terrain below ~38 m along the
# whole reach), stay clear of villages, roads, fields and the castle and end inside the lake or
# the north river bed. All of them use the same water surface height (WATER_Z) as the lake and
# the old rivers.
SNOW_Z = 152.0
PLAY_HALF = 880.0
_RIVER_CTRL = [
    # westbach: from the west forest hills eastwards along a low valley floor (y ~ -420) into the lake.
    ("westbach", 11.0, [(-806.0, -412.0), (-760.0, -420.0), (-720.0, -424.0), (-680.0, -422.0), (-640.0, -420.0),
                        (-600.0, -418.0), (-560.0, -418.0), (-520.0, -414.0), (-490.0, -410.0), (-465.0, -398.0),
                        (-450.0, -378.0), (-440.0, -358.0), (-433.0, -342.0)]),
    # nordbach: from the north-east forest hills westwards into the north river.
    ("nordbach", 11.0, [(470.0, 840.0), (420.0, 800.0), (362.0, 756.0), (300.0, 700.0), (240.0, 660.0), (180.0, 638.0),
                        (120.0, 612.0), (60.0, 590.0), (0.0, 575.0), (-60.0, 560.0), (-120.0, 546.0), (-180.0, 535.0),
                        (-240.0, 527.0), (-300.0, 520.0), (-360.0, 512.0), (-400.0, 507.0), (-433.0, 497.0)]),
]
STREAM_CUT_M = 32.0   # deepest cut below the surrounding terrain


def _resample_polyline(ctrl, step=12.0):
    pts = []
    for (ax, ay), (bx, by) in zip(ctrl[:-1], ctrl[1:]):
        seg = math.hypot(bx - ax, by - ay)
        n = max(1, int(round(seg / step)))
        for i in range(n):
            t = i / float(n)
            pts.append((ax + (bx - ax) * t, ay + (by - ay) * t))
    pts.append((ctrl[-1][0], ctrl[-1][1]))
    return [[round(px, 2), round(py, 2)] for px, py in pts]


NEW_RIVERS = [{"name": n, "half_width_m": hw, "pts": _resample_polyline(ctrl)} for (n, hw, ctrl) in _RIVER_CTRL]


def _polyline_dist(px, py, pts):
    best = np.full(px.shape, 1e9)
    for (ax, ay), (bx, by) in zip(pts[:-1], pts[1:]):
        vx, vy = bx - ax, by - ay
        l2 = vx * vx + vy * vy
        if l2 < 1e-9:
            continue
        t = np.clip(((px - ax) * vx + (py - ay) * vy) / l2, 0.0, 1.0)
        dd = (px - (ax + t * vx)) ** 2 + (py - (ay + t * vy)) ** 2
        best = np.minimum(best, dd)
    return np.sqrt(best)


def new_river_dist(x, y):
    """Distance in metres to the nearest extra stream centreline (1e9 far away)."""
    x = np.asarray(x, dtype=np.float64)
    y = np.asarray(y, dtype=np.float64)
    x, y = np.broadcast_arrays(x, y)
    out = np.full(x.shape, 1e9)
    for rv in NEW_RIVERS:
        pts = rv["pts"]
        xs = [p[0] for p in pts]
        ys = [p[1] for p in pts]
        pad = 50.0 + rv["half_width_m"]
        sel = (x > min(xs) - pad) & (x < max(xs) + pad) & (y > min(ys) - pad) & (y < max(ys) + pad)
        if sel.any():
            out[sel] = np.minimum(out[sel], _polyline_dist(x[sel], y[sel], pts))
    return out


# Bridge geometry: perpendicular to the south river at BRIDGE_Y
_bp1 = np.array([float(river_south_x(BRIDGE_Y - 1.0)), BRIDGE_Y - 1.0])
_bp2 = np.array([float(river_south_x(BRIDGE_Y + 1.0)), BRIDGE_Y + 1.0])
_flow = _bp2 - _bp1
_flow /= np.hypot(_flow[0], _flow[1])
_baxis = np.array([_flow[1], -_flow[0]])      # points to the east bank
BRIDGE_C = np.array([float(river_south_x(BRIDGE_Y)), BRIDGE_Y])
BRIDGE_YAW = math.degrees(math.atan2(_baxis[1], _baxis[0]))
BRIDGE_EAST = BRIDGE_C + _baxis * BRIDGE_HALF_LEN
BRIDGE_WEST = BRIDGE_C - _baxis * BRIDGE_HALF_LEN

# (name, cx, cy, height, sx, sy, flat_fraction)
HILLS = [
    ("burg_skirt", -60.0, 170.0, 34.0, 205.0, 195.0, 0.20),
    ("burg_crag", -60.0, 170.0, 30.0, 74.0, 70.0, 0.36),
    ("burg_spur", -30.0, 118.0, 16.0, 60.0, 48.0, 0.0),
    ("aussichtshuegel", 120.0, 18.0, 6.5, 60.0, 52.0, 0.10),
    ("kieselhuegel", 134.0, -40.0, 5.0, 36.0, 30.0, 0.10),
    ("riesenhuegel", 86.0, -56.0, 4.5, 30.0, 26.0, 0.12),
    ("seeblick", -5.0, -172.0, 23.0, 68.0, 56.0, 0.25),
    ("seeruecken_nord", -300.0, -120.0, 26.0, 190.0, 105.0, 0.0),
    ("seeruecken_west", -650.0, -300.0, 44.0, 130.0, 220.0, 0.0),
    ("seeruecken_sued", -330.0, -565.0, 38.0, 210.0, 110.0, 0.0),
    ("suedwest_wald", -560.0, -660.0, 30.0, 190.0, 150.0, 0.0),
    ("muehlenberg", 410.0, 95.0, 15.0, 110.0, 95.0, 0.25),
    ("nordhuegel", 260.0, 520.0, 26.0, 170.0, 140.0, 0.0),
    ("nordost_huegel", 620.0, 520.0, 34.0, 210.0, 180.0, 0.0),
    ("ostwald", 650.0, -60.0, 24.0, 150.0, 200.0, 0.0),
    ("suedost_huegel", 560.0, -480.0, 30.0, 190.0, 170.0, 0.0),
    ("suedhuegel", 240.0, -700.0, 24.0, 180.0, 140.0, 0.0),
    ("weilerhuegel", -260.0, 470.0, 18.0, 130.0, 110.0, 0.0),
    ("westhuegel", -640.0, 120.0, 30.0, 150.0, 190.0, 0.0),
    ("nordwest_huegel", -520.0, 640.0, 38.0, 190.0, 160.0, 0.0),
    ("osthuegel", 330.0, 330.0, 10.0, 110.0, 90.0, 0.0),
    # extra knolls and low ridges so the open valley floor rolls instead of lying flat
    ("kuppe_seeblick_n", -34.0, -108.0, 5.5, 48.0, 34.0, 0.0),
    ("kuppe_ost", 208.0, -44.0, 6.0, 52.0, 40.0, 0.10),
    ("kuppe_ost_s", 196.0, 62.0, 5.0, 44.0, 36.0, 0.0),
    ("kuppe_mitte", 34.0, 150.0, 5.5, 46.0, 38.0, 0.0),
    ("kuppe_sued", 112.0, -246.0, 5.0, 52.0, 40.0, 0.0),
    ("kuppe_nord", 96.0, 262.0, 7.0, 62.0, 50.0, 0.0),
    ("kuppe_ost2", 330.0, 152.0, 8.0, 72.0, 60.0, 0.0),
    ("kuppe_wald_w", -240.0, 150.0, 9.0, 82.0, 72.0, 0.0),
    ("kuppe_wald_s", 430.0, -300.0, 7.0, 72.0, 62.0, 0.0),
    ("kuppe_west", -420.0, 40.0, 10.0, 82.0, 72.0, 0.0),
    ("kuppe_suedost", 330.0, -560.0, 9.0, 86.0, 70.0, 0.0),
    ("kuppe_nordost", 470.0, 380.0, 9.0, 84.0, 72.0, 0.0),
]

# (name, cx, cy, height, sx, sy) - high rocky summits on the rim (snow above ~170 m)
PEAKS = [
    ("nordost", 860.0, 780.0, 230.0, 230.0, 200.0),
    ("nord", 40.0, 930.0, 240.0, 300.0, 150.0),
    ("nordwest", -820.0, 800.0, 210.0, 220.0, 200.0),
    ("west", -930.0, 60.0, 220.0, 140.0, 280.0),
    ("suedwest", -800.0, -800.0, 230.0, 250.0, 220.0),
    ("sued", 120.0, -920.0, 240.0, 300.0, 150.0),
    ("suedost", 830.0, -760.0, 210.0, 230.0, 220.0),
    ("ost", 940.0, 60.0, 200.0, 140.0, 270.0),
    ("nordmitte", -420.0, 860.0, 150.0, 190.0, 130.0),
    ("westmitte", -880.0, -360.0, 160.0, 140.0, 170.0),
    ("ostmitte", 880.0, -360.0, 150.0, 140.0, 170.0),
]

# Lower foothill summits in front of the rim so the mountain wall has several layers.
FOOTHILLS = [
    ("vorberg_nw", -640.0, 690.0, 95.0, 240.0, 180.0),
    ("vorberg_no", 640.0, 700.0, 100.0, 230.0, 170.0),
    ("vorberg_n", 150.0, 760.0, 88.0, 250.0, 140.0),
    ("vorberg_sw", -590.0, -640.0, 95.0, 210.0, 170.0),
    ("vorberg_so", 600.0, -700.0, 100.0, 220.0, 170.0),
    ("vorberg_s", -150.0, -790.0, 85.0, 260.0, 140.0),
    ("vorberg_w", -780.0, -90.0, 90.0, 170.0, 230.0),
    ("vorberg_o", 790.0, -140.0, 88.0, 180.0, 220.0),
    ("vorberg_so2", 420.0, -770.0, 80.0, 200.0, 150.0),
    ("vorberg_nw2", -430.0, 770.0, 82.0, 210.0, 150.0),
]

# (name, cx, cy, w, d, yaw_deg, kind)   kind: 0 wheat, 1 green crop, 2 plowed, 3 meadow
FIELDS = [
    ("f01", -18.0, 28.0, 76.0, 34.0, 10.0, 0),
    ("f02", 24.0, 82.0, 60.0, 28.0, 16.0, 2),
    ("f03", 72.0, 58.0, 68.0, 32.0, -10.0, 1),
    ("f04", 128.0, 66.0, 64.0, 32.0, 12.0, 0),
    ("f05", -44.0, 84.0, 62.0, 28.0, 2.0, 0),
    ("f06", 62.0, -18.0, 74.0, 34.0, -4.0, 0),
    ("f07", -12.0, -78.0, 78.0, 36.0, 8.0, 1),
    ("f08", 68.0, -138.0, 68.0, 32.0, -14.0, 0),
    ("f09", -78.0, -28.0, 64.0, 30.0, 18.0, 3),
    ("f10", 152.0, -138.0, 62.0, 30.0, 6.0, 2),
    ("f11", 102.0, -218.0, 74.0, 34.0, -8.0, 0),
    ("f12", 28.0, -262.0, 62.0, 30.0, 12.0, 1),
    ("f13", 285.0, -380.0, 72.0, 34.0, -10.0, 0),
    ("f14", 285.0, -270.0, 64.0, 32.0, 12.0, 1),
    ("f15", 258.0, -178.0, 70.0, 32.0, -4.0, 0),
    ("f16", 338.0, -158.0, 62.0, 30.0, 18.0, 2),
    ("f17", 370.0, -236.0, 68.0, 32.0, -12.0, 0),
    ("f18", 334.0, -48.0, 72.0, 34.0, 10.0, 1),
    ("f19", 268.0, 22.0, 66.0, 30.0, -8.0, 0),
    ("f20", 212.0, 98.0, 60.0, 28.0, 18.0, 3),
    ("f21", 356.0, 28.0, 62.0, 30.0, 2.0, 2),
    ("f22", 474.0, 8.0, 66.0, 30.0, 12.0, 0),
    ("f23", 470.0, 172.0, 60.0, 28.0, -14.0, 1),
    ("f24", 516.0, 96.0, 58.0, 28.0, 6.0, 0),
    ("f25", 392.0, -86.0, 68.0, 32.0, -6.0, 0),
    ("f26", -30.0, 336.0, 74.0, 32.0, -6.0, 0),
    ("f27", 70.0, 302.0, 60.0, 28.0, 15.0, 1),
    ("f28", 168.0, 430.0, 76.0, 36.0, 5.0, 0),
    ("f29", -128.0, 302.0, 60.0, 30.0, 20.0, 3),
    ("f30", -6.0, -530.0, 54.0, 26.0, 5.0, 0),
    ("f31", -82.0, -598.0, 58.0, 28.0, -10.0, 1),
    ("f32", 386.0, -344.0, 70.0, 32.0, 10.0, 0),
    ("f33", 458.0, -252.0, 60.0, 28.0, -6.0, 1),
    ("f34", 530.0, -420.0, 64.0, 30.0, 16.0, 0),
    ("f35", -566.0, -30.0, 56.0, 28.0, 0.0, 1),
    ("f36", 130.0, 214.0, 58.0, 28.0, -12.0, 0),
    ("f37", -520.0, -85.0, 64.0, 30.0, 10.0, 0),
    ("f38", -330.0, 20.0, 66.0, 30.0, -8.0, 1),
    ("f39", -180.0, -45.0, 62.0, 28.0, 14.0, 0),
    ("f40", -560.0, 120.0, 60.0, 28.0, 12.0, 3),
    ("f41", -300.0, 330.0, 64.0, 30.0, 5.0, 0),
    ("f42", -420.0, 300.0, 66.0, 30.0, -10.0, 1),
    ("f43", 350.0, 200.0, 60.0, 28.0, 10.0, 0),
]
FIELD_MASK_VALUE = {0: 0.62, 1: 0.30, 2: 0.95, 3: 0.0}

# (name, cx, cy, rx, ry, target_height_or_None, strength, flat_fraction)
_PAD_DEFS = [
    ("burg", CASTLE[0], CASTLE[1], 104.0, 98.0, None, 0.97, 0.40),
    ("dorf", 170.0, -320.0, 98.0, 84.0, 24.0, 0.95, 0.70),
    ("burgdorf", 56.0, 92.0, 32.0, 28.0, None, 0.90, 0.70),
    ("muehle", 410.0, 95.0, 60.0, 54.0, None, 0.95, 0.70),
    ("seedorf", -72.0, -506.0, 52.0, 46.0, 17.5, 0.93, 0.50),
    ("fischerdorf", -500.0, -190.0, 42.0, 36.0, None, 0.93, 0.65),
    ("bruecke_ost", float(BRIDGE_EAST[0]), float(BRIDGE_EAST[1]), 36.0, 32.0, BRIDGE_DECK_Z, 0.95, 0.28),
    ("bruecke_west", float(BRIDGE_WEST[0]), float(BRIDGE_WEST[1]), 36.0, 32.0, BRIDGE_DECK_Z, 0.95, 0.28),
]


def base_height(x, y):
    """Rolling valley floor (no hills, no pads, no border, no water)."""
    x = np.asarray(x, dtype=np.float64)
    y = np.asarray(y, dtype=np.float64)
    base = (22.0
            + 3.2 * np.sin(x / 230.0 + 0.6) * np.cos(y / 190.0 - 0.3)
            + 2.0 * np.sin((x + y) / 150.0 + 1.2)
            + 1.2 * np.sin(x / 80.0 - y / 95.0)
            # medium rolling waves so the valley floor never lies flat
            + 3.6 * np.sin(x / 86.0 + 2.1) * np.cos(y / 98.0 + 0.5)
            + 2.4 * np.sin((0.60 * x - 0.80 * y) / 57.0 + 1.4)
            + 1.3 * np.sin((0.90 * x + 0.44 * y) / 31.0 + 0.2))
    hills = np.zeros_like(x)
    for i, (name, cx, cy, h, sx, sy, flat) in enumerate(HILLS):
        # skewed outline and off-centre summit: no hill is a symmetric ellipse
        dx = x - cx
        dy = y - cy
        wx = dx * (1.0 + 0.15 * np.sin(dy / sy * 2.1 + 0.9 * i)) + 0.20 * sy * np.sin(dy / sy * 1.7 + 1.3 * i)
        wy = dy * (1.0 + 0.13 * np.sin(dx / sx * 1.8 + 1.1 * i)) + 0.18 * sx * np.sin(dx / sx * 1.5 + 0.7 * i)
        rho = np.sqrt((wx / sx) ** 2 + (wy / sy) ** 2)
        if flat > 0.0:
            t = np.clip((rho - flat) / (1.0 - flat), 0.0, 1.0)
            prof = 0.5 + 0.5 * np.cos(np.pi * t)
        else:
            prof = 0.5 + 0.5 * np.cos(np.pi * np.clip(rho, 0.0, 1.0))
        prof = np.where(rho < 1.0, prof, 0.0)
        hills += prof * h
    detail = (0.44 * np.sin(x / 21.0 + 0.4) * np.cos(y / 26.0 + 0.9) + 0.24 * np.sin(x / 9.1) * np.sin(y / 11.7)
              + 0.30 * np.sin((x * 0.7 + y * 0.7) / 13.5 + 0.3) * np.cos((x * 0.6 - y * 0.8) / 17.0))
    detail = detail * (1.0 + 0.5 * np.clip(hills / 20.0, 0.0, 1.5))
    return base + hills + detail


# Resolve pad target heights from the raw terrain so settlements sit naturally.
PADS = []
for (name, cx, cy, rx, ry, target, strength, flat_frac) in _PAD_DEFS:
    if target is None:
        target = round(float(base_height(cx, cy)) * 2.0) / 2.0
    PADS.append((name, cx, cy, rx, ry, target, strength, flat_frac))


def terrain(x, y, with_diag=False):
    """Returns terrain height in metres for arrays x, y."""
    x = np.asarray(x, dtype=np.float64)
    y = np.asarray(y, dtype=np.float64)
    raw_base = base_height(x, y)
    h = raw_base
    hills_diag = h - 0.0

    # Border mountain ring: warped so the foot and crest lines meander, never a straight wall.
    eb = np.maximum(np.abs(x), np.abs(y))
    wx = x + 58.0 * np.sin(y / 152.0 + 0.5) + 30.0 * np.sin(y / 63.0 + 2.2) + 20.0 * np.sin(x / 104.0 - 0.8)
    wy = y + 58.0 * np.sin(x / 143.0 + 1.3) + 30.0 * np.sin(x / 57.0 + 0.4) + 20.0 * np.sin(y / 101.0 + 2.0)
    e = np.maximum(np.maximum(np.abs(wx), np.abs(wy)), eb - 72.0)
    t = smoothstep(752.0, 1012.0, e)
    # alternating broad massifs and saddles from several directions (no repeating stripes)
    massif = (0.55 + 0.45 * np.sin(wx / 131.0 + 0.7) * np.cos(wy / 113.0 + 0.2)
              + 0.30 * np.sin((0.78 * wx + 0.62 * wy) / 73.0 + 1.1)
              + 0.24 * np.sin((0.48 * wx - 0.88 * wy) / 52.0 + 2.3)
              + 0.20 * np.cos((0.94 * wx + 0.34 * wy) / 41.0 + 0.4))
    massif = np.clip(72.0 + 74.0 * massif, 26.0, 220.0)
    # sharp gullies only inside irregular zones, with bent crest lines
    gully_zone = smoothstep(0.12, 0.72, 0.5 + 0.5 * np.sin(wx / 97.0 + 1.3 * np.sin(wy / 83.0) + 0.4) * np.cos(wy / 89.0 + 1.7 * np.sin(wx / 71.0)))
    crest = (0.84 * wx + 0.54 * wy) / 41.0 + 0.9 * np.sin(wy / 61.0 + 1.1 * np.sin(wx / 37.0))
    gully = 1.0 - 0.36 * gully_zone * (1.0 - np.abs(np.sin(crest)))
    ridge = (t ** 1.28) * massif * gully
    # craggy upper flanks
    ridge += (t ** 1.9) * 22.0 * (0.5 + 0.5 * np.abs(np.sin(wx / 24.0 + 0.7 * np.sin(wy / 21.0) + 0.4 * np.sin(wy / 9.0))))
    ridge += (t ** 1.6) * 10.0 * np.sin((wx - 0.6 * wy) / 17.0 + 0.4) * np.cos(wy / 14.0 + 1.1)
    # Added 2026-12: broken crest lines, rock spurs, notches and hanging gullies so the rim
    # never reads as a smooth, symmetrical wall. Every term scales with t**1.5 or higher, so the
    # playable valley floor (t = 0) is untouched.
    notch = 0.5 + 0.5 * np.sin(wx / 37.0 + 1.3 * np.sin(wy / 29.0) + 0.7) * np.cos(wy / 41.0 + 1.1 * np.sin(wx / 33.0) + 0.4)
    ridge *= 1.0 - 0.22 * smoothstep(0.55, 0.92, notch)
    spur = np.abs(np.sin((0.86 * wx - 0.50 * wy) / 29.0 + 0.8 * np.sin(wy / 47.0)))
    ridge += (t ** 1.55) * 17.0 * spur * (0.35 + 0.65 * np.abs(np.sin(wy / 53.0 + 1.9)))
    ridge += (t ** 2.1) * 14.0 * np.abs(np.sin(wx / 11.5 + 0.5 * np.sin(wy / 7.3))) * np.abs(np.cos(wy / 13.0 + 0.6 * np.sin(wx / 8.7)))
    ridge += (t ** 1.75) * 11.0 * np.sin((0.72 * wx + 0.69 * wy) / 19.0 + 1.5 * np.sin(wx / 44.0 + wy / 61.0))
    h = h + ridge

    # High rocky summits on the rim and lower foothills in front: warped, skewed, with shoulders.
    for idx, (name, cx, cy, ph, sx, sy) in enumerate(PEAKS + FOOTHILLS):
        k = 1.7 + 0.83 * idx
        px = 46.0 * np.sin(y / (150.0 + 11.0 * idx) + k) + 24.0 * np.sin(y / (61.0 + 5.0 * idx) + k * 1.7)
        py = 46.0 * np.sin(x / (144.0 + 9.0 * idx) + k * 0.7) + 24.0 * np.sin(x / (57.0 + 4.0 * idx) + k * 2.1)
        dx = (x + px) - cx
        dy = (y + py) - cy
        # one flank steep and short, the opposite one long and gentle
        dx = np.where(dx > 0.0, dx / (1.0 + 0.30 * np.sin(k)), dx / (1.0 - 0.26 * np.cos(k * 1.3)))
        dy = np.where(dy > 0.0, dy / (1.0 + 0.28 * np.cos(k * 0.9)), dy / (1.0 - 0.24 * np.sin(k * 1.6)))
        ux = dx / sx
        uy = dy / sy
        rho = np.sqrt(ux * ux + uy * uy)
        ang = np.arctan2(uy, ux)
        rho = rho * (1.0 + 0.15 * np.sin(3.0 * ang + k) + 0.08 * np.sin(5.0 * ang + 2.0 * k) + 0.05 * np.sin(7.0 * ang + 0.5 * k))
        prof = np.clip(1.0 - rho, 0.0, 1.0)
        pk = ph * (prof ** (1.45 + 0.25 * np.sin(k * 0.8)))
        # secondary shoulder summit, offset and lower
        ox = 0.55 * sx * np.cos(k * 2.3)
        oy = 0.55 * sy * np.sin(k * 2.3)
        rx2 = (dx + px * 0.6 - ox) / (0.56 * sx)
        ry2 = (dy + py * 0.6 - oy) / (0.50 * sy)
        prof2 = np.clip(1.0 - np.sqrt(rx2 * rx2 + ry2 * ry2), 0.0, 1.0)
        pk = pk + ph * 0.50 * (prof2 ** (1.6 + 0.3 * np.cos(k)))
        # jagged crest lines and broken rock faces
        pk = pk * (1.0 + 0.09 * (prof ** 0.5) * np.sin(dx / 17.0 + dy / 23.0 + k))
        pk = pk + ph * 0.15 * (prof ** 1.1) * (0.55 + 0.45 * np.sin(dx / 13.0 + k) * np.cos(dy / 11.0 + k * 1.3))
        # Added 2026-12: rock ribs, hanging gullies and notches on the summit faces.
        ribs = np.abs(np.sin(dx / 15.0 + 0.6 * np.sin(dy / 11.0 + k) + k)) * (0.55 + 0.45 * np.sin(dy / 19.0 + k * 1.3))
        notch2 = smoothstep(0.62, 0.95, 0.5 + 0.5 * np.sin(dx / 21.0 + 0.8 * np.sin(dy / 17.0) + k * 2.1) * np.sin(dy / 18.0 + 0.7 * np.sin(dx / 13.0) + k))
        pk = pk * (1.0 - 0.17 * (prof ** 0.7) * notch2)
        pk = pk + ph * 0.11 * prof * ribs
        h = h + pk

    # Keep summits inside the 16-bit landscape height range (max 255 m): compress only the alpine zone.
    h = np.where(h > 100.0, 100.0 + (h - 100.0) * 0.535, h)

    # Flattened settlement pads (per-pad flat fraction controls the plateau size).
    for name, cx, cy, rx, ry, pad_h, strength, flat_frac in PADS:
        rho = np.sqrt(((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2)
        blend = (1.0 - smoothstep(flat_frac, 1.0, rho)) * strength
        h = h * (1.0 - blend) + pad_h * blend

    # Lake carve (steep forested banks, bed below the water surface).
    q = lake_q(x, y)
    bed = (WATER_Z + 0.5) - LAKE_DEPTH * (1.0 - np.clip(q * 0.98, 0.0, 1.0) ** 2)
    mix_l = 1.0 - smoothstep(0.86, 1.09, q)
    h = h * (1.0 - mix_l) + bed * mix_l

    # North river (flows into the lake) and south outflow.
    d_n = np.abs(x - river_north_x(y))
    zone_n = smoothstep(-335.0, -235.0, y) * (1.0 - smoothstep(730.0, 800.0, y))
    mix_n = (1.0 - smoothstep(RIVER_HALF, RIVER_HALF + 22.0, d_n)) * zone_n
    bed_n = (WATER_Z - 2.4) + 2.0 * np.clip(d_n / RIVER_HALF, 0.0, 1.0) ** 2 + 0.12 * np.sin(y / 13.0)
    h = h * (1.0 - mix_n) + bed_n * mix_n

    d_s = np.abs(x - river_south_x(y))
    zone_s = smoothstep(-360.0, -440.0, y) * (1.0 - smoothstep(-850.0, -930.0, y))
    mix_s = (1.0 - smoothstep(RIVER_HALF + 1.0, RIVER_HALF + 23.0, d_s)) * zone_s
    bed_s = (WATER_Z - 2.4) + 2.0 * np.clip(d_s / (RIVER_HALF + 1.0), 0.0, 1.0) ** 2 + 0.12 * np.sin(y / 11.0)
    h = h * (1.0 - mix_s) + bed_s * mix_s

    # Extra tributaries (12 m polyline streams, see NEW_RIVERS). The bed never drops more than
    # STREAM_CUT_M below the surrounding terrain: upstream, where the ground is higher than that,
    # the channel rises above the water surface and becomes a dry ravine instead of a crater.
    d_new = new_river_dist(x, y)
    mix_new = np.where(d_new < 1e8, 1.0 - smoothstep(RIVER_HALF + 1.0, RIVER_HALF + 23.0, d_new), 0.0)
    bed_new = (WATER_Z - 2.4) + 2.0 * np.clip(d_new / (RIVER_HALF + 1.0), 0.0, 1.0) ** 2
    bed_new = np.maximum(bed_new, h - STREAM_CUT_M)
    h = h * (1.0 - mix_new) + bed_new * mix_new

    if with_diag:
        return h, {"hills": hills_diag - raw_base, "ridge": ridge,
                   "river_mix": np.maximum(np.maximum(mix_n, mix_s), mix_new),
                   "river_dist": np.minimum(np.minimum(d_n, d_s), d_new), "lake_q": q, "raw_base": raw_base}
    return h


def ground_z(x, y):
    return float(terrain(np.array([x], dtype=np.float64), np.array([y], dtype=np.float64))[0])


# ---------------------------------------------------------------------------------------------
# Roads (polylines in metres; the castle gate sits at the end of the switchback road)
# ---------------------------------------------------------------------------------------------
GATE = (CASTLE[0] + 21.0 * math.sin(math.radians(CASTLE[2])), CASTLE[1] - 21.0 * math.cos(math.radians(CASTLE[2])))
BE = (round(float(BRIDGE_EAST[0]), 1), round(float(BRIDGE_EAST[1]), 1))
BW = (round(float(BRIDGE_WEST[0]), 1), round(float(BRIDGE_WEST[1]), 1))

ROADS = [
    # Main road: Dorf -> past the start -> Burgdorf -> castle switchbacks -> gate
    [(170, -300), (150, -225), (128, -150), (114, -92), (102, -58), (86, -8), (62, 28), (52, 60), (56, 92),
     (92, 104), (82, 134),
     # spiral climb around the crag: east shelf, north flank, west flank, then the gate forecourt
     (60, 187), (32, 223), (0, 247), (-35, 258), (-69, 258), (-100, 246), (-124, 224), (-138, 195), (-140, 164),
     (-130, 137), (-112, 120), (-90, 113), (-71, 117), (-59, 128), (-50, 142),
     (round(GATE[0] - 2.0, 1), round(GATE[1] - 1.0, 1))],
    # Dorf -> Muehle
    [(170, -300), (190, -220), (220, -140), (255, -60), (290, 0), (330, 50), (372, 82), (408, 94)],
    # Muehle -> north forest loop -> castle north side
    [(408, 94), (360, 150), (300, 230), (222, 320), (150, 372), (70, 340), (5, 300), (-20, 268), (-35, 258)],
    # Dorf -> Seedorf -> bridge east end
    [(170, -300), (130, -350), (80, -405), (20, -445), (-30, -480), (-68, -504), (-98, -492), (round(BE[0] - 2.0, 1), round(BE[1] + 1.0, 1))],
    # Bridge west end -> south shore of the lake -> lake south overlook
    [(round(BW[0] + 2.0, 1), round(BW[1] - 1.0, 1)), (-200, -480), (-260, -512), (-310, -505), (-335, -470)],
    # Seedorf -> south fields
    [(-68, -504), (-30, -560), (20, -640), (55, -712), (64, -736)],
    # Forest path from the main road to the lake bluff (reference view over lake and bridge)
    [(128, -150), (96, -178), (52, -196), (14, -186), (-6, -172)],
    # Dorf -> south-east fields
    [(170, -300), (215, -340), (285, -380), (340, -360), (390, -420), (430, -500)],
]

# ---------------------------------------------------------------------------------------------
# Heightmap
# ---------------------------------------------------------------------------------------------
xs = -HALF + np.arange(VERTS) * QUAD_M
ys = -HALF + np.arange(VERTS) * QUAD_M
GX, GY = np.meshgrid(xs, ys)
HEIGHT, DIAG = terrain(GX, GY, with_diag=True)

stored = np.clip(np.rint(HEIGHT / 1.0 * 128.0 + 32768.0), 0, 65535).astype("<u2")
assert stored.shape == (VERTS, VERTS)
stored.tofile(os.path.join(OUT_DIR, "heightmap.r16"))

# Terrain slope per grid cell (cheap bilinear lookup for grass and mountain rock placement).
SLX = np.zeros_like(HEIGHT)
SLY = np.zeros_like(HEIGHT)
SLX[:, 1:-1] = (HEIGHT[:, 2:] - HEIGHT[:, :-2]) / (2.0 * QUAD_M)
SLX[:, 0] = (HEIGHT[:, 1] - HEIGHT[:, 0]) / QUAD_M
SLX[:, -1] = (HEIGHT[:, -1] - HEIGHT[:, -2]) / QUAD_M
SLY[1:-1, :] = (HEIGHT[2:, :] - HEIGHT[:-2, :]) / (2.0 * QUAD_M)
SLY[0, :] = (HEIGHT[1, :] - HEIGHT[0, :]) / QUAD_M
SLY[-1, :] = (HEIGHT[-1, :] - HEIGHT[-2, :]) / QUAD_M


def slope_grid(x, y):
    fx = np.clip((np.asarray(x, dtype=np.float64) + HALF) / QUAD_M, 0.0, VERTS - 1.001)
    fy = np.clip((np.asarray(y, dtype=np.float64) + HALF) / QUAD_M, 0.0, VERTS - 1.001)
    ix = fx.astype(np.int32)
    iy = fy.astype(np.int32)
    tx = fx - ix
    ty = fy - iy

    def samp(arr):
        return (arr[iy, ix] * (1.0 - tx) * (1.0 - ty) + arr[iy, ix + 1] * tx * (1.0 - ty)
                + arr[iy + 1, ix] * (1.0 - tx) * ty + arr[iy + 1, ix + 1] * tx * ty)

    return np.hypot(samp(SLX), samp(SLY))

# ---------------------------------------------------------------------------------------------
# Ground mask for the terrain material and for placement
# ---------------------------------------------------------------------------------------------
MASK_RES = 1024
mx = -HALF + (np.arange(MASK_RES) + 0.5) * (SIZE / MASK_RES)
MX, MY = np.meshgrid(mx, mx)
MH, MD = terrain(MX, MY, with_diag=True)
q_mask = lake_q(MX, MY)
dq = np.minimum(np.minimum(np.abs(MX - river_north_x(MY)) + np.where((MY > -335) & (MY < 800), 0.0, 1e6),
                           np.abs(MX - river_south_x(MY)) + np.where((MY < -360) & (MY > -930), 0.0, 1e6)),
                np.where(q_mask < 1.15, (q_mask - 0.86) * 170.0 + 24.0, 1e6))


def road_dist_arr(x, y, polylines):
    x = np.asarray(x, dtype=np.float64)
    y = np.asarray(y, dtype=np.float64)
    best = np.full(np.broadcast(x, y).shape, 1e9)
    for line in polylines:
        for (ax, ay), (bx, by) in zip(line[:-1], line[1:]):
            vx, vy = bx - ax, by - ay
            l2 = vx * vx + vy * vy
            if l2 < 1e-9:
                continue
            t = np.clip(((x - ax) * vx + (y - ay) * vy) / l2, 0.0, 1.0)
            dd = (x - (ax + t * vx)) ** 2 + (y - (ay + t * vy)) ** 2
            best = np.minimum(best, dd)
    return np.sqrt(best)


road_dist_m = road_dist_arr(MX, MY, ROADS)

# R: packed dirt on roads, village squares and the castle courtyard
dirt = np.clip(1.0 - smoothstep(1.4, 4.0, road_dist_m), 0.0, 1.0) * 0.92
for (name, cx, cy, rx, ry, pad_h, strength, flat_frac) in PADS:
    rho = np.sqrt(((MX - cx) / rx) ** 2 + ((MY - cy) / ry) ** 2)
    if name == "burg":
        dirt = np.maximum(dirt, (1.0 - smoothstep(0.34, 0.46, rho)) * 0.9)
    elif name in ("dorf", "muehle", "seedorf", "fischerdorf", "burgdorf"):
        scale = 0.34 if name == "dorf" else 0.42
        dirt = np.maximum(dirt, (1.0 - smoothstep(scale * 0.72, scale, rho)) * 0.85)

# G: forest floor (same patches as the tree placement)
FOREST_PATCHES = [
    (40.0, 640.0, 520.0, 230.0, 0.95),
    (-500.0, 600.0, 330.0, 250.0, 0.90),
    (640.0, 520.0, 260.0, 280.0, 0.90),
    (680.0, 40.0, 210.0, 360.0, 0.90),
    (600.0, -400.0, 280.0, 220.0, 0.85),
    (640.0, -700.0, 240.0, 200.0, 0.85),
    (60.0, -820.0, 460.0, 170.0, 0.90),
    (-330.0, -100.0, 300.0, 120.0, 0.80),
    (-650.0, -300.0, 150.0, 250.0, 0.90),
    (-420.0, -610.0, 280.0, 150.0, 0.85),
    (-700.0, 220.0, 180.0, 280.0, 0.85),
    (300.0, 255.0, 80.0, 55.0, 0.85),
    (560.0, 310.0, 150.0, 120.0, 0.80),
    # forest hugging the castle crag (flanks and behind the towers)
    (-160.0, 190.0, 58.0, 70.0, 0.80),
    (-80.0, 262.0, 90.0, 48.0, 0.85),
    (10.0, 255.0, 55.0, 42.0, 0.75),
    # copse behind the big trees on the right of the hero view
    (205.0, 40.0, 60.0, 55.0, 0.85),
    (215.0, -120.0, 62.0, 58.0, 0.75),
]


def forest_field(x, y):
    x = np.asarray(x, dtype=np.float64)
    y = np.asarray(y, dtype=np.float64)
    f = np.full(np.broadcast(x, y).shape, 0.26, dtype=np.float64)
    for (cx, cy, rx, ry, strength) in FOREST_PATCHES:
        rho2 = ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2
        f += strength * np.clip(1.0 - rho2, 0.0, 1.0) ** 0.7
    f += 0.15 * np.sin(x / 120.0 + 0.6) * np.cos(y / 105.0 - 0.2) + 0.11 * np.sin((x - y) / 77.0 + 0.9)
    f += 0.08 * np.sin(x / 43.0 + 1.3) * np.cos(y / 49.0 + 0.2) + 0.05 * np.sin((x + y) / 21.0)
    return np.clip(f, 0.0, 1.4)


forest_m = smoothstep(0.44, 0.82, forest_field(MX, MY))

# B: gravel/sand banks around lake and rivers
bank = (1.0 - smoothstep(0.87, 1.02, q_mask)) * (q_mask > 0.86) * 0.85
bank = np.maximum(bank, (1.0 - smoothstep(RIVER_HALF + 1.0, RIVER_HALF + 8.0, np.abs(MX - river_north_x(MY))))
                  * np.where((MY > -335) & (MY < 800), 0.85, 0.0))
bank = np.maximum(bank, (1.0 - smoothstep(RIVER_HALF + 2.0, RIVER_HALF + 9.0, np.abs(MX - river_south_x(MY))))
                  * np.where((MY < -370) & (MY > -920), 0.85, 0.0))
# gravel banks along the extra tributaries
bank = np.maximum(bank, (1.0 - smoothstep(RIVER_HALF + 1.0, RIVER_HALF + 9.0, new_river_dist(MX, MY))) * 0.85)
bank = np.maximum(bank, 1.0 - smoothstep(WATER_Z + 0.2, WATER_Z + 1.8, MH))
bank = np.clip(bank, 0.0, 1.0)


def field_uv(fx, fy, field):
    _, cx, cy, w, d, yaw, kind = field
    a = math.radians(yaw)
    dx, dy = fx - cx, fy - cy
    return dx * math.cos(a) + dy * math.sin(a), -dx * math.sin(a) + dy * math.cos(a)


def in_field(fx, fy, margin=0.0, kinds=None):
    fx = np.asarray(fx, dtype=np.float64)
    fy = np.asarray(fy, dtype=np.float64)
    out = np.zeros(np.broadcast(fx, fy).shape, dtype=bool)
    for fld in FIELDS:
        if kinds is not None and fld[6] not in kinds:
            continue
        _, cx, cy, w, d, yaw, kind = fld
        u, v = field_uv(fx, fy, fld)
        out |= (np.abs(u) < w * 0.5 + margin) & (np.abs(v) < d * 0.5 + margin)
    return out


# A: field type value (0.30 green crop, 0.62 wheat, 0.95 plowed, 0.0 meadow)
field_a = np.zeros_like(MX)
for fld in FIELDS:
    val = FIELD_MASK_VALUE[fld[6]]
    if val <= 0.0:
        continue
    _, fcx, fcy, fw, fd, fyaw, fkind = fld
    a = math.radians(fyaw)
    dx, dy = MX - fcx, MY - fcy
    fu = dx * math.cos(a) + dy * math.sin(a)
    fv = -dx * math.sin(a) + dy * math.cos(a)
    inside = (1.0 - smoothstep(fw * 0.5 - 1.5, fw * 0.5, np.abs(fu))) * (1.0 - smoothstep(fd * 0.5 - 1.5, fd * 0.5, np.abs(fv)))
    field_a = np.maximum(field_a, inside * val)

mask = np.zeros((MASK_RES, MASK_RES, 4), dtype=np.uint8)
mask[..., 0] = np.clip(dirt * 255.0, 0, 255).astype(np.uint8)
mask[..., 1] = np.clip(forest_m * 255.0, 0, 255).astype(np.uint8)
mask[..., 2] = np.clip(bank * 255.0, 0, 255).astype(np.uint8)
mask[..., 3] = np.clip(field_a * 255.0, 0, 255).astype(np.uint8)
Image.fromarray(mask, "RGBA").save(os.path.join(OUT_DIR, "ground_mask.png"))


def mask_value(mx_m, my_m, channel):
    ix = int(np.clip((mx_m + HALF) / SIZE * MASK_RES, 0, MASK_RES - 1))
    iy = int(np.clip((my_m + HALF) / SIZE * MASK_RES, 0, MASK_RES - 1))
    return float(mask[iy, ix, channel]) / 255.0


# ---------------------------------------------------------------------------------------------
# Water check + terrain diagnostics
# ---------------------------------------------------------------------------------------------
water_like = (HEIGHT < WATER_Z) & ((DIAG["lake_q"] < 1.1) | (DIAG["river_mix"] > 0.5))
stray = (HEIGHT < WATER_Z) & ~water_like
print("Height range: %.2f .. %.2f m" % (HEIGHT.min(), HEIGHT.max()))
print("Snow cells (>=%.0f m): %.1f %% of map" % (SNOW_Z, 100.0 * float((HEIGHT >= SNOW_Z).mean())))
print("Snow cells (>170 m): %.1f %% of map" % (100.0 * float((HEIGHT > 170.0).mean())))
print("Water cells below %.1f m: %d, stray outside lake/river: %d" % (WATER_Z, int(water_like.sum()), int(stray.sum())))
for yy in (-600, -470, -400, -310, -200, -50, 150, 400, 650):
    row = np.abs(ys - yy).argmin()
    cols = np.where(HEIGHT[row] < WATER_Z)[0]
    print("  water row y=%5d: %s" % (yy, ("%.0f m wide" % ((cols.max() - cols.min()) * QUAD_M)) if len(cols) else "dry"))
for rv in NEW_RIVERS:
    pts = np.array(rv["pts"], dtype=np.float64)
    gx_ = np.linspace(pts[:-1, 0], pts[1:, 0], 8, axis=1).ravel()
    gy_ = np.linspace(pts[:-1, 1], pts[1:, 1], 8, axis=1).ravel()
    gh_ = terrain(gx_, gy_)
    total_len = float(np.hypot(np.diff(pts[:, 0]), np.diff(pts[:, 1])).sum())
    wet = gh_ < WATER_Z - 0.3
    wet_len = float(wet.sum()) * total_len / max(1, (len(pts) - 1) * 8)
    print("  stream %-11s: %3d pts, length %.0f m, water surface (center bed < %.1f m): %.0f m (%.0f %% of reach)" % (
        rv["name"], len(rv["pts"]), total_len, WATER_Z - 0.3, wet_len, 100.0 * float(wet.mean())))

print("Pads:")
for (name, cx, cy, rx, ry, pad_h, strength, flat_frac) in PADS:
    print("  %-12s (%7.1f, %7.1f) pad_h=%.1f m, flat flat_r=%.0f m, ground_z(center)=%.1f" % (
        name, cx, cy, pad_h, flat_frac * min(rx, ry), ground_z(cx, cy)))

print("Roads (max grade per road, length):")
for i, line in enumerate(ROADS):
    worst = 0.0
    worst_at = (0.0, 0.0)
    length = 0.0
    for (ax, ay), (bx, by) in zip(line[:-1], line[1:]):
        seg = math.hypot(bx - ax, by - ay)
        length += seg
        steps = max(2, int(seg // 4.0))
        prev = None
        for s in range(steps + 1):
            t = s / steps
            px, py = ax + (bx - ax) * t, ay + (by - ay) * t
            if abs(px - float(river_south_x(py))) < 14.0 and abs(py - BRIDGE_Y) < 14.0 and i in (3, 4):
                prev = None
                continue
            z = ground_z(px, py)
            if prev is not None and seg > 0:
                g = abs(z - prev[0]) / max(0.5, math.hypot(px - prev[1], py - prev[2]))
                if g > worst:
                    worst = g
                    worst_at = (px, py)
            prev = (z, px, py)
    print("  road %d: length %.0f m, max grade %.2f at (%.0f, %.0f)" % (i, length, worst, worst_at[0], worst_at[1]))

print("Fields: kinds = %s" % {k: sum(1 for f in FIELDS if f[6] == k) for k in range(4)})
for fld in FIELDS:
    _, fcx, fcy, fw, fd, fyaw, fkind = fld
    zc = ground_z(fcx, fcy)
    q = float(lake_q(np.array([fcx]), np.array([fcy]))[0])
    issue = []
    if zc < WATER_Z + 1.0 or q < 0.95:
        issue.append("WATER(q=%.2f,z=%.1f)" % (q, zc))
    if road_dist_arr([fcx], [fcy], [l for j, l in enumerate(ROADS) if j not in (3, 4)])[0] < 3.0:
        issue.append("ROAD")
    for (name, cx, cy, rx, ry, pad_h, strength, flat_frac) in PADS:
        if name == "burg":
            continue
        rho = math.hypot((fcx - cx) / rx, (fcy - cy) / ry)
        if rho < 1.02:
            issue.append("PAD:" + name)
    if issue:
        print("  %-4s kind=%d center=(%.0f,%.0f) z=%.1f  ISSUE %s" % (fld[0], fkind, fcx, fcy, zc, ",".join(issue)))

# ---------------------------------------------------------------------------------------------
# POIs
# ---------------------------------------------------------------------------------------------
POIS = {
    "dorf": {"x": 170.0, "y": -320.0, "radius": 100.0},
    "dorf_platz": {"x": 170.0, "y": -316.0, "radius": 24.0},
    "burg": {"x": CASTLE[0], "y": CASTLE[1], "radius": 38.0},
    "burg_tor": {"x": round(GATE[0], 1), "y": round(GATE[1], 1), "radius": 6.0},
    "burgdorf": {"x": 56.0, "y": 92.0, "radius": 28.0},
    "muehle": {"x": 410.0, "y": 95.0, "radius": 44.0},
    "seedorf": {"x": -72.0, "y": -506.0, "radius": 34.0},
    "fischerdorf": {"x": -500.0, "y": -190.0, "radius": 34.0},
    "bruecke": {"x": round(float(BRIDGE_C[0]), 1), "y": round(float(BRIDGE_C[1]), 1), "radius": 5.0,
                "yaw": round(BRIDGE_YAW, 2), "half_len": BRIDGE_HALF_LEN},
    "bruecke_ost": {"x": BE[0], "y": BE[1], "radius": 8.0},
    "bruecke_west": {"x": BW[0], "y": BW[1], "radius": 8.0},
    "seeblick": {"x": -5.0, "y": -172.0, "radius": 16.0},
    "see": {"x": LAKE[0], "y": LAKE[1], "radius": 150.0},
    "start": {"x": 105.0, "y": -58.0, "radius": 20.0},
}
for p in POIS.values():
    p["z"] = ground_z(p["x"], p["y"])

river_north_line = [[round(float(river_north_x(y)), 2), float(y)] for y in np.arange(-232.0, 761.0, 12.0)]
river_south_line = [[round(float(river_south_x(y)), 2), float(y)] for y in np.arange(-404.0, -871.0, -12.0)]

# ---------------------------------------------------------------------------------------------
# Player starts (name, x, y, look_at_x, look_at_y)
# ---------------------------------------------------------------------------------------------
PLAYER_STARTS = [
    ("PlayerStart_00", 108.0, -60.0, -60.0, 170.0),      # hero view: path, fields, big trees, castle on the crag
    ("PlayerStart_01", 62.0, -150.0, -60.0, 170.0),      # fields view to castle
    ("PlayerStart_02", 165.0, -170.0, 40.0, 60.0),       # patchwork fields and knoll
    ("PlayerStart_03", 168.0, -306.0, 150.0, -318.0),    # Dorf square
    ("PlayerStart_04", 232.0, -352.0, 170.0, -320.0),    # Dorf east exit
    ("PlayerStart_05", 56.0, 86.0, -47.0, 152.0),        # Burgdorf below the castle
    ("PlayerStart_06", -41.0, 144.0, -48.0, 153.0),      # castle forecourt / gate
    ("PlayerStart_07", -30.0, -168.0, -125.0, -470.0),   # lake bluff: lake, bridge and Seedorf below
    ("PlayerStart_08", 407.0, 84.0, 410.0, 97.0),        # Muehle
    ("PlayerStart_09", -68.0, -504.0, -120.0, -480.0),   # Seedorf
    ("PlayerStart_10", -110.0, -477.0, -150.0, -468.0),  # bridge east end
    ("PlayerStart_11", 120.0, 430.0, 40.0, 500.0),       # north forest road
    ("PlayerStart_12", 560.0, 60.0, 500.0, 40.0),        # deep east forest
    ("PlayerStart_13", 330.0, -300.0, 300.0, -240.0),    # south-east fields
    ("PlayerStart_14", -495.0, -186.0, -420.0, -220.0),  # Fischerdorf on the west shore
    ("PlayerStart_15", 210.0, -610.0, 100.0, -760.0),    # south fields
    ("PlayerStart_16", -330.0, -520.0, -230.0, -290.0),  # south shore looking across the lake
    ("PlayerStart_17", 300.0, 100.0, 100.0, 140.0),      # fields looking up to the castle
]

# ---------------------------------------------------------------------------------------------
# NPC marker spots (x, y, radius_cm, speed, body_scale, female, name)
# ---------------------------------------------------------------------------------------------
NPC_SPOTS = [
    (160.0, -298.0, 700.0, 160.0, 0.97, False, "BERTHOLD"),
    (177.0, -318.0, 650.0, 150.0, 0.93, True, "ANNA"),
    (150.0, -327.0, 520.0, 160.0, 1.00, False, "HEINRICH"),
    (188.0, -295.0, 520.0, 155.0, 0.94, True, "GERTRUD"),
    (170.0, -345.0, 480.0, 160.0, 1.02, False, "KONRAD"),
    (145.0, -290.0, 480.0, 150.0, 0.91, True, "LIESEL"),
    (196.0, -335.0, 450.0, 165.0, 1.04, False, "OTTO"),
    (165.0, -282.0, 520.0, 155.0, 0.95, False, "FRIEDRICH"),
    (50.0, 88.0, 260.0, 140.0, 0.96, False, "DIETRICH"),
    (63.0, 98.0, 240.0, 140.0, 0.92, True, "MAGDA"),
    (418.0, 83.0, 280.0, 150.0, 0.98, False, "MATTHIAS"),
    (420.0, 104.0, 240.0, 150.0, 0.93, True, "KLARA"),
    (398.0, 107.0, 220.0, 150.0, 1.00, False, "LUKAS"),
    (-64.0, -498.0, 280.0, 150.0, 0.97, False, "WENDEL"),
    (-80.0, -512.0, 260.0, 140.0, 0.92, True, "HANNA"),
    (-56.0, -516.0, 220.0, 150.0, 1.00, False, "JAKOB"),
    (-493.0, -182.0, 200.0, 140.0, 0.96, False, "ELSBETH"),
    (-506.0, -196.0, 200.0, 135.0, 0.90, True, "ULRICH"),
    (-36.0, 142.0, 150.0, 130.0, 1.02, False, "BRUDER ANSELM"),
    (-24.0, -158.0, 180.0, 140.0, 1.00, True, "SCHWESTER IRMGARD"),
    (84.0, 20.0, 300.0, 150.0, 0.96, False, "WANDERER SIMON"),
    (270.0, 40.0, 320.0, 150.0, 0.98, False, "WACHMEISTER VOLKER"),
    # Added 2026-12: 42 more townsfolk, road walkers and country folk (22 -> 64 NPCs in total).
    # Village spots sit in the open square around the well (no house is placed within ~31 m of a
    # settlement centre); road walkers stand on a road point so they always have free ground.
    # Dorf square
    (162.0, -306.0, 300.0, 150.0, 0.96, True, "GERDA"),
    (178.0, -308.0, 300.0, 155.0, 1.01, False, "WILHELM"),
    (156.0, -324.0, 280.0, 145.0, 0.92, True, "ADELHEID"),
    (180.0, -330.0, 300.0, 155.0, 0.98, False, "BERNHARD"),
    (166.0, -332.0, 280.0, 150.0, 0.94, True, "KUNIGUNDE"),
    (150.0, -304.0, 260.0, 150.0, 1.03, False, "EBERHARD"),
    # Burgdorf
    (55.0, 95.0, 150.0, 140.0, 0.95, True, "HILDEGARD"),
    (59.0, 89.0, 140.0, 140.0, 1.00, False, "SIEGMUND"),
    # Muehle
    (402.0, 84.0, 180.0, 150.0, 0.92, True, "WALBURGA"),
    (424.0, 106.0, 170.0, 150.0, 0.98, False, "REINHARD"),
    (400.0, 112.0, 160.0, 145.0, 0.93, True, "TRAUDEL"),
    # Seedorf
    (-70.0, -496.0, 170.0, 150.0, 0.97, False, "ANSGAR"),
    (-76.0, -504.0, 170.0, 145.0, 0.92, True, "ROSWITHA"),
    (-68.0, -520.0, 180.0, 150.0, 1.00, False, "GOTTFRIED"),
    (-86.0, -510.0, 150.0, 140.0, 0.93, True, "EDELTRAUD"),
    # Fischerdorf
    (-498.0, -186.0, 120.0, 140.0, 0.99, False, "LORENZ"),
    (-506.0, -182.0, 130.0, 135.0, 0.92, True, "MARGIT"),
    (-492.0, -192.0, 120.0, 140.0, 0.96, False, "VALENTIN"),
    # castle forecourt
    (-44.0, 136.0, 120.0, 130.0, 0.94, True, "BIRGIT"),
    (-30.0, 148.0, 100.0, 130.0, 1.01, False, "SEBASTIAN"),
    # main road Dorf -> castle
    (138.0, -188.0, 280.0, 150.0, 0.95, True, "KATHARINA"),
    (112.0, -84.0, 220.0, 150.0, 0.97, False, "HUGO"),
    (74.0, 10.0, 260.0, 150.0, 0.94, True, "BERTA"),
    (60.0, 84.0, 140.0, 140.0, 0.99, False, "ALBRECHT"),
    # road Dorf -> Muehle
    (205.0, -180.0, 300.0, 155.0, 0.97, False, "KASPAR"),
    (272.0, -30.0, 300.0, 155.0, 0.93, True, "EMMA"),
    # road Dorf -> south-east fields
    (250.0, -362.0, 280.0, 150.0, 0.96, False, "MARTIN"),
    (360.0, -388.0, 300.0, 150.0, 1.00, False, "ENGELBERT"),
    # road Seedorf -> south fields
    (20.0, -640.0, 250.0, 150.0, 0.93, True, "FRANZISKA"),
    (55.0, -712.0, 220.0, 150.0, 1.01, False, "GERHARD"),
    # north forest loop
    (300.0, 230.0, 300.0, 150.0, 0.93, True, "HELGA"),
    (222.0, 320.0, 280.0, 150.0, 0.99, False, "NIKOLAUS"),
    # bridge west -> lake south shore
    (-200.0, -480.0, 260.0, 150.0, 0.96, False, "RUDOLF"),
    # forest path to the lake bluff
    (74.0, -187.0, 230.0, 150.0, 0.95, True, "JOHANNA"),
    (33.0, -191.0, 200.0, 150.0, 0.98, False, "WERNER"),
    # lake overlook
    (-10.0, -160.0, 120.0, 140.0, 0.92, True, "LUISE"),
    # country folk on lanes and clearings
    (30.0, 150.0, 300.0, 150.0, 0.97, False, "KNECHT JOSEF"),
    (-150.0, 60.0, 300.0, 150.0, 0.95, True, "MAGD REGINA"),
    (40.0, -100.0, 260.0, 150.0, 0.94, True, "MATHILDE"),
    (236.0, -150.0, 300.0, 150.0, 0.97, False, "KNECHT PETER"),
    (600.0, -640.0, 300.0, 140.0, 0.98, False, "HOLZFAELLER ULRICH"),
    (-350.0, -640.0, 300.0, 140.0, 0.96, True, "KRAEUTERFRAU IRENE"),
]


# ---------------------------------------------------------------------------------------------
# Vegetation candidates (vectorised)
# ---------------------------------------------------------------------------------------------
def pad_rho(x, y, pad):
    name, cx, cy, rx, ry, pad_h, strength, flat_frac = pad
    return np.sqrt(((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2)


def near_start(x, y, dist):
    xa = np.asarray(x, dtype=np.float64)
    ya = np.asarray(y, dtype=np.float64)
    xa, ya = np.broadcast_arrays(xa, ya)
    out = np.zeros(xa.shape, dtype=bool)
    d2 = float(dist) * float(dist)
    for entry in PLAYER_STARTS:
        sx, sy = float(entry[1]), float(entry[2])
        out = np.logical_or(out, ((xa - sx) ** 2 + (ya - sy) ** 2) < d2)
    d2n = (float(dist) * 0.6) ** 2
    for entry in NPC_SPOTS:
        nx, ny = float(entry[0]), float(entry[1])
        out = np.logical_or(out, ((xa - nx) ** 2 + (ya - ny) ** 2) < d2n)
    return out


def water_dist(x, y):
    """Approximate distance to open water in metres (negative inside)."""
    q = lake_q(x, y)
    d_lake = np.where(q < 0.86, -1.0, (q - 0.86) * 175.0)
    d_n = np.where((y > -335) & (y < 800), np.abs(x - river_north_x(y)) - RIVER_HALF, 1e6)
    d_s = np.where((y < -360) & (y > -930), np.abs(x - river_south_x(y)) - (RIVER_HALF + 1.0), 1e6)
    d_new = new_river_dist(x, y) - (RIVER_HALF + 1.0)
    return np.minimum(np.minimum(d_lake, np.minimum(d_n, d_s)), d_new)


def slope_at(x, y):
    gx = (terrain(x + 2.0, y) - terrain(x - 2.0, y)) / 4.0
    gy = (terrain(x, y + 2.0) - terrain(x, y - 2.0)) / 4.0
    return np.hypot(gx, gy)


def jitter_grid(spacing, ox=0.0, oy=0.0, jit=0.35):
    n = int(SIZE / spacing)
    ix = np.arange(n)
    JX, JY = np.meshgrid(ix, ix)
    px = -HALF + ox + (JX + 0.5) * spacing + rng.uniform(-jit * spacing, jit * spacing, size=JX.shape)
    py = -HALF + oy + (JY + 0.5) * spacing + rng.uniform(-jit * spacing, jit * spacing, size=JX.shape)
    return px.ravel(), py.ravel()


def castle_dist(x, y):
    return np.hypot(x - CASTLE[0], y - CASTLE[1])


# Sight wedge from the hero start towards the castle: tall plants stay out of it so the
# postcard view (castle on the crag above the fields) stays open.
VIEW_FROM = (108.0, -60.0)
VIEW_TO = (-56.0, 148.0)


def view_clear(x, y):
    vx, vy = VIEW_TO[0] - VIEW_FROM[0], VIEW_TO[1] - VIEW_FROM[1]
    length = math.hypot(vx, vy)
    ux, uy = vx / length, vy / length
    dx = np.asarray(x, dtype=np.float64) - VIEW_FROM[0]
    dy = np.asarray(y, dtype=np.float64) - VIEW_FROM[1]
    d = np.hypot(dx, dy)
    cosang = (dx * ux + dy * uy) / np.maximum(d, 1e-6)
    return (d > 3.0) & (d < length * 0.80) & (cosang > math.cos(math.radians(9.5)))


def build_vegetation():
    # ---------------- Trees ----------------
    px, py = jitter_grid(5.2, 1.0, 1.0, 0.36)
    f = np.clip(forest_field(px, py), 0.0, 1.4)
    forest = smoothstep(0.44, 0.82, f)
    rock_d = road_dist_arr(px, py, ROADS)
    keep = (np.abs(px) < HALF - 14) & (np.abs(py) < HALF - 14)
    keep &= water_dist(px, py) > 5.0
    keep &= rock_d > 3.2
    keep &= ~in_field(px, py, 3.0)
    keep &= castle_dist(px, py) > 44.0
    keep &= ~near_start(px, py, 4.5)
    for (name, cx, cy, rx, ry, pad_h, strength, flat_frac) in PADS:
        lim = 1.12 if name != "burg" else 0.60
        keep &= ~(pad_rho(px, py, (name, cx, cy, rx, ry, pad_h, strength, flat_frac)) < lim)
    px, py, forest, f = px[keep], py[keep], forest[keep], f[keep]
    h = terrain(px, py)
    sl = slope_at(px, py)
    prob = np.clip(0.045 + 0.86 * forest ** 1.05, 0.0, 0.95)
    prob *= (h < 168.0) & (sl < 0.95)
    # trees avoid the snow line smoothly (fewer trees between 140 and 170 m)
    prob *= 1.0 - 0.6 * smoothstep(135.0, 168.0, h)
    prob *= np.where(castle_dist(px, py) < 120.0, 0.55 + 0.45 * smoothstep(44.0, 95.0, castle_dist(px, py)), 1.0)
    prob *= np.where(view_clear(px, py), 0.06, 1.0)
    take = rng.random(len(px)) < prob
    px, py, h, forest, f = px[take], py[take], h[take], forest[take], f[take]
    n = len(px)
    roll = rng.random(n)
    kind = np.where(roll < 0.44, 0, np.where(roll < 0.74, 1, 2))
    scale = np.where(kind == 0, rng.uniform(0.66, 0.96, n), rng.uniform(1.05, 1.58, n))
    scale = np.where(kind == 2, rng.uniform(1.22, 1.72, n), scale)
    scale = np.where(f < 0.55, scale * 0.92, scale)   # lone meadow trees a bit smaller
    yaw = rng.uniform(0.0, 360.0, n)
    trees = [[round(float(a), 2), round(float(b), 2), round(float(c), 2), round(float(s), 3), round(float(yw), 1), int(k)]
             for a, b, c, s, yw, k in zip(px, py, h, scale, yaw, kind)]
    # Featured giant trees (reference: large broadleaf tree beside the path / on the knoll)
    featured = [
        (87.0, -57.0, 1.06, 0), (79.0, -45.0, 0.94, 0), (75.0, -68.0, 0.86, 0),
        (137.0, -52.0, 1.00, 0), (151.0, -29.0, 0.90, 0), (126.0, -20.0, 0.82, 0),
        (116.0, 6.0, 0.92, 0), (131.0, 28.0, 0.88, 0), (108.0, 44.0, 0.82, 0), (150.0, 54.0, 0.78, 0),
        (190.0, 16.0, 0.90, 0), (42.0, -10.0, 0.72, 0), (-24.0, -150.0, 0.84, 0), (-16.0, -186.0, 0.76, 0),
        (196.0, -282.0, 0.80, 0), (118.0, -198.0, 0.70, 0), (-6.0, 184.0, 0.85, 0), (36.0, 172.0, 0.80, 0),
        (372.0, 140.0, 0.86, 0), (452.0, 132.0, 0.80, 0),
    ]
    for (fx, fy, fs, fk) in featured:
        trees.append([fx, fy, round(ground_z(fx, fy), 2), fs, round(float(rng.uniform(0, 360)), 1), fk])
    # Scattered lone trees and small copses across the open valley (fills the empty meadows)
    sx_, sy_ = jitter_grid(10.0, 4.0, 2.5, 0.46)
    sf = np.clip(forest_field(sx_, sy_), 0.0, 1.4)
    keep = (np.abs(sx_) < HALF - 20) & (np.abs(sy_) < HALF - 20)
    keep &= water_dist(sx_, sy_) > 4.0
    keep &= road_dist_arr(sx_, sy_, ROADS) > 3.6
    keep &= ~in_field(sx_, sy_, 1.8)
    keep &= castle_dist(sx_, sy_) > 46.0
    keep &= ~near_start(sx_, sy_, 6.5)
    for pad in PADS:
        keep &= ~(pad_rho(sx_, sy_, pad) < (1.12 if pad[0] == "burg" else 1.20))
    sx_, sy_, sf = sx_[keep], sy_[keep], sf[keep]
    sh = terrain(sx_, sy_)
    ssl = slope_at(sx_, sy_)
    sprob = 0.15 * (1.0 - smoothstep(0.60, 1.0, sf)) * (sh < 120.0) * (ssl < 0.55)
    sprob *= 0.45 + 0.55 * np.clip(0.5 + 0.5 * np.sin(sx_ / 57.0 + 0.6) * np.cos(sy_ / 49.0 + 1.1), 0.0, 1.0)
    sprob *= np.where(view_clear(sx_, sy_), 0.10, 1.0)
    stake = rng.random(len(sx_)) < sprob
    sx_, sy_, sh = sx_[stake], sy_[stake], sh[stake]
    for a, b, c in zip(sx_, sy_, sh):
        trees.append([round(float(a), 2), round(float(b), 2), round(float(c), 2), round(float(rng.uniform(0.72, 1.05)), 3),
                      round(float(rng.uniform(0.0, 360.0)), 1), int(rng.choice([0, 0, 1, 2]))])
    print("trees: %d (featured %d, lone %d)" % (len(trees), len(featured), len(sx_)))

    # ---------------- Bushes ----------------
    bx, by = jitter_grid(6.3, 2.0, 0.0, 0.38)
    bf = np.clip(forest_field(bx, by), 0.0, 1.4)
    bforest = smoothstep(0.40, 0.84, bf)
    keep = (np.abs(bx) < HALF - 12) & (np.abs(by) < HALF - 12)
    keep &= water_dist(bx, by) > 3.5
    keep &= road_dist_arr(bx, by, ROADS) > 2.4
    keep &= ~in_field(bx, by, 1.6)
    keep &= castle_dist(bx, by) > 40.0
    keep &= ~near_start(bx, by, 3.5)
    for pad in PADS:
        if pad[0] == "burg":
            continue
        keep &= ~(pad_rho(bx, by, pad) < 0.92)
    bx, by, bforest = bx[keep], by[keep], bforest[keep]
    hb = terrain(bx, by)
    bprob = np.clip(0.07 + 0.68 * bforest + 0.12 * np.clip(1.0 - water_dist(bx, by) / 28.0, 0.0, 1.0), 0.0, 0.82)
    bprob *= hb < 150.0
    bprob *= np.where(view_clear(bx, by), 0.45, 1.0)
    take = rng.random(len(bx)) < bprob
    bx, by, hb = bx[take], by[take], hb[take]
    nb = len(bx)
    bscale = rng.uniform(0.75, 1.55, nb)
    byaw = rng.uniform(0.0, 360.0, nb)
    bushes = [[round(float(a), 2), round(float(b), 2), round(float(c), 2), round(float(s), 3), round(float(yw), 1), 0]
              for a, b, c, s, yw in zip(bx, by, hb, bscale, byaw)]
    print("bushes: %d" % len(bushes))

    # ---------------- Grass ----------------
    # Rewritten 2026-12: near-complete meadow cover over the whole valley floor and the lower
    # slopes (1.9 m jitter grid, noise-driven acceptance) instead of a sparse base plus three
    # dense patches. Dense turf everywhere, thinner under dense forest canopy, none on rock faces,
    # in the alpine zone, in crop fields, on banks, roads, pads or water. build_world.py splits
    # the grass into 100 m map cells, so only the cells in view and within the cull distance draw.
    gx, gy = jitter_grid(1.9, 0.7, 1.3, 0.46)
    gf = smoothstep(0.44, 0.82, np.clip(forest_field(gx, gy), 0.0, 1.4))
    keep = (np.abs(gx) < HALF - 60) & (np.abs(gy) < HALF - 60)
    keep &= water_dist(gx, gy) > 1.6
    keep &= road_dist_arr(gx, gy, ROADS) > 1.7
    keep &= ~in_field(gx, gy, 0.6, kinds=[0, 1, 2])
    keep &= castle_dist(gx, gy) > 39.0
    keep &= ~near_start(gx, gy, 1.0)
    for pad in PADS:
        if pad[0] == "burg":
            continue
        keep &= ~(pad_rho(gx, gy, pad) < 0.72)
    gx, gy, gf = gx[keep], gy[keep], gf[keep]
    hg = terrain(gx, gy)
    gsl = slope_grid(gx, gy)
    gnoise = 0.5 + 0.5 * np.sin(gx / 47.0 + 0.4) * np.cos(gy / 53.0 + 1.1)
    gprob = (1.00 - 0.08 * gnoise) * (1.0 - 0.50 * gf)
    gprob *= np.clip(1.0 - (hg - 112.0) / 26.0, 0.0, 1.0)       # meadow up to the alpine zone
    gprob *= np.clip(1.0 - (gsl - 0.55) / 0.35, 0.0, 1.0)       # not on steep rock faces
    gprob += 0.10 * np.exp(-(((gx - 60.0) / 210.0) ** 2 + ((gy + 40.0) / 190.0) ** 2))
    take = rng.random(len(gx)) < np.clip(gprob, 0.0, 0.94)
    gx, gy, hg = gx[take], gy[take], hg[take]
    ng = len(gx)
    gkind = (rng.random(ng) < 0.62).astype(int)          # 0 = short dense turf, 1 = tall wild grass
    gscale = np.where(gkind == 0, rng.uniform(1.9, 3.2, ng), rng.uniform(0.72, 1.12, ng))
    gyaw = rng.uniform(0.0, 360.0, ng)
    grass = [[round(float(a), 2), round(float(b), 2), round(float(c), 2), round(float(s), 3), round(float(yw), 1), int(k)]
             for a, b, c, s, yw, k in zip(gx, gy, hg, gscale, gyaw, gkind)]
    print("grass: %d" % len(grass))

    # ---------------- Flowers (yellow, white, dandelions) ----------------
    fx, fy = jitter_grid(4.2, 2.6, 0.9, 0.42)   # 2026-12: denser flower cover (was 5.2 m)
    ff = smoothstep(0.44, 0.82, np.clip(forest_field(fx, fy), 0.0, 1.4))
    keep = (np.abs(fx) < HALF - 90) & (np.abs(fy) < HALF - 90)
    keep &= water_dist(fx, fy) > 3.0
    keep &= road_dist_arr(fx, fy, ROADS) > 2.0
    keep &= ~in_field(fx, fy, 0.5, kinds=[0, 1, 2])
    keep &= castle_dist(fx, fy) > 40.0
    keep &= ~near_start(fx, fy, 1.5)
    for pad in PADS:
        if pad[0] == "burg":
            continue
        keep &= ~(pad_rho(fx, fy, pad) < 0.78)
    fx, fy, ff = fx[keep], fy[keep], ff[keep]
    hf = terrain(fx, fy)
    herof = np.exp(-(((fx - 60.0) / 240.0) ** 2 + ((fy + 30.0) / 220.0) ** 2))
    blufff = np.exp(-(((fx + 10.0) / 110.0) ** 2 + ((fy + 165.0) / 95.0) ** 2))
    clump = 0.55 + 0.45 * np.sin(fx / 31.0 + 0.4) * np.sin(fy / 37.0 + 1.1)
    fprob = (0.30 + 0.46 * herof + 0.50 * blufff) * clump * (1.0 - 0.90 * ff)
    fprob *= np.clip(1.0 - (hf - 100.0) / 40.0, 0.0, 1.0)
    fprob *= np.where(in_field(fx, fy, 0.5, kinds=[3]), 1.2, 1.0)
    take = rng.random(len(fx)) < np.clip(fprob, 0.0, 0.9)
    fx, fy, hf = fx[take], fy[take], hf[take]
    nf = len(fx)
    fkind = rng.choice(np.array([0, 1, 2]), size=nf, p=[0.46, 0.26, 0.28])
    fscale = np.where(fkind == 0, rng.uniform(0.95, 1.5, nf), rng.uniform(1.7, 2.5, nf))
    fyaw = rng.uniform(0.0, 360.0, nf)
    flowers = [[round(float(a), 2), round(float(b), 2), round(float(c), 2), round(float(s), 3), round(float(yw), 1), int(k)]
               for a, b, c, s, yw, k in zip(fx, fy, hf, fscale, fyaw, fkind)]
    # Dense flower drifts in the hero area, at the lake bluff and around the village
    for (x0, x1, y0, y1) in [(-100.0, 290.0, -230.0, 310.0), (-135.0, 110.0, -290.0, -55.0), (70.0, 280.0, -420.0, -220.0)]:
        nx = int((x1 - x0) / 3.8)
        ny = int((y1 - y0) / 3.8)
        DX, DY = np.meshgrid(np.arange(nx), np.arange(ny))
        dxp = x0 + (DX + 0.5) * 3.8 + rng.uniform(-1.55, 1.55, size=DX.shape)
        dyp = y0 + (DY + 0.5) * 3.8 + rng.uniform(-1.55, 1.55, size=DX.shape)
        dxp, dyp = dxp.ravel(), dyp.ravel()
        df = smoothstep(0.44, 0.82, np.clip(forest_field(dxp, dyp), 0.0, 1.4))
        keep = (water_dist(dxp, dyp) > 2.4) & (road_dist_arr(dxp, dyp, ROADS) > 1.8)
        keep &= ~in_field(dxp, dyp, 0.4, kinds=[0, 1, 2])
        keep &= castle_dist(dxp, dyp) > 39.0
        keep &= ~near_start(dxp, dyp, 1.2)
        for pad in PADS:
            if pad[0] == "burg":
                continue
            keep &= ~(pad_rho(dxp, dyp, pad) < 0.72)
        dxp, dyp, df = dxp[keep], dyp[keep], df[keep]
        dh = terrain(dxp, dyp)
        clump = 0.55 + 0.45 * np.sin(dxp / 23.0 + 0.4) * np.sin(dyp / 29.0 + 1.1)
        dprob = 0.62 * clump * (1.0 - 0.85 * df) * np.clip(1.0 - (dh - 110.0) / 40.0, 0.0, 1.0)
        take = rng.random(len(dxp)) < np.clip(dprob, 0.0, 0.9)
        dxp, dyp, dh = dxp[take], dyp[take], dh[take]
        dn = len(dxp)
        dkind = rng.choice(np.array([0, 1, 2]), size=dn, p=[0.42, 0.30, 0.28])
        dscale = np.where(dkind == 0, rng.uniform(0.95, 1.55, dn), rng.uniform(1.7, 2.5, dn))
        dyaw = rng.uniform(0.0, 360.0, dn)
        for a, b, c, s, yw, k in zip(dxp, dyp, dh, dscale, dyaw, dkind):
            flowers.append([round(float(a), 2), round(float(b), 2), round(float(c), 2), round(float(s), 3), round(float(yw), 1), int(k)])
    print("flowers: %d" % len(flowers))

    # ---------------- Ferns (forest floor) ----------------
    ex, ey = jitter_grid(6.0, 3.1, 1.7, 0.42)   # 2026-12: denser fern cover (was 7.2 m)
    ef = smoothstep(0.44, 0.82, np.clip(forest_field(ex, ey), 0.0, 1.4))
    keep = (np.abs(ex) < HALF - 40) & (np.abs(ey) < HALF - 40)
    keep &= water_dist(ex, ey) > 4.0
    keep &= road_dist_arr(ex, ey, ROADS) > 2.2
    keep &= ~in_field(ex, ey, 2.0)
    keep &= castle_dist(ex, ey) > 48.0
    ex, ey, ef = ex[keep], ey[keep], ef[keep]
    he = terrain(ex, ey)
    eprob = 0.56 * ef * (1.0 - 0.45 * ef) + 0.03
    eprob *= he < 150.0
    take = rng.random(len(ex)) < eprob
    ex, ey, he = ex[take], ey[take], he[take]
    ne = len(ex)
    escale = rng.uniform(0.80, 1.35, ne)
    eyaw = rng.uniform(0.0, 360.0, ne)
    ferns = [[round(float(a), 2), round(float(b), 2), round(float(c), 2), round(float(s), 3), round(float(yw), 1), 0]
             for a, b, c, s, yw in zip(ex, ey, he, escale, eyaw)]
    print("ferns: %d" % len(ferns))

    # ---------------- Crops (rows inside the fields) ----------------
    crops = []

    def field_points(fld, step, jit, prob):
        _, fcx, fcy, fw, fd, fyaw, fkind = fld
        a = math.radians(fyaw)
        ca, sa = math.cos(a), math.sin(a)
        nx = int((fw - 2.5) / step)
        ny = int((fd - 2.5) / step)
        iu, iv = np.meshgrid(np.arange(nx), np.arange(ny))
        u = -fw * 0.5 + 1.25 + (iu + 0.5) * step + rng.uniform(-jit, jit, size=iu.shape)
        v = -fd * 0.5 + 1.25 + (iv + 0.5) * step + rng.uniform(-jit, jit, size=iu.shape)
        x = fcx + u * ca - v * sa
        y = fcy + u * sa + v * ca
        x, y = x.ravel(), y.ravel()
        ok = rng.random(len(x)) < prob
        ok &= road_dist_arr(x, y, ROADS) > 2.6
        ok &= water_dist(x, y) > 3.0
        ok &= ~near_start(x, y, 2.0)
        return x[ok], y[ok]

    for fld in FIELDS:
        kind = fld[6]
        if kind == 3:
            continue
        if kind == 0:
            x, y = field_points(fld, 2.0, 0.65, 0.93)
            hh = terrain(x, y)
            for a, b, c in zip(x, y, hh):
                crops.append([round(float(a), 2), round(float(b), 2), round(float(c), 2), round(float(rng.uniform(0.68, 0.98)), 3),
                              round(float(rng.uniform(0.0, 360.0)), 1), 0])
        elif kind == 1:
            x, y = field_points(fld, 2.3, 0.7, 0.90)
            hh = terrain(x, y)
            for a, b, c in zip(x, y, hh):
                crops.append([round(float(a), 2), round(float(b), 2), round(float(c), 2), round(float(rng.uniform(2.2, 3.1)), 3),
                              round(float(rng.uniform(0.0, 360.0)), 1), 1])
        else:
            x, y = field_points(fld, 6.2, 2.0, 0.34)
            hh = terrain(x, y)
            for a, b, c in zip(x, y, hh):
                crops.append([round(float(a), 2), round(float(b), 2), round(float(c), 2), round(float(rng.uniform(0.75, 1.15)), 3),
                              round(float(rng.uniform(0.0, 360.0)), 1), 2])
    print("crops: %d" % len(crops))

    # ---------------- Cliffs (lake shore + castle crag, coarse grid on border mountains) ----------------
    cliffs = []
    for (spacing, ox, oy, border_pass) in ((13.0, 4.0, 2.0, False), (30.0, 9.0, 5.0, True)):
        cx_, cy_ = jitter_grid(spacing, ox, oy, 0.42)
        q = lake_q(cx_, cy_)
        cd = castle_dist(cx_, cy_)
        e = np.maximum(np.abs(cx_), np.abs(cy_))
        hc = terrain(cx_, cy_)
        slc = slope_at(cx_, cy_)
        zone_lake = (q > 0.84) & (q < 1.12)
        zone_crag = (cd > 33.0) & (cd < 106.0)
        zone_border = (e > 800.0) & (e < 945.0) & (hc > 80.0)
        keep = (zone_border if border_pass else (zone_lake | zone_crag))
        keep &= slc > (0.36 if border_pass else 0.24)
        keep &= road_dist_arr(cx_, cy_, ROADS) > 7.0
        keep &= ~in_field(cx_, cy, 4.0)
        keep &= ~near_start(cx_, cy, 8.0)
        for pad in PADS:
            if pad[0] == "burg":
                continue
            keep &= ~(pad_rho(cx_, cy, pad) < 1.12)
        cx_, cy_, hc, slc, zone_lake, zone_crag, zone_border = [arr[keep] for arr in
            (cx_, cy_, hc, slc, zone_lake, zone_crag, zone_border)]
        if border_pass:
            cprob = 0.34 * np.clip(0.5 + slc, 0.5, 1.0)
        else:
            cprob = np.where(zone_lake, 0.60, 0.85) * np.clip(0.5 + slc, 0.5, 1.2)
        take = rng.random(len(cx_)) < cprob
        cx_, cy_, hc, slc, zone_lake, zone_crag = [arr[take] for arr in (cx_, cy_, hc, slc, zone_lake, zone_crag)]
        nc = len(cx_)
        if border_pass:
            cscale = rng.uniform(1.9, 3.4, nc)
        else:
            cscale = np.where(zone_crag, rng.uniform(1.5, 3.0, nc), rng.uniform(1.7, 3.4, nc))
        cyaw = rng.uniform(0.0, 360.0, nc)
        ckind = rng.integers(0, 6, nc)
        # leaning slabs: pitch/roll tilt every rock face so cliffs never rise plumb straight
        ctilt = np.where(zone_lake, 0.55, 1.0)
        cpitch = rng.uniform(-10.0, 10.0, nc) * ctilt
        croll = rng.uniform(-17.0, 17.0, nc) * ctilt
        for a, b, c, s, yw, k, pp, rr in zip(cx_, cy_, hc, cscale, cyaw, ckind, cpitch, croll):
            cliffs.append([round(float(a), 2), round(float(b), 2), round(float(c), 2), round(float(s), 3), round(float(yw), 1), int(k),
                           round(float(pp), 1), round(float(rr), 1)])
    # ---------------- Rocks / boulders ----------------
    rx_, ry_ = jitter_grid(10.5, 5.0, 4.0, 0.42)
    q = lake_q(rx_, ry_)
    cd = castle_dist(rx_, ry_)
    e = np.maximum(np.abs(rx_), np.abs(ry_))
    hr = terrain(rx_, ry_)
    wd = water_dist(rx_, ry_)
    rf = smoothstep(0.50, 0.86, np.clip(forest_field(rx_, ry_), 0.0, 1.4))
    keep = (np.abs(rx_) < HALF - 16) & (np.abs(ry_) < HALF - 16)
    keep &= wd > 1.2
    keep &= road_dist_arr(rx_, ry_, ROADS) > 3.2
    keep &= ~in_field(rx_, ry, 0.5)
    keep &= ~near_start(rx_, ry, 4.0)
    keep &= (cd > 32.0)
    for pad in PADS:
        if pad[0] == "burg":
            continue
        keep &= ~(pad_rho(rx_, ry, pad) < 1.05)
    rx_, ry_, q, cd, e, hr, wd, rf = [arr[keep] for arr in (rx_, ry_, q, cd, e, hr, wd, rf)]
    rr_ = np.random.default_rng(777).random(len(rx_))
    prob = 0.05 + 0.10 * rf
    prob = np.where(wd < 14.0, 0.42, prob)                         # lake/river banks
    prob = np.where((cd < 105.0), 0.40, prob)                     # castle crag
    prob = np.where((q > 0.84) & (q < 1.16), 0.45, prob)          # lake shore
    prob = np.where((e > 760.0) & (hr > 45.0), 0.46, prob)        # mountain slopes and foothills
    take = rr_ < np.clip(prob, 0.0, 0.8)
    rx_, ry_, hr, wd, cd, e = [arr[take] for arr in (rx_, ry_, hr, wd, cd, e)]
    nr = len(rx_)
    rkind = np.where(np.random.default_rng(778).random(nr) < 0.58, 0, 1)
    rscale = np.where(rkind == 0, np.random.default_rng(779).uniform(0.85, 2.3, nr), np.random.default_rng(780).uniform(0.8, 1.7, nr))
    big = np.random.default_rng(781).random(nr) < 0.06
    rscale = np.where(big, rscale * 1.7, rscale)
    ryaw = np.random.default_rng(782).uniform(0.0, 360.0, nr)
    rocks = []
    for a, b, c, s, yw, k in zip(rx_, ry_, hr, rscale, ryaw, rkind):
        rocks.append([round(float(a), 2), round(float(b), 2), round(float(c), 2), round(float(s), 3), round(float(yw), 1), int(k)])
    # Safety net independent of the numpy masks: blocking rocks and cliffs never sit on a player start.
    def clear_of_starts(items, base_dist, per_scale):
        kept = []
        for it in items:
            need = base_dist + per_scale * it[3]
            if all(math.hypot(it[0] - s[1], it[1] - s[2]) >= need for s in PLAYER_STARTS):
                kept.append(it)
        return kept

    # ---------------- Mountain rocks (added 2026-12) ----------------
    # The rim used to be almost bare: only sparse base rocks reached the slopes. Two extra passes
    # fill the mountain ring with scree fields, slope boulders and big summit blocks.
    mrng = np.random.default_rng(4121)
    extra = []
    for (spacing, ox, oy, jit, prob_lo, prob_hi, smin, smax, slope_min, hmin) in (
            (4.8, 1.5, 2.5, 0.44, 0.26, 0.58, 0.85, 2.6, 0.16, 30.0),      # scree fields and slope rocks
            (11.0, 4.0, 7.0, 0.45, 0.24, 0.54, 1.4, 3.8, 0.28, 78.0)):     # big blocks on the summits
        mx_, my_ = jitter_grid(spacing, ox, oy, jit)
        e_ = np.maximum(np.abs(mx_), np.abs(my_))
        mkeep = (np.abs(mx_) < HALF - 10) & (np.abs(my_) < HALF - 10) & (e_ > 610.0)
        mkeep &= water_dist(mx_, my_) > 1.5
        mkeep &= road_dist_arr(mx_, my_, ROADS) > 3.4
        mkeep &= ~in_field(mx_, my_, 1.0)
        mkeep &= castle_dist(mx_, my_) > 46.0
        mkeep &= ~near_start(mx_, my_, 4.0)
        for pad in PADS:
            if pad[0] == "burg":
                continue
            mkeep &= ~(pad_rho(mx_, my_, pad) < 1.10)
        mx_, my_ = mx_[mkeep], my_[mkeep]
        mh_ = terrain(mx_, my_)
        msl_ = slope_grid(mx_, my_)
        keep2 = (mh_ > hmin) & (msl_ > slope_min)
        mx_, my_, mh_, msl_ = mx_[keep2], my_[keep2], mh_[keep2], msl_[keep2]
        mprob = prob_lo + (prob_hi - prob_lo) * np.clip((mh_ - hmin) / 90.0, 0.0, 1.0)
        mprob *= 0.55 + 0.45 * np.clip(msl_ / 0.8, 0.0, 1.0)
        mprob *= 0.60 + 0.40 * (0.5 + 0.5 * np.sin(mx_ / 37.0 + 0.8) * np.cos(my_ / 43.0 + 0.3))   # rock bands / scree fans
        keep3 = mrng.random(len(mx_)) < np.clip(mprob, 0.0, 0.85)
        mx_, my_, mh_ = mx_[keep3], my_[keep3], mh_[keep3]
        nn = len(mx_)
        if nn == 0:
            continue
        mkind = np.where(mrng.random(nn) < 0.55, 0, 1)
        mscale = np.where(mkind == 0, mrng.uniform(smin, smax, nn), mrng.uniform(smin * 0.9, smax * 0.8, nn))
        mbig = mrng.random(nn) < 0.10
        mscale = np.where(mbig, mscale * 1.55, mscale)
        myaw = mrng.uniform(0.0, 360.0, nn)
        for a, b, c, s, yw, k in zip(mx_, my_, mh_, mscale, myaw, mkind):
            extra.append([round(float(a), 2), round(float(b), 2), round(float(c), 2), round(float(s), 3), round(float(yw), 1), int(k)])
    print("mountain rocks: %d" % len(extra))
    rocks.extend(extra)

    n_rocks = len(rocks)
    rocks = clear_of_starts(rocks, 4.0, 2.2)
    n_cliffs = len(cliffs)
    cliffs = clear_of_starts(cliffs, 6.0, 2.5)
    print("rocks: %d (removed %d near player starts)" % (len(rocks), n_rocks - len(rocks)))
    print("cliffs: %d (removed %d near player starts)" % (len(cliffs), n_cliffs - len(cliffs)))

    return trees, bushes, rocks, grass, crops, flowers, ferns, cliffs


trees, bushes, rocks, grass, crops, flowers, ferns, cliffs = build_vegetation()
print("Vegetation candidates: trees=%d bushes=%d rocks=%d grass=%d crops=%d flowers=%d ferns=%d cliffs=%d" % (
    len(trees), len(bushes), len(rocks), len(grass), len(crops), len(flowers), len(ferns), len(cliffs)))

# ---------------------------------------------------------------------------------------------
# JSON
# ---------------------------------------------------------------------------------------------
starts_json = []
for (n, x, y, lx, ly) in PLAYER_STARTS:
    yaw = math.degrees(math.atan2(ly - y, lx - x))
    starts_json.append({"name": n, "x": x, "y": y, "z": ground_z(x, y), "yaw": yaw})

world = {
    "half_m": HALF,
    "size_m": SIZE,
    "verts": VERTS,
    "quad_m": QUAD_M,
    "water_z_m": WATER_Z,
    "river_half_width_m": RIVER_HALF,
    "landscape_origin_cm": [-HALF * 100.0, -HALF * 100.0, 0.0],
    "landscape_scale": [QUAD_M * 100.0, QUAD_M * 100.0, 100.0],
    "river": river_north_line,
    "river_north": river_north_line,
    "river_south": river_south_line,
    # Unified list of ALL rivers for the map builder and the game: the old two plus the extra streams.
    "rivers": [{"name": "north", "half_width_m": RIVER_HALF, "pts": river_north_line},
               {"name": "south", "half_width_m": RIVER_HALF, "pts": river_south_line}]
              + [{"name": rv["name"], "half_width_m": rv["half_width_m"], "pts": rv["pts"]} for rv in NEW_RIVERS],
    "snow_z_m": SNOW_Z,
    "play_half_m": PLAY_HALF,
    "lake": {"cx": LAKE[0], "cy": LAKE[1], "rx": LAKE[2], "ry": LAKE[3], "yaw": LAKE[4], "z": WATER_Z},
    "bridge": {"cx": round(float(BRIDGE_C[0]), 2), "cy": round(float(BRIDGE_C[1]), 2), "yaw": round(BRIDGE_YAW, 2),
               "half_len": BRIDGE_HALF_LEN, "base_z": BRIDGE_BASE_Z, "deck_z": BRIDGE_DECK_Z},
    "castle": {"x": CASTLE[0], "y": CASTLE[1], "yaw": CASTLE[2], "z": POIS["burg"]["z"], "gate_x": round(GATE[0], 2), "gate_y": round(GATE[1], 2)},
    "pois": POIS,
    "roads": ROADS,
    "player_starts": starts_json,
    "npcs": [{"x": x, "y": y, "z": ground_z(x, y), "radius": r, "speed": s, "scale": sc, "female": f, "name": nm}
             for (x, y, r, s, sc, f, nm) in NPC_SPOTS],
    "fields": [{"name": n, "cx": cx, "cy": cy, "w": w, "d": d, "yaw": yaw, "kind": kind, "z": ground_z(cx, cy)}
               for (n, cx, cy, w, d, yaw, kind) in FIELDS],
    "trees": trees,
    "bushes": bushes,
    "rocks": rocks,
    "grass": grass,
    "crops": crops,
    "flowers": flowers,
    "ferns": ferns,
    "cliffs": cliffs,
}
with open(os.path.join(OUT_DIR, "world.json"), "w", encoding="utf-8") as f:
    json.dump(world, f)
print("Wrote", os.path.join(OUT_DIR, "world.json"))

# ---------------------------------------------------------------------------------------------
# Preview image (top-down): hypsometric colours, lake/rivers, roads, fields, forest, POIs
# ---------------------------------------------------------------------------------------------
PV = 1000
pvx = -HALF + (np.arange(PV) + 0.5) * (SIZE / PV)
PX, PY = np.meshgrid(pvx, pvx)
PH = terrain(PX, PY)
PQ = lake_q(PX, PY)
PF = smoothstep(0.50, 0.86, forest_field(PX, PY))

img = np.zeros((PV, PV, 3), dtype=np.float32)
t = np.clip((PH + 2.0) / 420.0, 0.0, 1.0)
c_low = np.array([0.40, 0.56, 0.25])
c_mid = np.array([0.52, 0.58, 0.30])
c_high = np.array([0.56, 0.52, 0.45])
c_top = np.array([0.93, 0.95, 0.98])
img[:] = c_low
m1 = np.clip(t / 0.10, 0, 1)[..., None]
img = img * (1 - m1) + c_mid * m1
m2 = np.clip((t - 0.12) / 0.25, 0, 1)[..., None]
img = img * (1 - m2) + c_high * m2
m3 = np.clip((t - 0.40) / 0.14, 0, 1)[..., None]
img = img * (1 - m3) + c_top * m3
# forest tint
img = img * (1 - 0.45 * PF[..., None]) + np.array([0.13, 0.30, 0.12]) * 0.45 * PF[..., None]
# shading
sgx = np.gradient(PH, axis=1) / (SIZE / PV)
sgy = np.gradient(PH, axis=0) / (SIZE / PV)
shade = np.clip(0.85 - 0.20 * (sgx * 2.2 + sgy * 1.8), 0.42, 1.12)[..., None]
img = np.clip(img * shade, 0, 1)
# water
pdn = np.abs(PX - river_north_x(PY)) + np.where((PY > -335) & (PY < 800), 0.0, 1e6)
pds = np.abs(PX - river_south_x(PY)) + np.where((PY < -360) & (PY > -930), 0.0, 1e6)
pdn_new = new_river_dist(PX, PY)
water = ((PQ < 0.875) & (PH < WATER_Z)) | (((pdn < RIVER_HALF) | (pds < RIVER_HALF + 1.0) | (pdn_new < RIVER_HALF)) & (PH < WATER_Z))
img[water] = np.array([0.16, 0.38, 0.58])
# fields
for fld in FIELDS:
    val = FIELD_MASK_VALUE[fld[6]]
    if val > 0:
        _, fcx, fcy, fw, fd, fyaw, fkind = fld
        a = math.radians(fyaw)
        dx, dy = PX - fcx, PY - fcy
        fu = dx * math.cos(a) + dy * math.sin(a)
        fv = -dx * math.sin(a) + dy * math.cos(a)
        sel = (np.abs(fu) < fw * 0.5) & (np.abs(fv) < fd * 0.5)
        fcol = {0: (0.84, 0.70, 0.30), 1: (0.32, 0.56, 0.20), 2: (0.50, 0.38, 0.24)}[fkind]
        img[sel] = img[sel] * 0.25 + np.array(fcol) * 0.75
# roads
pd_r = road_dist_arr(PX, PY, ROADS)
img[pd_r < 3.6] = np.array([0.68, 0.54, 0.36])

img8 = (np.clip(img, 0, 1) * 255).astype(np.uint8)
im = Image.fromarray(img8, "RGB").transpose(Image.FLIP_TOP_BOTTOM)
draw = ImageDraw.Draw(im)


def to_px(x, y):
    return (int((x + HALF) / SIZE * PV), int((HALF - y) / SIZE * PV))


for (nx, ny, *_rest) in NPC_SPOTS:
    u, v = to_px(nx, ny)
    draw.rectangle((u - 2, v - 2, u + 2, v + 2), fill=(255, 90, 60))
for p in POIS.values():
    u, v = to_px(p["x"], p["y"])
    draw.ellipse((u - 5, v - 5, u + 5, v + 5), outline=(255, 230, 60), width=2)
for ps in starts_json:
    u, v = to_px(ps["x"], ps["y"])
    draw.ellipse((u - 3, v - 3, u + 3, v + 3), fill=(60, 190, 255))
for name in ("burg", "dorf", "burgdorf", "muehle", "seedorf", "fischerdorf", "bruecke", "seeblick"):
    p = POIS[name]
    u, v = to_px(p["x"], p["y"])
    draw.text((u + 7, v - 6), name, fill=(255, 255, 255))
im.save(os.path.join(ROOT, "Saved", "world_preview.png"))
print("Wrote Saved/world_preview.png")
