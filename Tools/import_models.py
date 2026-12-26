"""Imports the downloaded open-world character models into Unreal (run with the editor's Python commandlet).

Sources (all original files live in SourceAssets/):
  - "Armoured Knight"  vinish.dev, CC BY 4.0  -> /Game/Characters/Knight/armoured-knight
  - "Knights" (7 of 12) vinish.dev, CC BY 4.0 -> /Game/Characters/Knights/<name>
  - "Wyvern"           vinish.dev, CC BY 4.0  -> /Game/Characters/Wyvern/wyvern
  - "Kite Shield"      Poly Haven, CC0 1.0    -> /Game/Props/KiteShield/kite_shield_fbx

The models are imported unchanged; scale, rotation, weapon mounts and the chosen clips are set in
C++ (KronenfallCharacter, KronenfallVillager, KronenfallWingedFoe). See Docs/Lizenzregister.md.

Usage: UnrealEditor-Cmd.exe <project>.uproject -run=pythonscript -script=<path>/Tools/import_models.py -unattended -nullrhi -nosplash
"""
import os
import unreal

ROOT = unreal.Paths.project_dir()
EAL = unreal.EditorAssetLibrary

KNIGHTS = [
    "great-helm-knight",
    "chain-mail-knight",
    "plate-armour-knight",
    "black-knight",
    "knight-commander",
    "knight-errant",
    "lady-knight",
]

IMPORTS = [
    ("SourceAssets/vinish/armoured-knight.glb", "/Game/Characters/Knight"),
    ("SourceAssets/vinish/wyvern.glb", "/Game/Characters/Wyvern"),
    ("SourceAssets/polyhaven/kite_shield_fbx/kite_shield_2k.fbx", "/Game/Props/KiteShield"),
] + [("SourceAssets/vinish/knights/knights/%s.glb" % k, "/Game/Characters/Knights") for k in KNIGHTS]


def import_file(src, dest):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", src)
    task.set_editor_property("destination_path", dest)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    try:
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    except Exception as e:
        unreal.log_warning("KF import failed for %s: %s" % (src, e))
    unreal.log("KF imported %s -> %s" % (os.path.basename(src), dest))


def remove_stale_dirs():
    # Folders from earlier import trials; the final assets live in the per-model folders below.
    for path in [
        "/Game/Characters/Knight/TestHero",
        "/Game/Characters/Knights/TestKnight",
        "/Game/Characters/Wyvern/TestWyvern",
        "/Game/Props/KiteShield/TestShield",
        "/Game/Props/KiteShield/kite_shield_2k",
    ]:
        if EAL.does_directory_exist(path):
            EAL.delete_directory(path)
    # import_file() replaces existing assets, so the final folders need no cleanup.


remove_stale_dirs()
for src_rel, dest in IMPORTS:
    import_file(os.path.join(ROOT, src_rel), dest)

for folder in ["/Game/Characters/Knight", "/Game/Characters/Knights", "/Game/Characters/Wyvern", "/Game/Props/KiteShield"]:
    assets = EAL.list_assets(folder, recursive=True, include_folder=False)
    unreal.log("KF final list %s: %d assets" % (folder, len(assets)))
unreal.log("KF_IMPORT_DONE")
