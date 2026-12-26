# Builds the open world map "Das Tal der Krone" (/Game/Maps/KronenfallTal).
# Run headless from the project root:
#   UnrealEditor-Cmd.exe Kronenfall.uproject -run=pythonscript -script=Tools/build_world.py -unattended -nullrhi -nosplash -abslog=Saved/build_world_map.log
# Inputs: Tools/world_data/heightmap.r16, ground_mask.png, world.json and (optional) placements.json.
# The map and the generated materials/textures are rebuilt from scratch on every run.

import json
import math
import os
import time
import unreal

ROOT = unreal.Paths.project_dir()
DATA_DIR = os.path.join(ROOT, "Tools", "world_data")
MAP_PATH = "/Game/Maps/KronenfallTal"
MAT_DIR = "/Game/Kronenfall/Materials"
TEX_DIR = "/Game/Kronenfall/Textures"

world = json.load(open(os.path.join(DATA_DIR, "world.json"), encoding="utf-8"))
placements_path = os.path.join(DATA_DIR, "placements.json")
placements = json.load(open(placements_path, encoding="utf-8")) if os.path.exists(placements_path) else {}

les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
uas = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
mel = unreal.MaterialEditingLibrary
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary

report = []
T0 = time.time()


def log(msg):
    line = "[KF %6.1fs] %s" % (time.time() - T0, msg)
    report.append(line)
    unreal.log(line)


def m(v):
    return float(v) * 100.0


def rot(pitch=0.0, yaw=0.0, roll=0.0):
    return unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw)


# ------------------------------------------------------------------------------------------------
# Material helpers
# ------------------------------------------------------------------------------------------------
def make_material(name):
    path = MAT_DIR + "/" + name
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    return asset_tools.create_asset(name, MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())


def me(mat, cls_name, x, y):
    return mel.create_material_expression(mat, getattr(unreal, "MaterialExpression" + cls_name), x, y)


def connect(mat, a, a_out, b, b_in):
    if not mel.connect_material_expressions(a, a_out, b, b_in):
        log("WARN connect failed %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def out(mat, a, a_out, prop):
    if not mel.connect_material_property(a, a_out, prop):
        log("WARN property connect failed %s.%s -> %s" % (a.get_name(), a_out, prop))


def const(mat, value, x, y):
    c = me(mat, "Constant", x, y)
    c.set_editor_property("r", float(value))
    return c


def const2(mat, r, g, x, y):
    c = me(mat, "Constant2Vector", x, y)
    c.set_editor_property("r", float(r))
    c.set_editor_property("g", float(g))
    return c


def const3(mat, r, g, b, x, y):
    c = me(mat, "Constant3Vector", x, y)
    c.set_editor_property("constant", unreal.LinearColor(float(r), float(g), float(b), 1.0))
    return c


def node2(mat, cls_name, a, a_out, b, b_out, x, y):
    n = me(mat, cls_name, x, y)
    connect(mat, a, a_out, n, "A")
    connect(mat, b, b_out, n, "B")
    return n


def lerp(mat, a, a_out, b, b_out, alpha, alpha_out, x, y):
    n = me(mat, "LinearInterpolate", x, y)
    connect(mat, a, a_out, n, "A")
    connect(mat, b, b_out, n, "B")
    connect(mat, alpha, alpha_out, n, "Alpha")
    return n


def unary(mat, cls_name, a, a_out, x, y):
    n = me(mat, cls_name, x, y)
    connect(mat, a, a_out, n, "")
    return n


def tsample(mat, texture_path, uv_node, x, y, sampler="color"):
    t = me(mat, "TextureSample", x, y)
    tex = unreal.load_asset(texture_path)
    if tex is None:
        log("ERROR missing texture " + texture_path)
    t.set_editor_property("texture", tex)
    st = {"color": unreal.MaterialSamplerType.SAMPLERTYPE_COLOR,
          "normal": unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL,
          "linear": unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR}[sampler]
    t.set_editor_property("sampler_type", st)
    if uv_node is not None:
        connect(mat, uv_node, "", t, "UVs")
    return t


def import_ground_mask():
    src = os.path.join(DATA_DIR, "ground_mask.png")
    path = TEX_DIR + "/T_KFGroundMask"
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    task = unreal.AssetImportTask()
    task.filename = src
    task.destination_path = TEX_DIR
    task.destination_name = "T_KFGroundMask"
    task.automated = True
    task.replace_existing = True
    task.save = True
    task.factory = unreal.TextureFactory()
    asset_tools.import_asset_tasks([task])
    tex = unreal.load_asset(path)
    if tex:
        tex.set_editor_property("srgb", False)
        eal.save_loaded_asset(tex)
    return tex


def build_terrain_material():
    """World-space terrain layers from ground_mask.png: R dirt, G forest floor, B gravel,
    A field type (0.30 green crop / 0.62 wheat / 0.95 plowed) + slope rock + snow + procedural noise."""
    mat = make_material("M_KFTerrain")
    tx = "/Game/Materials/Landscape/Textures/"
    P = unreal.MaterialProperty

    wp = me(mat, "WorldPosition", -3200, 0)
    wp2 = me(mat, "ComponentMask", -3000, 0)
    wp2.set_editor_property("r", True)
    wp2.set_editor_property("g", True)
    wp2.set_editor_property("b", False)
    wp2.set_editor_property("a", False)
    connect(mat, wp, "", wp2, "")
    wpm = node2(mat, "Multiply", wp2, "", const(mat, 0.01, -3000, 140), "", -2800, 40)

    def layer_uv(scale_cm, y):
        return node2(mat, "Multiply", wp2, "", const(mat, 1.0 / scale_cm, -2800, y + 70), "", -2600, y)

    uv_grass = layer_uv(430.0, -420)
    uv_forest = layer_uv(470.0, -220)
    uv_path = layer_uv(350.0, -20)
    uv_stone = layer_uv(520.0, 180)
    uv_noise = layer_uv(7000.0, 380)
    # Mask PNG row 0 is world y = -half. Unreal samples the imported PNG with V=0 at the bottom row,
    # so V must be 0.5 - y / size for world positions to line up with the mask (checked in game).
    inv_s = 1.0 / float(world["size_m"])
    uv_mask = node2(mat, "Add",
                    node2(mat, "Multiply", wpm, "", const2(mat, inv_s, -inv_s, -2800, 540), "", -2620, 540), "",
                    const2(mat, 0.5, 0.5, -2800, 620), "", -2440, 560)

    s_mask = tsample(mat, TEX_DIR + "/T_KFGroundMask", uv_mask, -2200, 560, "linear")
    s_noise = tsample(mat, "/Game/Abandoned_Cathedral/Terrain/texture/T_RGB", uv_noise, -2200, 800, "color")
    g_c = tsample(mat, tx + "GrassyLayer/T_GrassyLayer_A", uv_grass, -2200, -420, "color")
    g_n = tsample(mat, tx + "GrassyLayer/T_GrassyLayer_N", uv_grass, -2200, -250, "normal")
    f_c = tsample(mat, tx + "DrySoil/T_DrySoil_A", uv_forest, -2200, -80, "color")
    f_n = tsample(mat, tx + "DrySoil/T_DrySoil_N", uv_forest, -2200, 90, "normal")
    p_c = tsample(mat, tx + "Path/T_Path_A", uv_path, -2200, 260, "color")
    p_n = tsample(mat, tx + "Path/T_Path_N", uv_path, -2200, 430, "normal")
    s_c = tsample(mat, tx + "StoneyGround/T_StoneyGround_A", uv_stone, -2200, 640, "color")
    s_n = tsample(mat, tx + "StoneyGround/T_StoneyGround_N", uv_stone, -2200, 810, "normal")

    # lush green meadow grass (tinted GrassLayer) and darker forest floor
    # GrassLayer is a dark olive texture; this tint lifts it to a bright sunny meadow green.
    g_tint_col = node2(mat, "Multiply", g_c, "RGB", const3(mat, 2.6, 4.0, 7.2, -1900, -500), "", -1700, -460)
    # large sun-bleached, warmer meadow patches break up the uniform green
    g_warm_col = node2(mat, "Multiply", g_c, "RGB", const3(mat, 3.05, 3.85, 3.0, -1900, -420), "", -1700, -380)
    g_patch = unary(mat, "Saturate", node2(mat, "Multiply", s_noise, "B", const(mat, 1.25, -1900, -340), "", -1740, -360), "", -1600, -380)
    g_tint_col = lerp(mat, g_tint_col, "", g_warm_col, "", g_patch, "", -1500, -430)
    f_tint_col = node2(mat, "Multiply", f_c, "RGB", const3(mat, 0.45, 0.62, 0.40, -1900, -560), "", -1700, -540)
    fa = unary(mat, "Saturate", node2(mat, "Multiply", s_mask, "G", const(mat, 0.9, -1900, 620), "", -1760, 600), "", -1600, 600)
    col = lerp(mat, g_tint_col, "", f_tint_col, "", fa, "", -1400, -300)
    nrm = lerp(mat, g_n, "RGB", f_n, "RGB", fa, "", -1400, -120)

    # field layers selected by mask A: 0.30 green crop, 0.62 golden wheat, 0.95 plowed soil
    t1 = unary(mat, "Saturate", node2(mat, "Multiply", node2(mat, "Subtract", s_mask, "A", const(mat, 0.44, -2000, 700), "", -1860, 700),
                                      "", const(mat, 8.0, -2000, 760), "", -1740, 720), "", -1600, 720)
    t2 = unary(mat, "Saturate", node2(mat, "Multiply", node2(mat, "Subtract", s_mask, "A", const(mat, 0.80, -2000, 800), "", -1860, 800),
                                      "", const(mat, 8.0, -2000, 860), "", -1740, 820), "", -1600, 820)
    green_col = node2(mat, "Multiply", f_c, "RGB", const3(mat, 0.44, 1.00, 0.34, -2000, 900), "", -1800, 900)
    # golden wheat stubble uses the grass texture tinted warm instead of the grey soil texture
    gold_col = node2(mat, "Multiply", g_c, "RGB", const3(mat, 3.30, 3.30, 1.05, -2000, 980), "", -1800, 980)
    plow_col = node2(mat, "Multiply", f_c, "RGB", const3(mat, 0.46, 0.35, 0.26, -2000, 1060), "", -1800, 1060)
    field_col = lerp(mat, green_col, "", gold_col, "", t1, "", -1600, 920)
    field_col = lerp(mat, field_col, "", plow_col, "", t2, "", -1460, 980)
    field_nrm = lerp(mat, f_n, "RGB", g_n, "RGB", t1, "", -1600, 1120)
    field_any = unary(mat, "Saturate", node2(mat, "Multiply", s_mask, "A", const(mat, 4.0, -1820, 1140), "", -1680, 1140), "", -1540, 1140)
    col = lerp(mat, col, "", field_col, "", field_any, "", -1240, -330)
    nrm = lerp(mat, nrm, "", field_nrm, "", field_any, "", -1240, -150)

    # dirt: alpha = R
    col = lerp(mat, col, "", p_c, "RGB", s_mask, "R", -1080, -300)
    nrm = lerp(mat, nrm, "", p_n, "RGB", s_mask, "R", -1080, -120)
    # gravel banks: alpha = B
    col = lerp(mat, col, "", s_c, "RGB", s_mask, "B", -880, -300)
    nrm = lerp(mat, nrm, "", s_n, "RGB", s_mask, "B", -880, -120)

    # steep slopes -> rock (crag, lake cliffs, mountain flanks)
    vn = me(mat, "VertexNormalWS", -2100, 1300)
    nz = me(mat, "ComponentMask", -1900, 1300)
    nz.set_editor_property("r", False)
    nz.set_editor_property("g", False)
    nz.set_editor_property("b", True)
    nz.set_editor_property("a", False)
    connect(mat, vn, "", nz, "")
    slope = unary(mat, "Saturate", node2(mat, "Multiply", node2(mat, "Subtract", const(mat, 0.955, -1700, 1360), "", nz, "", -1540, 1340),
                                         "", const(mat, 7.0, -1700, 1420), "", -1400, 1360), "", -1240, 1360)
    rock_c = node2(mat, "Multiply", s_c, "RGB", const3(mat, 0.60, 0.565, 0.52, -1200, 300), "", -1020, 280)
    col = lerp(mat, col, "", rock_c, "", slope, "", -700, -300)
    nrm = lerp(mat, nrm, "", s_n, "RGB", slope, "", -700, -120)

    # snow on high summits above world["snow_z_m"] (152 m; less on steep rock faces)
    wpz = me(mat, "ComponentMask", -2900, 150)
    wpz.set_editor_property("r", False)
    wpz.set_editor_property("g", False)
    wpz.set_editor_property("b", True)
    wpz.set_editor_property("a", False)
    connect(mat, wp, "", wpz, "")
    wzm = node2(mat, "Multiply", wpz, "", const(mat, 0.01, -2700, 170), "", -2550, 150)
    snow_h = unary(mat, "Saturate", node2(mat, "Multiply", node2(mat, "Subtract", wzm, "", const(mat, float(world.get("snow_z_m", 152.0)), -2550, 240), "", -2400, 220),
                                         "", const(mat, 0.015, -2550, 300), "", -2250, 240), "", -2100, 240)
    nzs = unary(mat, "Saturate", node2(mat, "Add", node2(mat, "Multiply", node2(mat, "Subtract", nz, "", const(mat, 0.48, -1750, 1420), "", -1600, 1410),
                                                     "", const(mat, 2.4, -1750, 1470), "", -1460, 1430), "", const(mat, 0.25, -1600, 1520), "", -1460, 1490), "", -1300, 1480)
    snow = unary(mat, "Saturate", node2(mat, "Multiply", snow_h, "", nzs, "", -1950, 320), "", -1800, 320)
    col = lerp(mat, col, "", const3(mat, 0.80, 0.85, 0.92, -1100, -40), "", snow, "", -520, -330)

    # gentle brightness variation
    var = lerp(mat, const(mat, 0.80, -1500, 1200), "", const(mat, 1.16, -1500, 1260), "", s_noise, "R", -1300, 1220)
    col = node2(mat, "Multiply", col, "", var, "", -400, -300)

    # procedural noise: breaks up the tiling and drives the PBR ambient occlusion and roughness
    pnoise = me(mat, "Noise", -1900, 1600)
    for pname, pval in [("scale", 0.00035), ("output_min", 0.0), ("output_max", 1.0), ("levels", 3)]:
        try:
            pnoise.set_editor_property(pname, pval)
        except Exception as e:
            log("noise %s note: %s" % (pname, e))
    connect(mat, wp, "", pnoise, "")
    pn_var = lerp(mat, const(mat, 0.86, -1500, 1600), "", const(mat, 1.12, -1500, 1660), "", pnoise, "", -1300, 1620)
    col = node2(mat, "Multiply", col, "", pn_var, "", -260, -300)
    ao = lerp(mat, const(mat, 0.70, -1500, 1720), "", const(mat, 1.0, -1500, 1780), "", pnoise, "", -1300, 1740)
    rough = lerp(mat, const(mat, 0.80, -1500, 1840), "", const(mat, 0.96, -1500, 1900), "", s_noise, "G", -1300, 1860)

    out(mat, col, "", P.MP_BASE_COLOR)
    out(mat, nrm, "", P.MP_NORMAL)
    out(mat, rough, "", P.MP_ROUGHNESS)
    out(mat, const(mat, 0.35, -260, 200), "", P.MP_SPECULAR)
    out(mat, const(mat, 0.0, -160, 200), "", P.MP_METALLIC)
    out(mat, ao, "", P.MP_AMBIENT_OCCLUSION)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    log("terrain material built")
    return mat


def build_water_material():
    mat = make_material("M_KFWater")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("two_sided", True)
    P = unreal.MaterialProperty
    fres = me(mat, "Fresnel", -1000, 0)
    try:
        fres.set_editor_property("exponent", 3.2)
        fres.set_editor_property("base_reflect_fraction", 0.03)
    except Exception as e:
        log("fresnel note: %s" % e)
    col = lerp(mat, const3(mat, 0.030, 0.095, 0.105, -1000, 200), "", const3(mat, 0.17, 0.28, 0.34, -1000, 300), "", fres, "", -750, 220)
    opac = lerp(mat, const(mat, 0.60, -1000, 420), "", const(mat, 0.94, -1000, 480), "", fres, "", -750, 420)
    out(mat, col, "", P.MP_BASE_COLOR)
    out(mat, opac, "", P.MP_OPACITY)
    out(mat, const(mat, 0.05, -750, 560), "", P.MP_ROUGHNESS)
    out(mat, const(mat, 0.85, -750, 630), "", P.MP_SPECULAR)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    log("water material built")
    return mat


def build_spire_material():
    """Dark slate shingles for the castle tower roofs (engine cone primitives)."""
    mat = make_material("M_KFSpire")
    P = unreal.MaterialProperty
    out(mat, const3(mat, 0.050, 0.062, 0.085, -400, 0), "", P.MP_BASE_COLOR)
    out(mat, const(mat, 0.72, -400, 140), "", P.MP_ROUGHNESS)
    out(mat, const(mat, 0.45, -400, 210), "", P.MP_SPECULAR)
    out(mat, const(mat, 0.0, -400, 280), "", P.MP_METALLIC)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    log("spire material built")
    return mat


def make_mi(name, parent_path, vectors=None, scalars=None):
    sub = MAT_DIR + "/Foliage"
    if not eal.does_directory_exist(sub):
        eal.make_directory(sub)
    path = sub + "/" + name
    parent = unreal.load_asset(parent_path)
    if parent is None:
        log("WARN foliage parent missing " + parent_path)
        return None
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mi = asset_tools.create_asset(name, sub, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", parent)
    if vectors:
        for k, (r, g, b, a) in vectors.items():
            mel.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(r, g, b, a))
    if scalars:
        for k, v in scalars.items():
            mel.set_material_instance_scalar_parameter_value(mi, k, float(v))
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    return mi


def build_foliage_materials():
    """Green material overrides for the autumn-yellow imported trees/grass (lush reference look).
    Returns (mesh path substring, material, [slot material name hints], fallback slot)."""
    ov = []
    CATHF = "/Game/Abandoned_Cathedral/Foliage/Nanite_Foliage/"
    mi = make_mi("MI_KF_BirchLeaf", CATHF + "Birch_1-2/Material_Instance/MI_Leaf_01",
                 vectors={"Albedo_Tint": (0.46, 0.90, 0.34, 1.0), "Albedo_Controls": (1.0, 0.85, 1.0, 0.0)})
    if mi: ov.append(("Birch_1-2", mi, ["Leaf_01"], 1))
    mi = make_mi("MI_KF_BushLeafCath", CATHF + "Bush_1-2/Material_Instance/MI_Leaf_02",
                 vectors={"Albedo_Tint": (0.28, 0.60, 0.19, 1.0), "Albedo_Controls": (0.9, 0.9, 1.0, 0.0)})
    if mi: ov.append(("Bush_1-2", mi, ["Leaf_02"], 1))
    mi = make_mi("MI_KF_GrassCath", CATHF + "Grass_1-3/Material_Instance/MI_Grass_1-3",
                 vectors={"Albedo_Tint": (0.46, 0.90, 0.34, 1.0), "Albedo_Controls": (0.8, 1.0, 1.0, 0.0)})
    if mi: ov.append(("Grass_1-3", mi, ["MI_Grass_1-3"], 0))
    NANM = "/Game/Nanite_Env_Bundle_1/StunningNaturalPlace/Materials/"
    mi = make_mi("MI_KF_BushLeafNan", NANM + "MI_BushLeaves_1_V2",
                 vectors={"Tint": (0.50, 1.0, 0.28, 0.0)}, scalars={"Brightness": 1.6})
    if mi: ov.append(("S_Bush_Type_1", mi, ["BushLeaves"], 1))
    mi = make_mi("MI_KF_PineLeaves", NANM + "MI_PineLeaves",
                 vectors={"Tint": (0.38, 0.68, 0.50, 1.0)}, scalars={"Desat": 0.0, "Brightness": 1.1})
    if mi: ov.append(("S_Pine_Type_1", mi, ["PineLeaves"], 3))
    # Spruce forest pack: leaf texture is olive/yellow; green tint makes the conifers deep green.
    SPR = "/Game/ThirdParty/PN_interactiveSpruceForest/Materials/MaterialInstances/"
    for label, parent_sub, fb_slot in [("half_01", "half/high/spruce_half_01_leaf", 2), ("half_02", "half/high/spruce_half_02_leaf", 2),
                                       ("half_03", "half/high/spruce_half_03_leaf", 2), ("full_01", "full/high/spruce_full_01_leaf", 1),
                                       ("full_02", "full/high/spruce_full_02_leaf", 1), ("full_03", "full/high/spruce_full_03_leaf", 1)]:
        mi = make_mi("MI_KF_Spruce_" + label, SPR + parent_sub,
                     vectors={"Leaf Tint": (0.44, 0.76, 0.40, 0.0)}, scalars={"Leaf Brightness": 1.8})
        if mi: ov.append(("spruce_" + label, mi, [label + "_leaf"], fb_slot))
    mi = make_mi("MI_KF_GrassNan", NANM + "MI_Grass_v1",
                 vectors={"Tint": (0.52, 1.0, 0.36, 1.0)}, scalars={"Desat": 0.0})
    if mi: ov.append(("S_Grass_Type_1", mi, ["MI_Grass_v1"], 0))
    mi = make_mi("MI_KF_Fern", "/Game/Megascans/3D_Plants/FernB/MI_FernB",
                 vectors={"ALBEDO_Color_Overlay": (0.20, 0.50, 0.11, 1.0)}, scalars={"ALBEDO_Overlay_Strength": 0.45})
    if mi: ov.append(("FernB", mi, ["MI_FernB"], 0))
    log("foliage materials: %d overrides" % len(ov))
    return ov


# ------------------------------------------------------------------------------------------------
# World actors
# ------------------------------------------------------------------------------------------------
def build_environment():
    sun = eas.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0.0, 0.0, 4000.0), rot(pitch=-36.0, yaw=38.0))
    sc = sun.light_component
    sc.set_editor_property("intensity", 8.2)
    sc.set_editor_property("light_color", unreal.Color(r=255, g=236, b=210, a=255))
    sc.set_editor_property("atmosphere_sun_light", True)
    sc.set_editor_property("dynamic_shadow_distance_movable_light", 45000.0)
    sc.set_editor_property("dynamic_shadow_cascades", 4)
    sc.set_editor_property("cast_shadows", True)
    for sname, sval in [("light_source_angle", 1.2), ("volumetric_scattering_intensity", 2.4), ("shadow_bias", 0.5)]:
        try:
            sc.set_editor_property(sname, sval)
        except Exception as e:
            log("sun %s note: %s" % (sname, e))
    sun.set_actor_label("Sonnenlicht")
    sun.set_folder_path("Welt/Licht")

    sky = eas.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0.0, 0.0, 0.0), rot())
    sky.set_actor_label("Himmel")
    sky.set_folder_path("Welt/Licht")

    skylight = eas.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0.0, 0.0, 2500.0), rot())
    slc = skylight.light_component
    slc.set_editor_property("real_time_capture", True)
    slc.set_editor_property("intensity", 1.35)
    skylight.set_actor_label("Himmelslicht")
    skylight.set_folder_path("Welt/Licht")

    # Weather: a broken cumulus cloud layer high above the valley.
    try:
        cloud = eas.spawn_actor_from_class(unreal.VolumetricCloud, unreal.Vector(0.0, 0.0, 0.0), rot())
        comp = cloud.get_component_by_class(unreal.VolumetricCloudComponent)
        cmat = unreal.load_asset("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst")
        if comp is None:
            log("cloud note: no VolumetricCloudComponent")
        else:
            if cmat:
                comp.set_editor_property("material", cmat)
            for cname, cval in [("layer_bottom_altitude", 1.05), ("layer_height", 5.4), ("tracing_start_max_distance", 45.0),
                                ("tracing_max_distance", 150.0)]:
                try:
                    comp.set_editor_property(cname, cval)
                except Exception as e:
                    log("cloud %s note: %s" % (cname, e))
        cloud.set_actor_label("Wolken")
        cloud.set_folder_path("Welt/Licht")
    except Exception as e:
        log("volumetric cloud note: %s" % e)

    fog = eas.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(0.0, 0.0, 400.0), rot())
    fc = fog.component
    for fname, fval in [("fog_density", 0.0034), ("fog_height_falloff", 0.18), ("start_distance", 4000.0),
                        ("enable_volumetric_fog", True), ("volumetric_fog_scattering_distribution", 0.42),
                        ("fog_inscattering_luminance", unreal.LinearColor(0.58, 0.70, 0.84, 1.0)), ("fog_max_opacity", 0.86)]:
        try:
            fc.set_editor_property(fname, fval)
        except Exception as e:
            log("fog %s note: %s" % (fname, e))
    fog.set_actor_label("Talnebel")
    fog.set_folder_path("Welt/Licht")

    ppv = eas.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0.0, 0.0, 0.0), rot())
    ppv.set_editor_property("unbound", True)
    s = ppv.get_editor_property("settings")

    def pps(name, value):
        try:
            s.set_editor_property("override_" + name, True)
            s.set_editor_property(name, value)
        except Exception as e:
            log("pps %s note: %s" % (name, e))

    pps("bloom_intensity", 0.55)
    pps("vignette_intensity", 0.25)
    pps("ambient_occlusion_intensity", 0.70)
    pps("ambient_occlusion_radius", 160.0)
    pps("tone_curve_amount", 1.0)
    pps("auto_exposure_min_brightness", -1.0)
    pps("auto_exposure_max_brightness", 3.0)
    pps("auto_exposure_bias", 0.50)
    pps("film_slope", 0.9)
    pps("film_toe", 0.55)
    pps("film_shoulder", 0.26)
    pps("color_saturation", unreal.Vector4(1.12, 1.12, 1.12, 1.0))
    pps("color_contrast", unreal.Vector4(1.05, 1.05, 1.05, 1.0))
    pps("lens_flare_intensity", 0.12)
    ppv.set_editor_property("settings", s)
    ppv.set_actor_label("PostProcess_Welt")
    ppv.set_folder_path("Welt/Licht")
    log("environment built")


def build_water(water_mat):
    # Lake and all river strips are instances of one plane mesh in a single instanced group.
    plane_mesh = unreal.load_asset("/Engine/BasicShapes/Plane")
    ensure_material_usage(water_mat)
    z = m(world["water_z_m"])
    tfs = []
    lk = world["lake"]
    tfs.append(unreal.Transform(location=unreal.Vector(m(lk["cx"]), m(lk["cy"]), z), rotation=rot(yaw=float(lk["yaw"])),
                                scale=unreal.Vector(float(lk["rx"]) * 2.0 * 1.26, float(lk["ry"]) * 2.0 * 1.26, 1.0)))
    width = 46.0
    if world.get("rivers"):
        # Unified river list (north, south + the tributaries carved by build_world_data.py).
        for rv in world["rivers"]:
            river = [[float(p[0]), float(p[1])] for p in rv["pts"]]
            width = 2.0 * (float(rv.get("half_width_m", 11.0)) + 12.0)
            for (x1, y1), (x2, y2) in zip(river[:-1], river[1:]):
                cx, cy = (x1 + x2) * 0.5, (y1 + y2) * 0.5
                dx, dy = x2 - x1, y2 - y1
                length = math.hypot(dx, dy) + 3.0
                yaw = math.degrees(math.atan2(dy, dx))
                tfs.append(unreal.Transform(location=unreal.Vector(m(cx), m(cy), z), rotation=rot(yaw=yaw), scale=unreal.Vector(length, width, 1.0)))
            log("  river %s: %d points, %.0f m wide" % (rv["name"], len(river), width))
    else:
        for line_name in ("river_north", "river_south"):
            river = world[line_name]
            for (x1, y1), (x2, y2) in zip(river[:-1], river[1:]):
                cx, cy = (x1 + x2) * 0.5, (y1 + y2) * 0.5
                dx, dy = x2 - x1, y2 - y1
                length = math.hypot(dx, dy) + 3.0
                yaw = math.degrees(math.atan2(dy, dx))
                tfs.append(unreal.Transform(location=unreal.Vector(m(cx), m(cy), z), rotation=rot(yaw=yaw), scale=unreal.Vector(length, width, 1.0)))
    spawn_instance_group(plane_mesh, tfs, "Wasser", "Welt/Wasser", shadow=False, material=water_mat)
    log("water bodies: %d (1 instanced group)" % len(tfs))

    # Blocking volumes around the playable area (incl. river ends).
    edge = float(world["half_m"]) - 3.0
    spans = [((0.0, edge), (8.2, 1.2)), ((0.0, -edge), (8.2, 1.2)), ((edge, 0.0), (1.0, 8.2)), ((-edge, 0.0), (1.0, 8.2))]
    for (px, py), (sx, sy) in spans:
        v = eas.spawn_actor_from_class(unreal.BlockingVolume, unreal.Vector(m(px), m(py), 3000.0), rot())
        v.set_actor_scale3d(unreal.Vector(sx, sy, 45.0))
        v.set_actor_label("Grenze")
        v.set_folder_path("Welt/Grenzen")
        try:
            v.set_editor_property("actor_hidden", True)
        except Exception:
            pass
    log("border volumes built")


def build_markers():
    count = 0
    for ps in world["player_starts"]:
        # Generous clearance: the capsule must not clip sloping ground right at spawn.
        loc = unreal.Vector(m(ps["x"]), m(ps["y"]), m(ps["z"]) + 180.0)
        a = eas.spawn_actor_from_class(unreal.PlayerStart, loc, rot(yaw=float(ps["yaw"])))
        a.set_actor_label(ps["name"])
        a.set_folder_path("Marker/PlayerStarts")
        count += 1
    log("player starts: %d" % count)

    count = 0
    for npc in world["npcs"]:
        loc = unreal.Vector(m(npc["x"]), m(npc["y"]), m(npc["z"]))
        a = eas.spawn_actor_from_class(unreal.TargetPoint, loc, rot(yaw=(count * 37.0) % 360.0))
        tags = [unreal.Name("KronenfallNPC"),
                unreal.Name("radius:%d" % int(npc["radius"])),
                unreal.Name("speed:%d" % int(npc["speed"])),
                unreal.Name("scale:%.2f" % npc["scale"]),
                unreal.Name("name:%s" % npc["name"])]
        if npc.get("female"):
            tags.append(unreal.Name("female"))
        a.set_editor_property("tags", tags)
        a.set_actor_label("NPC_%02d_%s" % (count + 1, npc["name"].replace(" ", "_")))
        a.set_folder_path("Marker/NPCs")
        count += 1
    log("npc markers: %d" % count)


USAGE_SEEN = set()


def base_material(mat):
    while mat is not None and isinstance(mat, unreal.MaterialInstance):
        parent = None
        try:
            parent = mat.get_editor_property("parent")
        except Exception:
            parent = None
        if parent is None:
            try:
                parent = mat.get_base_material()
            except Exception:
                parent = None
        mat = parent
    return mat if isinstance(mat, unreal.Material) else None


def ensure_material_usage(mat):
    """Sets the InstancedStaticMeshes usage flag on one material (or its base material).
    Without it the engine renders instanced geometry with the default grey grid material."""
    usage = unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES
    base = base_material(mat)
    if base is None:
        return False
    key = base.get_path_name()
    if key in USAGE_SEEN:
        return False
    USAGE_SEEN.add(key)
    try:
        if mel.has_material_usage(base, usage):
            return False
        mel.set_material_usage(base, usage)
        mel.recompile_material(base)
        eal.save_loaded_asset(base)
        return True
    except Exception as e:
        log("usage fix note %s: %s" % (key, e))
        return False


def ensure_instanced_usage(mesh_paths):
    """Sets the InstancedStaticMeshes usage flag on the base materials of instanced meshes."""
    before = len(USAGE_SEEN)
    count = 0
    for mesh_path in mesh_paths:
        mesh = unreal.load_asset(mesh_path)
        if mesh is None:
            continue
        try:
            slots = mesh.get_editor_property("static_materials")
        except Exception as e:
            log("usage note: %s" % e)
            continue
        for sm in slots:
            try:
                mat = sm.get_editor_property("material_interface")
            except Exception:
                mat = None
            if mat is not None and ensure_material_usage(mat):
                count += 1
    if count > 0:
        log("instanced-mesh usage flag newly set on %d materials (%d checked)" % (count, len(USAGE_SEEN) - before))


def spawn_instance_group(mesh, tfs, label, folder, wiggle=False, shadow=True, blocking=False, cull=(0.0, 0.0), wpo=0.0, material=None):
    """Spawns one KronenfallInstanceGroup for world-space transforms. cull=(start, end) in cm, wpo in cm."""
    if mesh is None or not tfs:
        return None
    actor = eas.spawn_actor_from_class(unreal.KronenfallInstanceGroup, unreal.Vector(0.0, 0.0, 0.0), rot())
    actor.set_actor_label(label[:120])
    actor.set_folder_path(folder)
    actor.build_instances(mesh, tfs, bool(wiggle), bool(shadow), bool(blocking), float(cull[0]), float(cull[1]), float(wpo))
    if material is not None:
        try:
            slot, mat = material if isinstance(material, tuple) else (0, material)
            ensure_material_usage(mat)
            actor.instances.set_material(int(slot), mat)
        except Exception as e:
            log("override apply note: %s" % e)
    return actor


def build_placements(spire_mat, foliage_ov):
    if not placements:
        log("no placements.json yet - skipping settlements and vegetation")
        return
    mesh_cache = {}

    ls = None
    for a in eas.get_all_level_actors():
        if isinstance(a, unreal.Landscape):
            ls = a
            break

    def terrain_z(x_m, y_m):
        if not ls:
            return 0.0
        res = unreal.KronenfallLandscapeBuilder.get_landscape_height_at(ls, unreal.Vector(m(x_m), m(y_m), 0.0))
        z, valid = res if isinstance(res, tuple) else (res, True)
        return z if valid else 0.0

    # --- buildings from prefabs (relative transforms in cm) ---
    # Each structure is stored as instanced groups (one per mesh part) instead of hundreds of actors.
    prefabs = placements.get("prefabs", {})
    n_actors = 0
    n_struct_groups = 0
    struct_meshes = set()
    for i, st in enumerate(placements.get("structures", [])):
        pf = prefabs.get(st["prefab"])
        if not pf:
            log("WARN unknown prefab " + str(st["prefab"]))
            continue
        x_m, y_m, yaw = float(st["x"]), float(st["y"]), float(st.get("yaw", 0.0))
        sc = float(st.get("scale", 1.0))
        gz = terrain_z(x_m, y_m) if not st.get("use_z") else m(st["z"])
        yaw_r = math.radians(yaw)
        cy, sy = math.cos(yaw_r), math.sin(yaw_r)
        parts = {}
        for k, a in enumerate(pf["actors"]):
            mesh_path, dx, dy, dz, pitch, ayaw, roll, sx, sy_, sz = a[:10]
            flag = a[10] if len(a) > 10 else None
            wx = x_m * 100.0 + (dx * cy - dy * sy) * sc
            wy = y_m * 100.0 + (dx * sy + dy * cy) * sc
            wz = gz + dz * sc
            key = (mesh_path, flag != "none", mesh_path.endswith("/Cone"))
            parts.setdefault(key, []).append(unreal.Transform(
                location=unreal.Vector(wx, wy, wz), rotation=rot(pitch=pitch, yaw=ayaw + yaw, roll=roll),
                scale=unreal.Vector(sx * sc, sy_ * sc, sz * sc)))
            n_actors += 1
        for (mesh_path, blocking, is_cone), tfs in parts.items():
            mesh = mesh_cache.get(mesh_path)
            if mesh is None:
                mesh = unreal.load_asset(mesh_path)
                mesh_cache[mesh_path] = mesh
            if mesh is None:
                log("ERROR missing mesh " + mesh_path)
                continue
            if mesh_path not in struct_meshes:
                struct_meshes.add(mesh_path)
                ensure_instanced_usage([mesh_path])
            spawn_instance_group(mesh, tfs, "Gebaeude_%02d_%s" % (i, mesh_path.split("/")[-1][:18]), "Welt/Gebaeude",
                                 shadow=True, blocking=blocking, material=spire_mat if is_cone else None)
            n_struct_groups += 1
        log("structure %d: %s at (%.0f, %.0f) yaw %.0f -> %d parts" % (i, st["prefab"], x_m, y_m, yaw, len(pf["actors"])))
    log("structure parts: %d in %d instanced groups" % (n_actors, n_struct_groups))

    # --- single props (instanced per mesh) ---
    n_props = 0
    prop_groups = {}
    for p in placements.get("props", []):
        x_m, y_m = float(p["x"]), float(p["y"])
        gz = m(p["z"]) if "z" in p else terrain_z(x_m, y_m) + float(p.get("dz", 0.0)) * 100.0
        s = float(p.get("scale", 1.0))
        tf = unreal.Transform(
            location=unreal.Vector(m(x_m), m(y_m), gz),
            rotation=rot(pitch=float(p.get("pitch", 0.0)), yaw=float(p.get("yaw", 0.0)), roll=float(p.get("roll", 0.0))),
            scale=unreal.Vector(s * float(p.get("sx", 1.0)), s * float(p.get("sy", 1.0)), s * float(p.get("sz", 1.0))))
        prop_groups.setdefault((p["mesh"], p.get("collision", "block") != "none"), []).append(tf)
        n_props += 1
    for (mesh_path, blocking), tfs in prop_groups.items():
        mesh = mesh_cache.get(mesh_path)
        if mesh is None:
            mesh = unreal.load_asset(mesh_path)
            mesh_cache[mesh_path] = mesh
        if mesh is None:
            log("ERROR missing mesh " + mesh_path)
            continue
        ensure_instanced_usage([mesh_path])
        spawn_instance_group(mesh, tfs, "Props_%s" % mesh_path.split("/")[-1][:20], "Welt/Props", shadow=True, blocking=blocking)
    log("props: %d in %d instanced groups" % (n_props, len(prop_groups)))

    # --- vegetation from world.json candidates + mesh sets in placements.json ---
    # Everything is stored in instanced groups (InstancedStaticMesh, see KronenfallInstanceGroup):
    # tens of thousands of trees, bushes, grass, flowers, crops, rocks and cliffs. Big fields are
    # split into map cells, so whole cells behind the camera or beyond the cull distance are skipped.
    # The wind (world position offset) stops beyond the per-type distance, which keeps virtual
    # shadow maps and Lumen caches of far foliage valid instead of redrawing them every frame.
    sets = placements.get("vegetation", {})
    # (world.json key, mesh sets, folder, cast shadow, wiggle on player, blocking collision,
    #  cell size m (0 = one group per mesh), cull end m (0 = never), wind cut-off m (0 = always on)).
    # Cell sizes are chosen so that every group holds many instances: dense fields are tiled fine,
    # sparse types stay in one group per mesh. Total: about 6200 instanced groups.
    spawn_specs = [("trees", sets.get("trees", []), "Welt/Baeume", True, True, False, 160.0, 560.0, 180.0),
                   ("bushes", sets.get("bushes", []), "Welt/Buesche", False, True, False, 96.0, 150.0, 60.0),
                   ("rocks", sets.get("rocks", []), "Welt/Felsen", True, False, True, 250.0, 320.0, 0.0),
                   ("cliffs", sets.get("cliffs", []), "Welt/Klippen", True, False, True, 0.0, 0.0, 0.0),
                   ("grass", sets.get("grass", []), "Welt/Gras", False, False, False, 100.0, 90.0, 40.0),
                   ("crops", sets.get("crops", []), "Welt/Feldfruechte", False, False, False, 100.0, 100.0, 45.0),
                   ("flowers", sets.get("flowers", []), "Welt/Blumen", False, False, False, 0.0, 0.0, 45.0),
                   ("ferns", sets.get("ferns", []), "Welt/Farne", False, False, False, 0.0, 0.0, 50.0)]
    for key, meshes, folder, shadow, wiggle, blocking, cell_m, cull_end_m, wpo_m in spawn_specs:
        if not meshes or not hasattr(unreal, "KronenfallInstanceGroup"):
            if not hasattr(unreal, "KronenfallInstanceGroup"):
                log("ERROR KronenfallInstanceGroup class missing")
            continue
        items = world.get(key, [])
        dz = float(sets.get(key + "_dz", 0.0)) * 100.0
        groups = {}
        for idx, it in enumerate(items):
            x_m, y_m, z_m, s, yaw, kind = it[:6]
            pitch = float(it[6]) if len(it) > 6 else 0.0
            roll_v = float(it[7]) if len(it) > 7 else 0.0
            group = meshes[kind % len(meshes)]
            mesh_path = group[(idx * 7 + kind * 3) % len(group)]
            tf = unreal.Transform(location=unreal.Vector(m(x_m), m(y_m), m(z_m) + dz), rotation=rot(pitch=pitch, yaw=yaw, roll=roll_v), scale=unreal.Vector(s, s, s))
            cell = (int(math.floor(x_m / cell_m)), int(math.floor(y_m / cell_m))) if cell_m > 0.0 else (0, 0)
            groups.setdefault((mesh_path, cell), []).append(tf)
        cull = (cull_end_m * 0.85 * 100.0, cull_end_m * 100.0) if cull_end_m > 0.0 else (0.0, 0.0)
        wpo = wpo_m * 100.0
        mesh_override = {}
        n_groups = 0
        for (mesh_path, cell), tfs in groups.items():
            mesh = unreal.load_asset(mesh_path)
            if mesh is None:
                log("ERROR missing mesh " + mesh_path)
                continue
            if mesh_path not in mesh_override:
                # Material override and instanced-mesh usage flag once per mesh.
                ov = None
                ensure_instanced_usage([mesh_path])
                for key_sub, mat, names, fb_slot in foliage_ov:
                    if key_sub in mesh_path:
                        slot = fb_slot
                        try:
                            for si, sm in enumerate(mesh.get_editor_property("static_materials")):
                                mi = sm.get_editor_property("material_interface")
                                if mi and any(nm in mi.get_name() for nm in names):
                                    slot = si
                                    break
                        except Exception as e:
                            log("override slot note: %s" % e)
                        ensure_material_usage(mat)
                        ov = (int(slot), mat)
                        break
                mesh_override[mesh_path] = ov
            short = mesh_path.split("/")[-1][:18]
            actor = spawn_instance_group(mesh, tfs, "%s_%s_%d_%d" % (folder.split("/")[-1], short, cell[0], cell[1]), folder,
                                         wiggle=wiggle, shadow=shadow, blocking=blocking, cull=cull, wpo=wpo, material=mesh_override[mesh_path])
            if key == "trees" and actor is not None:
                # Crown sway when the player pushes through the canopy (no collision on the leaves).
                actor.set_wiggle_shape(430.0, 760.0, 5.5, 400.0)
            n_groups += 1
        log("vegetation %s: %d instances in %d groups (%d meshes)" % (key, len(items), n_groups, len(mesh_override)))

    # --- dry-stone walls along the hero path and field edges (instanced, blocking) ---
    wall_meshes = placements.get("wall_meshes", [])
    walls = placements.get("walls", [])
    if wall_meshes and walls and hasattr(unreal, "KronenfallInstanceGroup"):
        groups = {}
        for idx, w in enumerate(walls):
            x_m, y_m, s, yaw, kind = w
            mesh_path = wall_meshes[kind % len(wall_meshes)]
            tf = unreal.Transform(location=unreal.Vector(m(x_m), m(y_m), terrain_z(x_m, y_m) - 4.0), rotation=rot(yaw=yaw), scale=unreal.Vector(s, s, s))
            groups.setdefault(mesh_path, []).append(tf)
        n_groups = 0
        for mesh_path, tfs in groups.items():
            mesh = unreal.load_asset(mesh_path)
            if mesh is None:
                log("ERROR missing mesh " + mesh_path)
                continue
            ensure_instanced_usage([mesh_path])
            spawn_instance_group(mesh, tfs, "Mauern_%s" % mesh_path.split("/")[-1][:20], "Welt/Mauern", shadow=True, blocking=True)
            n_groups += 1
        log("vegetation walls: %d instances in %d groups" % (len(walls), n_groups))


def build_braziers():
    """Warm glowing braziers (emissive coals + point light) at the squares, gate and bridge village."""
    mat = make_material("M_KFEmissive")
    P = unreal.MaterialProperty
    try:
        mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    except Exception as e:
        log("emissive shading note: %s" % e)
    glow = node2(mat, "Multiply", const3(mat, 1.0, 0.45, 0.12, -500, 0), "", const(mat, 16.0, -500, 120), "", -300, 40)
    out(mat, glow, "", P.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    ensure_material_usage(mat)

    ls = None
    for a in eas.get_all_level_actors():
        if isinstance(a, unreal.Landscape):
            ls = a
            break

    def gz(x_m, y_m):
        if not ls:
            return 0.0
        res = unreal.KronenfallLandscapeBuilder.get_landscape_height_at(ls, unreal.Vector(m(x_m), m(y_m), 0.0))
        z, valid = res if isinstance(res, tuple) else (res, True)
        return z if valid else 0.0

    cyl = "/Engine/BasicShapes/Cylinder"
    sph = "/Engine/BasicShapes/Sphere"
    spots = [(164.0, -311.0), (176.0, -322.0), (-41.7, 150.0), (-46.6, 146.4), (50.5, 86.0), (402.0, 88.0),
             (-66.0, -499.0), (-486.0, -186.0), (-6.0, -172.0)]
    # Posts, bowls and glowing coals of all braziers are two instanced groups; only the lights are actors.
    cyl_tfs = []
    coal_tfs = []
    for i, (bx, by) in enumerate(spots):
        z = gz(bx, by)
        cyl_tfs.append(unreal.Transform(location=unreal.Vector(m(bx), m(by), z + 55.0), rotation=rot(), scale=unreal.Vector(0.14, 0.14, 1.1)))
        cyl_tfs.append(unreal.Transform(location=unreal.Vector(m(bx), m(by), z + 118.0), rotation=rot(), scale=unreal.Vector(0.62, 0.62, 0.22)))
        coal_tfs.append(unreal.Transform(location=unreal.Vector(m(bx), m(by), z + 130.0), rotation=rot(), scale=unreal.Vector(0.42, 0.42, 0.26)))
        try:
            lamp = eas.spawn_actor_from_class(unreal.PointLight, unreal.Vector(m(bx), m(by), z + 158.0), rot())
            lc = lamp.point_light_component
            lc.set_editor_property("intensity", 900.0)
            lc.set_editor_property("attenuation_radius", 900.0)
            lc.set_editor_property("light_color", unreal.Color(r=255, g=150, b=70, a=255))
            lc.set_editor_property("cast_shadows", False)
            lamp.set_actor_label("Feuerschale_%d" % (i + 1))
            lamp.set_folder_path("Welt/Feuer")
        except Exception as e:
            log("brazier light note: %s" % e)
    cyl_mesh = unreal.load_asset(cyl)
    sph_mesh = unreal.load_asset(sph)
    spawn_instance_group(cyl_mesh, cyl_tfs, "Feuerschalen_Staender", "Welt/Feuer", shadow=True)
    spawn_instance_group(sph_mesh, coal_tfs, "Feuerschalen_Glut", "Welt/Feuer", shadow=False, material=mat)
    log("braziers: %d (2 instanced groups + %d lights)" % (len(spots), len(spots)))


def import_footprint_texture():
    src = os.path.join(ROOT, "Tools", "tex", "footprint.png")
    path = TEX_DIR + "/T_KFFootprint"
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    task = unreal.AssetImportTask()
    task.filename = src
    task.destination_path = TEX_DIR
    task.destination_name = "T_KFFootprint"
    task.automated = True
    task.replace_existing = True
    task.save = True
    task.factory = unreal.TextureFactory()
    asset_tools.import_asset_tasks([task])
    tex = unreal.load_asset(path)
    if tex is None:
        log("ERROR footprint texture missing: " + src)
    return tex


def build_rain_material():
    """Unlit translucent rain streak (pale blue, 22 % opacity); instanced by AKronenfallWeather."""
    mat = make_material("M_KFRain")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    P = unreal.MaterialProperty
    out(mat, const3(mat, 0.60, 0.70, 0.85, -400, 0), "", P.MP_EMISSIVE_COLOR)
    out(mat, const(mat, 0.22, -400, 140), "", P.MP_OPACITY)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    ensure_material_usage(mat)
    log("rain material built")
    return mat


def build_footprint_material(name, r, g, b, opacity, tex):
    """Translucent lit footprint decal quad: base colour solid, opacity from the print texture alpha."""
    mat = make_material(name)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("two_sided", True)
    P = unreal.MaterialProperty
    out(mat, const3(mat, r, g, b, -500, 200), "", P.MP_BASE_COLOR)
    if tex is not None:
        ts = tsample(mat, TEX_DIR + "/T_KFFootprint", None, -700, 0)
        op = node2(mat, "Multiply", ts, "A", const(mat, opacity, -500, 120), "", -350, 80)
        out(mat, op, "", P.MP_OPACITY)
    else:
        out(mat, const(mat, 0.0, -350, 80), "", P.MP_OPACITY)
    out(mat, const(mat, 0.88, -350, 260), "", P.MP_ROUGHNESS)
    out(mat, const(mat, 0.15, -350, 320), "", P.MP_SPECULAR)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    ensure_material_usage(mat)
    log("footprint material built: " + name)
    return mat


def build_tree_collision(spire_mat):
    """Invisible trunk hitboxes: one cylinder instance per tree in 160 m cells, BlockAll collision."""
    cyl = unreal.load_asset("/Engine/BasicShapes/Cylinder")
    groups = {}
    n_trees = 0
    for it in world.get("trees", []):
        x, y, z, s = float(it[0]), float(it[1]), float(it[2]), float(it[3])
        yaw = float(it[4]) if len(it) > 4 else 0.0
        # Engine cylinder: 100 cm tall, 100 cm diameter at scale 1. Trunk radius grows with tree scale.
        rad = max(0.26, 0.33 * s)
        h = 4.5 + 1.6 * s
        cell = (int(math.floor(x / 160.0)), int(math.floor(y / 160.0)))
        groups.setdefault(cell, []).append(unreal.Transform(
            location=unreal.Vector(m(x), m(y), m(z) + h * 50.0), rotation=rot(yaw=yaw),
            scale=unreal.Vector(rad * 2.0, rad * 2.0, h)))
        n_trees += 1
    n_groups = 0
    for (cx, cy), tfs in groups.items():
        a = spawn_instance_group(cyl, tfs, "Baumkollision_%d_%d" % (cx, cy), "Welt/Baumkollision",
                                 shadow=False, blocking=True, material=spire_mat)
        if a is not None:
            a.make_collision_only()
            n_groups += 1
    log("tree trunk collision: %d trees in %d hidden blocking groups" % (n_trees, n_groups))


def build_world_data_actor():
    """Gameplay data of the open world: water shapes, snow line, play area, roads, fields, clearings."""
    wd = eas.spawn_actor_from_class(unreal.KronenfallWorldData, unreal.Vector(0.0, 0.0, 0.0), rot())
    wd.set_actor_label("WeltDaten")
    wd.set_folder_path("Welt/Daten")
    wd.set_editor_property("water_z_cm", float(m(world["water_z_m"])))
    wd.set_editor_property("snow_z_cm", float(m(world.get("snow_z_m", 152.0))))
    wd.set_editor_property("play_half_cm", float(m(world.get("play_half_m", 880.0))))
    lk = world["lake"]
    wd.set_editor_property("lake_center_m", unreal.Vector2D(float(lk["cx"]), float(lk["cy"])))
    wd.set_editor_property("lake_radius_xm", float(lk["rx"]))
    wd.set_editor_property("lake_radius_ym", float(lk["ry"]))
    wd.set_editor_property("lake_yaw_deg", float(lk["yaw"]))

    def polyline(name, half_w, pts):
        pl = unreal.KFPolyline()
        pl.set_editor_property("name", str(name))
        pl.set_editor_property("half_width_m", float(half_w))
        pl.set_editor_property("points_m", [unreal.Vector2D(float(p[0]), float(p[1])) for p in pts])
        return pl

    wd.set_editor_property("rivers", [polyline(rv["name"], rv.get("half_width_m", 11.0), rv["pts"]) for rv in world.get("rivers", [])])
    wd.set_editor_property("roads", [polyline("road_%d" % i, 4.5, rd) for i, rd in enumerate(world.get("roads", []))])
    rects = []
    for f in world.get("fields", []):
        rc = unreal.KFRectM()
        rc.set_editor_property("center_m", unreal.Vector2D(float(f["cx"]), float(f["cy"])))
        rc.set_editor_property("size_m", unreal.Vector2D(float(f["w"]), float(f["d"])))
        rc.set_editor_property("yaw_deg", float(f.get("yaw", 0.0)))
        rects.append(rc)
    wd.set_editor_property("fields", rects)
    clearings = []
    for name, poi in world.get("pois", {}).items():
        r = float(poi.get("radius", 0.0))
        if r > 0.0 and name != "see":
            clearings.append(unreal.Vector(m(poi["x"]), m(poi["y"]), m(r)))
    wd.set_editor_property("clearings", clearings)
    log("world data actor: %d rivers, %d roads, %d fields, %d clearings" % (
        len(world.get("rivers", [])), len(world.get("roads", [])), len(rects), len(clearings)))


def build_grass_field():
    """Streamed meadow grass around the player (AKronenfallGrassField): only nearby cells exist."""
    sets = placements.get("vegetation", {})
    paths = []
    for group in sets.get("grass", []):
        if group and group[0] not in paths:
            paths.append(group[0])
    paths = paths[:10]
    meshes = [unreal.load_asset(p) for p in paths]
    meshes = [mm for mm in meshes if mm is not None]
    if not meshes:
        log("ERROR grass field: no grass meshes in placements.json")
        return
    a = eas.spawn_actor_from_class(unreal.KronenfallGrassField, unreal.Vector(0.0, 0.0, 0.0), rot())
    a.set_actor_label("GrasStreaming")
    a.set_folder_path("Welt/Gras")
    a.set_editor_property("grass_meshes", meshes)
    log("grass field actor: %d meshes" % len(meshes))


def main():
    log("start; placements=%s" % bool(placements))
    for d in (MAT_DIR, TEX_DIR):
        if not eal.does_directory_exist(d):
            eal.make_directory(d)

    import_ground_mask()
    footprint_tex = import_footprint_texture()
    terrain_mat = build_terrain_material()
    water_mat = build_water_material()
    spire_mat = build_spire_material()
    rain_mat = build_rain_material()
    build_footprint_material("M_KFFootprint", 0.035, 0.028, 0.022, 0.80, footprint_tex)
    build_footprint_material("M_KFFootprintSnow", 0.50, 0.57, 0.68, 0.55, footprint_tex)
    foliage_ov = build_foliage_materials()

    if eal.does_asset_exist(MAP_PATH):
        eal.delete_asset(MAP_PATH)
    ok = les.new_level(MAP_PATH)
    log("new_level=%s" % ok)
    uworld = uas.get_editor_world()

    hm = os.path.join(DATA_DIR, "heightmap.r16")
    origin = world["landscape_origin_cm"]
    scale = world["landscape_scale"]
    t = time.time()
    ls = unreal.KronenfallLandscapeBuilder.create_landscape_from_heightmap_file(
        uworld, hm, world["verts"], world["verts"], 63, 1,
        unreal.Vector(origin[0], origin[1], origin[2]), unreal.Vector(scale[0], scale[1], scale[2]), terrain_mat, 0)
    log("landscape=%s in %.1fs" % (ls, time.time() - t))
    if ls:
        ls.set_actor_label("Landschaft_DasTalDerKrone")
        ls.set_folder_path("Welt/Terrain")

    build_environment()
    build_water(water_mat)
    build_markers()
    build_placements(spire_mat, foliage_ov)
    build_braziers()
    build_tree_collision(spire_mat)
    build_world_data_actor()
    build_grass_field()

    # world settings
    ws = uworld.get_world_settings()
    try:
        ws.set_editor_property("default_game_mode", unreal.load_class(None, "/Script/Kronenfall.KronenfallGameMode"))
    except Exception as e:
        log("world settings note: %s" % e)

    saved = les.save_current_level()
    log("saved=%s" % saved)
    log("actors total: %d" % len(eas.get_all_level_actors()))
    with open(os.path.join(ROOT, "Saved", "build_world_report.txt"), "w", encoding="utf-8") as f:
        f.write("\n".join(report))


main()
