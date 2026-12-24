"""
fix_materials_59.py - editor-Python content fixer for stock UT4 materials that fail
to compile in the UE 5.9 port (5.9.1 release).

Run it in the editor commandlet on the content tree BEFORE the release cook (see README.md):

    UnrealTournamentEditor-Cmd UnrealTournament.uproject -run=pythonscript \
        -script="<repo>/Tools/ContentFixes/fix_materials_59.py" -nullrhi -unattended -stdout

Options (environment variables, because the commandlet has no argv):
    UT4_FIX_DRY_RUN=1      report what would change, save nothing
    UT4_FIX_REPORT=<path>  also write the log lines to this file (default: <Saved>/Logs/fix_materials_59.log)

What it fixes (all discovered by structure, no GUIDs):

  1. Sampler type.  Any texture-sampling node (TextureSample, TextureSampleParameter2D, ...Cube, TextureObject...)
     in the target materials whose SamplerType is Color while the texture is not sRGB (the 5.9 compiler requires
     "Linear Color" there; message "Sampler type is Color, should be Linear Color for <texture>") is set to
     Linear Color.  Sampled values do not change (the texture is not sRGB, so Color and Linear Color sample alike).
     Targets: M_TubaWater (DM-BioTower water), T_ShockRifle_M users M_ShockRifle_Clean (both copies).

  2. float3/float4.  MF_Pebbles feeds the vector Material Parameter Collection parameter MudColor (float4) straight
     into a Multiply that drives the BaseColor of its "Wet" material attribute.  5.9's BlendMaterialAttributes
     (inside MatLayerBlend_Standard, called from MF_Mud) refuses float3 vs float4 ("Arithmetic between types float3
     and float4 are undefined"), which fails MiddleTerrain (CTF-TitanPass terrain).  The fix inserts a ComponentMask
     (R,G,B) on that one connection, so BaseColor is float3 like every other BaseColor.  The structural rule: in the
     target function, a vector MPC parameter that reaches a MakeMaterialAttributes BaseColor through arithmetic nodes
     gets an RGB mask on the edge leaving the parameter.

Idempotent: a second run finds nothing to change, saves nothing and says so.
"""
import os
import sys
import time

import unreal

MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary

DRY_RUN = os.environ.get("UT4_FIX_DRY_RUN", "") not in ("", "0", "false", "False")

ROOT = "/Game/RestrictedAssets/"

# --- fix 1: sampler type -----------------------------------------------------------------------------------
# Explicit materials, plus directories scanned for Materials (only broken sampler/texture pairs are ever touched,
# so scanning cannot change a material that compiles today).
SAMPLER_MATERIALS = [
    ROOT + "Environments/Tuba/Materials/M_TubaWater",
    ROOT + "Weapons/ShockRifle/Materials/M_ShockRifle_Clean",
    ROOT + "Weapons/ShockRifle/Materials/Materials_Old/M_ShockRifle_Clean",
]
SAMPLER_SCAN_DIRS = [
    ROOT + "Environments/Tuba/Materials",
    ROOT + "Weapons/ShockRifle/Materials",
]

# --- fix 2: float3/float4 ----------------------------------------------------------------------------------
# Material functions in which a float4 vector MPC parameter reaches a BaseColor.
FLOAT4_FUNCTIONS = [
    ROOT + "Environments/Outside/Materials/Ground/MF_Pebbles",
]

# Reported but intentionally not touched (dead/unused, or need missing source textures).
LEFT_ALONE = [
    "M_TaccomPost (SceneColor in a post-process material: not a surface material)",
    "M_FluidSmoke_Unlit (ParticleSubUV without a texture)",
    "M_Invis_Skin_Monster", "M_86D_Robot_*", "M_RobotMetal_TEMP(+_Team)",
    "M_NecrisMale_Body_MASTER_ALT_RK (missing/NULL textures)",
]

_log_lines = []
_visited = set()


def log(msg):
    line = "[fix_materials_59] " + msg
    _log_lines.append(line)
    unreal.log(line)
    print(line)
    sys.stdout.flush()


def _report_path():
    p = os.environ.get("UT4_FIX_REPORT")
    if p:
        return p
    return os.path.join(unreal.Paths.project_saved_dir(), "Logs", "fix_materials_59.log")


def _save(asset, path):
    if DRY_RUN:
        log("  [dry-run] would save %s" % path)
        return True
    if isinstance(asset, unreal.MaterialFunction):
        MEL.update_material_function(asset)
    elif isinstance(asset, unreal.Material):
        try:
            MEL.recompile_material(asset)  # needs a renderer; under -nullrhi the cook recompiles anyway
        except Exception as ex:  # noqa: BLE001
            log("  (recompile skipped: %s)" % str(ex).split(":")[-1].strip()[:80])
    ok = EAL.save_loaded_asset(asset, only_if_is_dirty=False)
    log("  saved %s: %s" % (path, "ok" if ok else "FAILED"))
    return ok


# ----------------------------------------------------------------------------------------------------------
# fix 1
# ----------------------------------------------------------------------------------------------------------
def _sampler_broken(expr):
    """True if expr is a texture node with Color sampler on a non-sRGB texture (a 5.9 compile error)."""
    try:
        tex = expr.get_editor_property("texture")
        st = expr.get_editor_property("sampler_type")
    except Exception:  # noqa: BLE001  (not a texture node)
        return False
    if tex is None or st != unreal.MaterialSamplerType.SAMPLERTYPE_COLOR:
        return False
    try:
        return not tex.get_editor_property("srgb")
    except Exception:  # noqa: BLE001
        return False


def fix_sampler_types(path):
    mat = unreal.load_asset(path)
    if not isinstance(mat, unreal.Material):
        return 0
    real = mat.get_path_name().split(".")[0]  # load_asset follows redirectors (Materials/ -> Materials_Old/)
    if real in _visited:
        return 0
    _visited.add(real)
    path = real
    n = 0
    for e in MEL.get_material_expressions(mat):
        if _sampler_broken(e):
            log("  %s: %s '%s' sampler Color -> LinearColor (texture %s is not sRGB)" % (
                path.rsplit("/", 1)[-1], e.get_class().get_name().replace("MaterialExpression", ""),
                e.get_name(), e.get_editor_property("texture").get_name()))
            if not DRY_RUN:
                e.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
            n += 1
    if n:
        _save(mat, path)
    return n


def run_sampler_fixes():
    paths = list(SAMPLER_MATERIALS)
    for d in SAMPLER_SCAN_DIRS:
        for a in EAL.list_assets(d, recursive=True, include_folder=False):
            p = a.split(".")[0]
            if p not in paths:
                paths.append(p)
    total = 0
    for p in paths:
        if not EAL.does_asset_exist(p):
            log("  missing asset (skipped): %s" % p)
            continue
        total += fix_sampler_types(p)
    return total


# ----------------------------------------------------------------------------------------------------------
# fix 2
# ----------------------------------------------------------------------------------------------------------
def _inputs(func, expr):
    """[(input_name, source_expr)] for the connected inputs of an expression in a material function."""
    srcs = list(MEL.get_inputs_for_material_function_expression(func, expr))
    names = list(MEL.get_material_expression_input_names(expr))
    return [(str(names[i]) if i < len(names) else str(i), s) for i, s in enumerate(srcs) if s]


def _is_vector_param(expr):
    """CollectionParameter / VectorParameter that yields float4."""
    cls = expr.get_class().get_name()
    if cls.endswith("VectorParameter"):
        return True
    if cls.endswith("CollectionParameter"):
        col = expr.get_editor_property("collection")
        if not col:
            return False
        name = str(expr.get_editor_property("parameter_name"))
        return name in [str(p.get_editor_property("parameter_name")) for p in col.get_editor_property("vector_parameters")]
    return False


def _reaches_base_color(func, start, consumers):
    """Does `start` reach a MakeMaterialAttributes BaseColor input via arithmetic (not through a mask/break)?"""
    seen, stack = set(), [start]
    while stack:
        e = stack.pop()
        for c, in_name in consumers.get(e.get_name(), []):
            cls = c.get_class().get_name()
            if cls.endswith("MakeMaterialAttributes"):
                if in_name == "BaseColor":
                    return True
                continue
            if cls.endswith(("ComponentMask", "BreakMaterialAttributes", "FunctionOutput")):
                continue
            if c.get_name() not in seen:
                seen.add(c.get_name())
                stack.append(c)
    return False


def fix_float4_basecolor(path):
    func = unreal.load_asset(path)
    if not isinstance(func, unreal.MaterialFunction):
        log("  not a material function (skipped): %s" % path)
        return 0
    exprs = list(MEL.get_material_function_expressions(func))
    consumers = {}
    for c in exprs:
        for in_name, src in _inputs(func, c):
            consumers.setdefault(src.get_name(), []).append((c, in_name))
    n = 0
    for p in exprs:
        if not _is_vector_param(p):
            continue
        for c, in_name in list(consumers.get(p.get_name(), [])):
            cls = c.get_class().get_name()
            if cls.endswith(("ComponentMask", "MakeMaterialAttributes", "BreakMaterialAttributes", "FunctionOutput")):
                continue
            if not _reaches_base_color(func, c, consumers):
                continue
            pname = str(p.get_editor_property("parameter_name"))
            log("  %s: insert ComponentMask(RGB) between %s '%s' (float4) and %s.%s" % (
                path.rsplit("/", 1)[-1], p.get_class().get_name().replace("MaterialExpression", ""), pname,
                c.get_name().replace("MaterialExpression", ""), in_name))
            n += 1
            if DRY_RUN:
                continue
            x, y = MEL.get_material_expression_node_position(p)
            mask = MEL.create_material_expression_in_function(func, unreal.MaterialExpressionComponentMask, x + 150, y)
            mask.set_editor_property("r", True)
            mask.set_editor_property("g", True)
            mask.set_editor_property("b", True)
            mask.set_editor_property("a", False)
            out_names = list(MEL.get_material_expression_output_names(p))
            ok1 = MEL.connect_material_expressions(p, str(out_names[0]) if out_names else "", mask, "Input")
            ok2 = MEL.connect_material_expressions(mask, "", c, in_name)
            if not (ok1 and ok2):
                raise RuntimeError("could not rewire %s (%s,%s)" % (path, ok1, ok2))
    if n:
        _save(func, path)
    return n


def run_float4_fixes():
    total = 0
    for p in FLOAT4_FUNCTIONS:
        if not EAL.does_asset_exist(p):
            log("  missing asset (skipped): %s" % p)
            continue
        total += fix_float4_basecolor(p)
    return total


# ----------------------------------------------------------------------------------------------------------
def main():
    t0 = time.time()
    log("start%s" % (" (DRY RUN)" if DRY_RUN else ""))
    log("fix 1: sampler type Color -> LinearColor on non-sRGB textures")
    a = run_sampler_fixes()
    log("fix 2: float4 vector parameter feeding BaseColor (MF_Pebbles -> MF_Mud -> MiddleTerrain)")
    b = run_float4_fixes()
    log("left alone (dead/unused or missing source textures):")
    for s in LEFT_ALONE:
        log("  - " + s)
    if a + b == 0:
        log("nothing to change: content already fixed")
    log("done: %d sampler fix(es), %d float4 fix(es)%s in %.1fs" % (a, b, " (not saved: dry run)" if DRY_RUN else "", time.time() - t0))
    try:
        rp = _report_path()
        os.makedirs(os.path.dirname(rp), exist_ok=True)
        with open(rp, "a") as f:
            f.write("\n".join(_log_lines) + "\n")
    except Exception as ex:  # noqa: BLE001
        log("could not write report: %s" % ex)


main()
