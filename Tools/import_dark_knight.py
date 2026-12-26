"""Imports the player model "Dark Fantasy Knight" (Bento Pack) into Unreal.

Source files: SourceAssets/dark-fantasy-knight/ (Character + Longsword weapon, selected clips).
Creates:
  /Game/Characters/DarkKnight/Character/SK_Knight     skeletal mesh (6 parts merged by Unreal, 70 bones)
  /Game/Characters/DarkKnight/Weapons/SK_Knight_Longsword  skinned longsword bound to the same skeleton
  /Game/Characters/DarkKnight/Animations/A_Knight_<clip>  selected clips (root locked in place)
  /Game/Characters/DarkKnight/Textures/...            BaseColor, Normal, ORM (2K cap)
  /Game/Characters/DarkKnight/Materials/M_DK_Master + MI_DK_Body, _Gauntlet, _Helmet, _Longsword
All clips get RootMotionRootLock = AnimFirstFrame so they play in place on the single node animation instance of
AKronenfallCharacter (hip motion stays, root translation is pinned). See Docs/Lizenzregister.md.

Usage: UnrealEditor-Cmd.exe <project>.uproject -run=pythonscript -script=<path>/Tools/import_dark_knight.py -unattended -nullrhi -nosplash
"""
import os
import unreal

ROOT = unreal.Paths.project_dir()
SRC = os.path.join(ROOT, "SourceAssets", "dark-fantasy-knight")
BASE = "/Game/Characters/DarkKnight"
CHAR_DIR = BASE + "/Character"
WEAPON_DIR = BASE + "/Weapons"
ANIM_DIR = BASE + "/Animations"
TEX_DIR = BASE + "/Textures"
MAT_DIR = BASE + "/Materials"

tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
log = []


def say(msg):
    log.append(str(msg))
    unreal.log("KF_DK " + str(msg))


def import_texture(path, kind, max_size=2048):
    name = os.path.splitext(os.path.basename(path))[0]
    asset = TEX_DIR + "/" + name
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", path)
    t.set_editor_property("destination_path", TEX_DIR)
    t.set_editor_property("automated", True)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("save", False)
    tools.import_asset_tasks([t])
    tex = eal.load_asset(asset)
    if tex is None:
        say("WARN texture missing after import: " + asset)
        return None
    if kind == "Normal":
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("flip_green_channel", False)
    elif kind == "ORM":
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    else:
        tex.set_editor_property("srgb", True)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    try:
        tex.set_editor_property("max_texture_size", max_size)
    except Exception as e:
        say("max_texture_size note: %s" % e)
    eal.save_loaded_asset(tex, False)
    return tex


def make_master(tex_bc, tex_n, tex_orm):
    path = MAT_DIR + "/M_DK_Master"
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mat = tools.create_asset("M_DK_Master", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    st = unreal.MaterialSamplerType
    mp = unreal.MaterialProperty

    def sampler(name, tex, stype, x, y):
        e = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, x, y)
        e.set_editor_property("parameter_name", name)
        e.set_editor_property("texture", tex)
        e.set_editor_property("sampler_type", stype)
        return e

    bc = sampler("BaseColor", tex_bc, st.SAMPLERTYPE_COLOR, -800, -300)
    nm = sampler("Normal", tex_n, st.SAMPLERTYPE_NORMAL, -800, 0)
    orm = sampler("ORM", tex_orm, st.SAMPLERTYPE_MASKS, -800, 300)
    mel.connect_material_property(bc, "RGB", mp.MP_BASE_COLOR)
    mel.connect_material_property(nm, "RGB", mp.MP_NORMAL)
    mel.connect_material_property(orm, "R", mp.MP_AMBIENT_OCCLUSION)
    mel.connect_material_property(orm, "G", mp.MP_ROUGHNESS)
    mel.connect_material_property(orm, "B", mp.MP_METALLIC)
    # Skeletal-mesh usage flag: without it cooked builds render the knight with the default material.
    mel.set_material_usage(mat, unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat, False)
    return mat


def make_instance(master, name, tex_bc, tex_n, tex_orm):
    path = MAT_DIR + "/" + name
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mi = tools.create_asset(name, MAT_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, master)
    mel.set_material_instance_texture_parameter_value(mi, "BaseColor", tex_bc)
    mel.set_material_instance_texture_parameter_value(mi, "Normal", tex_n)
    mel.set_material_instance_texture_parameter_value(mi, "ORM", tex_orm)
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi, False)
    return mi


def run_task(task):
    tools.import_asset_tasks([task])
    try:
        paths = [str(p) for p in task.get_editor_property("imported_object_paths")]
    except Exception:
        paths = []
    return paths


def main():
    if eal.does_directory_exist(BASE):
        eal.delete_directory(BASE)
    for d in (CHAR_DIR, WEAPON_DIR, ANIM_DIR, TEX_DIR, MAT_DIR):
        eal.make_directory(d)

    # --- textures ---
    sets = {
        "Body": (SRC + "/Character/Textures/Common/T_Knight_Body_BaseColor.png", SRC + "/Character/Textures/Unreal/T_Knight_Body_Normal.png", SRC + "/Character/Textures/Unreal/T_Knight_Body_ORM.png"),
        "Gauntlet": (SRC + "/Character/Textures/Common/T_Knight_Gauntlet_BaseColor.png", SRC + "/Character/Textures/Unreal/T_Knight_Gauntlet_Normal.png", SRC + "/Character/Textures/Unreal/T_Knight_Gauntlet_ORM.png"),
        "Helmet": (SRC + "/Character/Textures/Common/T_Knight_Helmet_BaseColor.png", SRC + "/Character/Textures/Unreal/T_Knight_Helmet_Normal.png", SRC + "/Character/Textures/Unreal/T_Knight_Helmet_ORM.png"),
        "Longsword": (SRC + "/Weapons/Longsword_Textures/Common/T_Knight_Longsword_BaseColor.png", SRC + "/Weapons/Longsword_Textures/Unreal/T_Knight_Longsword_Normal.png", SRC + "/Weapons/Longsword_Textures/Unreal/T_Knight_Longsword_ORM.png"),
    }
    texs = {}
    for part, (bc, n, orm) in sets.items():
        texs[part] = (import_texture(bc, "BaseColor"), import_texture(n, "Normal"), import_texture(orm, "ORM"))
        say("textures %s: %s" % (part, [t.get_name() if t else None for t in texs[part]]))

    master = make_master(texs["Body"][0], texs["Body"][1], texs["Body"][2])
    mis = {part: make_instance(master, "MI_DK_" + part, *texs[part]) for part in sets}
    say("materials: %s" % [m.get_path_name() for m in mis.values()])

    # --- character mesh ---
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", SRC + "/Character/SK_Knight.fbx")
    t.set_editor_property("destination_path", CHAR_DIR)
    t.set_editor_property("automated", True)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("save", True)
    paths = run_task(t)
    say("character import -> %s" % paths)
    assets = [p for p in eal.list_assets(CHAR_DIR, recursive=True, include_folder=False)]
    skeleton = None
    char_mesh = None
    for p in assets:
        a = eal.load_asset(p)
        if isinstance(a, unreal.Skeleton):
            skeleton = a
        elif isinstance(a, unreal.SkeletalMesh) and char_mesh is None:
            char_mesh = a
    say("char mesh=%s skeleton=%s" % (char_mesh.get_path_name() if char_mesh else None, skeleton.get_path_name() if skeleton else None))
    if not char_mesh or not skeleton:
        say("ERROR character import failed")
        return

    # --- weapon (skinned longsword on the same skeleton) ---
    opt = unreal.FbxImportUI()
    opt.set_editor_property("import_mesh", True)
    opt.set_editor_property("import_as_skeletal", True)
    opt.set_editor_property("import_animations", False)
    opt.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH)
    opt.set_editor_property("automated_import_should_detect_type", False)
    opt.set_editor_property("import_materials", False)
    opt.set_editor_property("import_textures", False)
    opt.set_editor_property("create_physics_asset", False)
    opt.set_editor_property("skeleton", skeleton)
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", SRC + "/Weapons/Longsword_FBX/Props/SK_Knight_Longsword.fbx")
    t.set_editor_property("destination_path", WEAPON_DIR)
    t.set_editor_property("automated", True)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("save", True)
    t.set_editor_property("options", opt)
    say("weapon import -> %s" % run_task(t))
    for p in eal.list_assets(WEAPON_DIR, recursive=True, include_folder=False):
        a = eal.load_asset(p)
        if isinstance(a, unreal.SkeletalMesh):
            try:
                sk = a.get_editor_property("skeleton")
                say("weapon mesh %s skeleton=%s" % (a.get_name(), sk.get_path_name() if sk else None))
            except Exception as e:
                say("weapon skeleton read note: %s" % e)

    # --- static sword too (unused fallback, small) ---
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", SRC + "/Weapons/Longsword_FBX/Props/SM_Knight_Longsword.fbx")
    t.set_editor_property("destination_path", WEAPON_DIR)
    t.set_editor_property("automated", True)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("save", True)
    try:
        say("static sword import -> %s" % run_task(t))
    except Exception as e:
        say("static sword note: %s" % e)

    # --- animations ---
    anim_files = []
    adir = SRC + "/Character/Animations"
    for f in sorted(os.listdir(adir)):
        if f.lower().endswith(".fbx"):
            anim_files.append(os.path.join(adir, f))
    wdir = SRC + "/Weapons/Longsword_FBX/Animations/Combat_Longsword"
    for f in sorted(os.listdir(wdir)):
        if f.lower().endswith(".fbx"):
            anim_files.append(os.path.join(wdir, f))
    for f in anim_files:
        opt = unreal.FbxImportUI()
        opt.set_editor_property("import_mesh", False)
        opt.set_editor_property("import_as_skeletal", True)
        opt.set_editor_property("import_animations", True)
        opt.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_ANIMATION)
        opt.set_editor_property("automated_import_should_detect_type", False)
        opt.set_editor_property("import_materials", False)
        opt.set_editor_property("import_textures", False)
        opt.set_editor_property("skeleton", skeleton)
        t = unreal.AssetImportTask()
        t.set_editor_property("filename", f)
        t.set_editor_property("destination_path", ANIM_DIR)
        t.set_editor_property("automated", True)
        t.set_editor_property("replace_existing", True)
        t.set_editor_property("save", True)
        t.set_editor_property("options", opt)
        try:
            res = run_task(t)
        except Exception as e:
            say("WARN anim import exception %s: %s" % (os.path.basename(f), e))
            res = []
        say("anim %s -> %s" % (os.path.basename(f), res))
    # Root lock: clips play in place on the single node instance (root translation pinned, hips stay).
    for p in eal.list_assets(ANIM_DIR, recursive=True, include_folder=False):
        a = eal.load_asset(p)
        if isinstance(a, unreal.AnimSequence):
            try:
                a.set_editor_property("root_motion_root_lock", unreal.RootMotionRootLock.ANIM_FIRST_FRAME)
                a.set_editor_property("enable_root_motion", False)
                eal.save_loaded_asset(a, False)
            except Exception as e:
                say("root lock note %s: %s" % (a.get_name(), e))

    # --- materials on the meshes ---
    def assign_materials(mesh, mapping):
        slots = mesh.get_editor_property("materials")
        changed = 0
        for i in range(len(slots)):
            m = slots[i]
            sname = str(m.get_editor_property("material_slot_name"))
            for key, mi in mapping.items():
                if key in sname:
                    m.set_editor_property("material_interface", mi)
                    slots[i] = m
                    changed += 1
                    break
        if changed:
            mesh.set_editor_property("materials", slots)
            eal.save_loaded_asset(mesh, False)
        return [(str(s.get_editor_property("material_slot_name")), (s.get_editor_property("material_interface").get_name() if s.get_editor_property("material_interface") else None)) for s in mesh.get_editor_property("materials")]

    char_map = {"Knight_Body": mis["Body"], "Knight_Gauntlet": mis["Gauntlet"], "Knight_Helmet": mis["Helmet"], "Knight_Skirt": mis["Body"], "Knight_Undersuit": mis["Body"]}
    say("char slots: %s" % assign_materials(char_mesh, char_map))
    sword_mesh = None
    for p in eal.list_assets(WEAPON_DIR, recursive=True, include_folder=False):
        a = eal.load_asset(p)
        if isinstance(a, unreal.SkeletalMesh):
            sword_mesh = a
            say("sword slots: %s" % assign_materials(a, {"Longsword": mis["Longsword"], "Knight": mis["Longsword"]}))

    # --- report ---
    try:
        b = char_mesh.get_bounds()
        say("char bounds origin=%s extent=%s" % (b.origin, b.box_extent))
    except Exception as e:
        say("bounds note: %s" % e)
    try:
        subs = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
        names = [str(n) for n in subs.get_bone_names(char_mesh)]
        say("bones(%d): %s" % (len(names), names))
    except Exception as e:
        say("bone list note: %s" % e)
    anims = []
    for p in eal.list_assets(ANIM_DIR, recursive=True, include_folder=False):
        a = eal.load_asset(p)
        if isinstance(a, unreal.AnimSequence):
            anims.append("%s=%.2fs" % (a.get_name(), a.get_play_length()))
    say("anims(%d): %s" % (len(anims), ", ".join(sorted(anims))))
    open(os.path.join(ROOT, "Saved", "import_dark_knight.txt"), "w", encoding="utf-8").write("\n".join(log))
    unreal.log("KF_DK_IMPORT_DONE")


main()
