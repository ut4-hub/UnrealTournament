"""Save the palm textures that fix_palm duplicated but never saved to disk."""
import unreal, os
SF = os.environ.get("MAPPORT_STATUS", "/tmp/fix_palm2.txt")
open(SF, "w").close()
def m(s):
    with open(SF, "a") as f:
        f.write(str(s) + "\n"); f.flush()
    unreal.log("FIXPALM2: " + str(s))
EAL = unreal.EditorAssetLibrary
for src, dst in [
    ("/Game/Maps/DM-Rust/Assets/Texture/T_PalmTree_D", "/Game/RecoveredMaps/MatFix/T_PalmTree_D"),
    ("/Game/Maps/DM-Rust/Assets/Texture/T_BigNormal_N", "/Game/RecoveredMaps/MatFix/T_BigNormal_N"),
]:
    if EAL.does_asset_exist(dst):
        ok = EAL.save_asset(dst)
        m("exists %s save=%s" % (dst, ok)); continue
    if not EAL.duplicate_asset(src, dst):
        m("FAIL duplicate %s" % src); continue
    ok = EAL.save_asset(dst)
    m("dup+save %s ok=%s" % (dst, ok))
# sanity: M_PalmTree must resolve its params now
mic = unreal.load_asset("/Game/RecoveredMaps/MatFix/M_PalmTree")
for tp in mic.get_editor_property("texture_parameter_values"):
    tex = tp.get_editor_property("parameter_value")
    m("param %s -> %s" % (tp.get_editor_property("parameter_info").get_editor_property("name"),
                          tex.get_path_name() if tex else None))
m("done")
