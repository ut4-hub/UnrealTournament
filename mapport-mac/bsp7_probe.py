"""Probe SM_FR_Horus_WIP03_BSP_7: where does NaN enter the cooked bounds?"""
import unreal, os, math
SF = os.environ.get("MAPPORT_STATUS", "/tmp/bsp7_probe.txt")
open(SF, "w").close()
def m(s):
    with open(SF, "a") as f:
        f.write(str(s) + "\n"); f.flush()
    unreal.log("BSP7PROBE: " + str(s))

PKG = os.environ.get("MAPPORT_PROBE_MESH", "/Game/RecoveredMaps/SM_FR_Horus_WIP03_BSP_7")
sm = unreal.load_asset(PKG)
b = sm.get_bounds()
m("bounds origin=%s extent=%s radius=%s" % (b.origin, b.box_extent, b.sphere_radius))
for prop in ("positive_bounds_extension", "negative_bounds_extension"):
    m("%s=%s" % (prop, sm.get_editor_property(prop)))
nsec = sm.get_num_sections(0)
m("sections=%d lods=%d" % (nsec, sm.get_num_lods()))
sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
try:
    bs = sub.get_lod_build_settings(sm, 0)
    m("build_scale=%s recompute_normals=%s gen_lightmap_uvs=%s dfres=%s" % (
        bs.get_editor_property("build_scale3d"),
        bs.get_editor_property("recompute_normals"),
        bs.get_editor_property("generate_lightmap_u_vs"),
        bs.get_editor_property("distance_field_resolution_scale")))
except Exception as ex:
    m("build settings err %r" % ex)
tot = badp = badn = badu = badt = 0
mn = [1e30] * 3; mx = [-1e30] * 3
for si in range(nsec):
    verts, tris, normals, uvs, tangents = \
        unreal.ProceduralMeshLibrary.get_section_from_static_mesh(sm, 0, si)
    for v in verts:
        tot += 1
        vals = (v.x, v.y, v.z)
        if not all(math.isfinite(x) for x in vals):
            badp += 1
        else:
            for k in range(3):
                mn[k] = min(mn[k], vals[k]); mx[k] = max(mx[k], vals[k])
    for n in normals:
        if not all(math.isfinite(x) for x in (n.x, n.y, n.z)):
            badn += 1
    for u in uvs:
        if not all(math.isfinite(x) for x in (u.x, u.y)):
            badu += 1
    for t in tangents:
        tx = t.get_editor_property("tangent_x")
        if not all(math.isfinite(x) for x in (tx.x, tx.y, tx.z)):
            badt += 1
    m("section %d verts=%d tris=%d" % (si, len(verts), len(tris) // 3))
m("verts=%d badpos=%d badnrm=%d baduv=%d badtan=%d" % (tot, badp, badn, badu, badt))
m("posmin=%s posmax=%s" % (mn, mx))
m("done")
