# Creates the empty gameplay map /Game/Maps/DerHof.
# The arena geometry and lights are spawned at runtime by AKronenfallGameMode.
# Run: UnrealEditor-Cmd.exe Kronenfall.uproject -run=pythonscript -script=Tools/create_map.py

import unreal

MAP_PATH = "/Game/Maps/DerHof"

unreal.log("KF_MAP: creating " + MAP_PATH)
world = unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
if world is None:
    raise RuntimeError("KF_MAP: new_blank_map returned None")

saved = unreal.EditorLoadingAndSavingUtils.save_map(world, MAP_PATH)
if not saved:
    raise RuntimeError("KF_MAP: save_map failed for " + MAP_PATH)

unreal.log("KF_MAP_OK " + MAP_PATH)
