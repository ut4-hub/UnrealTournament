"""One-shot FR-Horus_WIP03: give the relocated palm mesh its RECOVERED palm
material (relocated to MatFix) instead of the mossy Temple-master default."""
import unreal, os

SF = os.environ.get("MAPPORT_STATUS", "/tmp/fix_palm.txt")
CREATED_OUT = os.environ.get("MAPPORT_CREATED_OUT", "")
open(SF, "w").close()
def m(s):
    with open(SF, "a") as f:
        f.write(str(s) + "\n"); f.flush()
    unreal.log("FIXPALM: " + str(s))

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
MATFIX = "/Game/RecoveredMaps/MatFix"
created = []

def reloc(pkg):
    dst = MATFIX + "/" + pkg.rsplit("/", 1)[-1]
    if not EAL.does_asset_exist(dst):
        if not EAL.duplicate_asset(pkg, dst):
            m("FAIL duplicate %s" % pkg); return None
        created.append(dst)
        m("relocated %s -> %s" % (pkg, dst))
    return dst

mat = reloc("/Game/Maps/DM-Rust/Assets/Materials/M_PalmTree")
assert mat
mic = unreal.load_asset(mat)
for tp in list(mic.get_editor_property("texture_parameter_values")):
    tex = tp.get_editor_property("parameter_value")
    if tex is None:
        continue
    tpkg = tex.get_path_name().split(".")[0]
    if tpkg.startswith("/Game/Maps/"):
        nd = reloc(tpkg)
        if nd:
            pname = tp.get_editor_property("parameter_info").get_editor_property("name")
            MEL.set_material_instance_texture_parameter_value(mic, pname, unreal.load_asset(nd))
            m("param %s -> %s" % (pname, nd))
EAL.save_asset(mat)

sm = unreal.load_asset(MATFIX + "/SM_PalmTree_01")
slots = list(sm.get_editor_property("static_materials"))
new = [unreal.StaticMaterial(material_interface=mic,
                             material_slot_name=s.get_editor_property("material_slot_name"))
       for s in slots]
sm.set_editor_property("static_materials", new)
EAL.save_asset(MATFIX + "/SM_PalmTree_01")
m("palm mesh slots -> %s (%d)" % (mat, len(new)))
if CREATED_OUT and created:
    with open(CREATED_OUT, "a") as f:
        f.write("\n".join(created) + "\n")
m("done")
