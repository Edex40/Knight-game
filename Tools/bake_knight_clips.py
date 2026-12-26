import unreal
def say(s): unreal.log("KF_BAKE " + str(s))
say("names: " + ",".join(str(n) for n in unreal.KronenfallAnimBuilder.knight_clip_names()))
try:
    say(str(unreal.KronenfallAnimBuilder.bake_knight_clips()))
except Exception as e:
    say("ERR %s" % e)
