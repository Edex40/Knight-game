import unreal, math
def say(s): unreal.log("KF_POSE " + str(s))
ad = "/Game/Characters/DarkKnight/Animations/"
eal = unreal.EditorAssetLibrary
opts = unreal.AnimPoseEvaluationOptions()
space = unreal.AnimPoseSpaces.WORLD
a = eal.load_asset(ad + "A_Knight_km_idle_combat")
pose = a.get_anim_pose_at_frame(0, opts)
say("pose dir: " + str([m for m in dir(pose) if not m.startswith("_")]))
say("poseext dir: " + str([m for m in dir(unreal.AnimPoseExtensions) if not m.startswith("_")]))
skel = eal.load_asset("/Game/Characters/DarkKnight/Character/SK_Knight_Skeleton")
say("skel dir: " + str([m for m in dir(skel) if "bone" in m.lower() or "ref" in m.lower() or "pose" in m.lower()]))
names = []
try:
    names = list(unreal.AnimPoseExtensions.get_bone_names(pose)) if hasattr(unreal.AnimPoseExtensions, "get_bone_names") else []
except Exception as e:
    say("names err %s" % e)
say("bones(%d): %s" % (len(names), ",".join(str(n) for n in names)))
for bn in ["root", "pelvis", "spine_01", "spine_02", "spine_03", "neck_01", "head", "clavicle_l", "upperarm_l", "lowerarm_l", "hand_l",
           "clavicle_r", "upperarm_r", "lowerarm_r", "hand_r", "weapon_r", "thigh_l", "calf_l", "foot_l", "ball_l", "thigh_r", "calf_r", "foot_r", "ball_r"]:
    try:
        t = pose.get_bone_pose(bn, space)
        tr = t.translation; q = t.rotation
        say("%s pos=(%.1f %.1f %.1f) quat=(%.3f %.3f %.3f %.3f)" % (bn, tr.x, tr.y, tr.z, q.x, q.y, q.z, q.w))
    except Exception as e:
        say("%s ERR %s" % (bn, e))
say("DONE")
