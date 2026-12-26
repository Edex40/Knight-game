import unreal, math
def say(s): unreal.log("KF_A " + str(s))
ad = "/Game/Characters/DarkKnight/Animations/"
eal = unreal.EditorAssetLibrary
opts = unreal.AnimPoseEvaluationOptions()
space = unreal.AnimPoseSpaces.WORLD
clips = ["km_attack_slash", "km_attack_overhead", "km_attack_thrust", "km_rising_cut", "km_spin_slash", "km_attack_slash_sword",
         "front_kick_02", "km_block", "km_guard_high_idle", "km_parry_riposte", "km_parry_riposte_sword",
         "km_roll_forward_inplace", "km_dodge_back_inplace", "hit_to_body_01", "hit_to_stomach", "km_hit_front",
         "km_idle_combat", "idle", "idle_sword", "km_warrior_idle_b", "walk_inplace", "run_inplace", "jump", "km_walk_forward_sword", "km_death_forward", "km_wave"]
for c in clips:
    a = eal.load_asset(ad + "A_Knight_" + c)
    if a is None:
        say("%s: MISSING" % c); continue
    L = a.get_play_length(); N = int(round(L * 30.0))
    pts = []
    root0 = None
    for f in range(0, N + 1):
        pose = a.get_anim_pose_at_frame(f, opts)
        w = pose.get_bone_pose("weapon_r", space).translation
        r = pose.get_bone_pose("root", space).translation
        p = pose.get_bone_pose("pelvis", space).translation
        pts.append((w.x, w.y, w.z, p.z, r.x, r.y, r.z))
    spd = []
    for i in range(1, len(pts)):
        d = math.dist(pts[i][:3], pts[i-1][:3]) * 30.0
        spd.append(d)
    peak_i = max(range(len(spd)), key=lambda i: spd[i]) if spd else 0
    # second peak separated by at least 12 frames
    cand = [i for i in range(len(spd)) if abs(i - peak_i) >= 12]
    peak2_i = max(cand, key=lambda i: spd[i]) if cand else -1
    # speed profile in 10 buckets
    B = 10; prof = []
    for b in range(B):
        s0 = int(b * len(spd) / B); s1 = max(s0 + 1, int((b + 1) * len(spd) / B))
        prof.append(int(max(spd[s0:s1])))
    root_move = max(math.dist(pts[i][4:7], pts[0][4:7]) for i in range(len(pts)))
    say("%-24s L=%.2f peak=(f%d t=%.2f v=%.0f) peak2=(f%d t=%.2f v=%.0f) rootMove=%.1fcm prof/0.1L=%s" % (
        c, L, peak_i + 1, (peak_i + 1) / 30.0, spd[peak_i] if spd else 0, peak2_i + 1, (peak2_i + 1) / 30.0, spd[peak2_i] if peak2_i >= 0 else 0, root_move, prof))
say("DONE")
