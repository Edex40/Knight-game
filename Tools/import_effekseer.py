# Imports the Effekseer sample effects (Tools/effekseer_src/<name>/) into /Game/Effekseer/<name>/.
# Textures go to the same relative folder the effect expects (Texture/... or Textures/...), the
# .efkefc file becomes a UEffekseerEffect asset in the folder of the effect.
# Run:
#   UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script=<path>/Tools/import_effekseer.py -unattended -nullrhi -nosplash
import os
import unreal

DEST_ROOT = "/Game/Effekseer"
SRC_ROOT = os.path.join(unreal.Paths.project_dir(), "Tools", "effekseer_src")


def get_effect_factory():
    cls = getattr(unreal, "EffekseerEffectFactory", None)
    if cls is None:
        unreal.log_warning("KF_EFK EffekseerEffectFactory not exposed to Python; relying on automatic factory pick")
        return None
    try:
        return cls()
    except Exception as e:
        unreal.log_warning("KF_EFK EffekseerEffectFactory ctor failed: %s" % e)
        return None


def import_group(files, dest_path, factory=None):
    """Imports files into dest_path. Returns True when every file produced an asset."""
    tasks = []
    for f in files:
        t = unreal.AssetImportTask()
        t.filename = f
        t.destination_path = dest_path
        t.destination_name = os.path.splitext(os.path.basename(f))[0]
        t.replace_existing = True
        t.automated = True
        t.save = True
        if factory is not None:
            t.factory = factory
        tasks.append(t)
    if not tasks:
        return True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    ok = True
    for t in tasks:
        try:
            paths = list(t.get_editor_property("imported_object_paths"))
        except Exception:
            paths = []
        if not paths:
            ok = False
            unreal.log_warning("KF_EFK import failed: %s" % t.filename)
    return ok


def main():
    if not os.path.isdir(SRC_ROOT):
        unreal.log_error("KF_EFK source folder missing: %s" % SRC_ROOT)
        return
    effect_factory = get_effect_factory()
    names = sorted(d for d in os.listdir(SRC_ROOT) if os.path.isdir(os.path.join(SRC_ROOT, d)))
    total = 0
    for name in names:
        folder = os.path.join(SRC_ROOT, name)
        pngs = []
        effects = []
        for root, _dirs, files in os.walk(folder):
            for f in sorted(files):
                if f.lower().endswith(".png"):
                    pngs.append(os.path.join(root, f))
                elif f.lower().endswith(".efkefc") or f.lower().endswith(".efk"):
                    effects.append(os.path.join(root, f))
        tex_ok = True
        # Textures first: one import task per relative sub folder so the layout matches the effect.
        by_sub = {}
        for p in pngs:
            rel = os.path.relpath(os.path.dirname(p), folder).replace("\\", "/")
            sub = "" if rel == "." else rel
            by_sub.setdefault(sub, []).append(p)
        for sub, files in sorted(by_sub.items()):
            dest = "%s/%s" % (DEST_ROOT, name) if not sub else "%s/%s/%s" % (DEST_ROOT, name, sub)
            ok = import_group(files, dest)
            tex_ok = tex_ok and ok
        eff_ok = True
        for e in effects:
            ok = import_group([e], "%s/%s" % (DEST_ROOT, name), effect_factory)
            eff_ok = eff_ok and ok
        paths = []
        for e in effects:
            paths.append("%s/%s/%s" % (DEST_ROOT, name, os.path.splitext(os.path.basename(e))[0]))
        unreal.log("KF_EFK %s textures=%d texture=%s effect=%s path=%s" % (
            name, len(pngs), "ok" if tex_ok else "FAIL", "ok" if eff_ok else "FAIL", ",".join(paths)))
        total += 1
    unreal.log("KF_EFK_DONE folders=%d" % total)


main()
