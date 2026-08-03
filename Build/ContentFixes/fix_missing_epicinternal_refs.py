# Content repair for ut4-install issues #4 (wall textures -> default material) and
# #19 (Siege monster missing visuals).
#
# Root cause (#4): several environment materials/material-functions reference textures under
# /Game/EpicInternal/* that were never part of the public UT4 content release. With a null
# texture in the graph, HLSL translation fails at cook -> null/invalid shader map baked ->
# runtime falls back to the grey default material. Epic actually relocated most of the
# needed textures into public paths (RestrictedAssets/Materials, .../Desert) without fixing
# the referencing materials, so the repair is to RESTORE the missing packages by duplicating
# the surviving (or closest-equivalent) assets to the exact dead paths, then recompile+resave
# the affected materials so the cook bakes fresh, valid shader maps.
#
# Root cause (#19): SilverSkaarj / SilverSkaarjBoots / Sniper monsters hard-import the gone
# team-skin character-content BP /Game/EpicInternal/Teams/IronSkull/Char_Garog/SkaarjMale01
# (class SkaarjMale01_C); Bobodemon hard-imports the gone skeletal mesh + AnimBP under
# /Game/EpicInternal/PK/BobDemon/. Same restore-at-dead-path strategy: SkaarjMale01 gets the
# surviving SkaarjiCharacterContent BP; bobdemon gets the Skaarji skeletal mesh + the
# UT4_Base_AnimBP (visual substitution - the demon art is permanently gone).
#
# Run headless:
#   UnrealTournamentEditor-Cmd <uproject> -run=pythonscript -script=<this file> \
#       -stdout -unattended -nosplash -nosound
# (Content must be mounted read-write.)
#
# v2 NOTES (2026-08-02 investigation into a "31 FAILURES / everything failed" headless run):
# Every single operation failed on the Windows box - including RESAVE_MF/RESAVE_MAT loads of
# materials that unquestionably exist in the content corpus. That is not a missing-asset
# problem, it is Content not being mounted at all:
#   - This repo commits `Content` as a *git symlink* (see .gitignore: "33GB uncooked content
#     is bind-mounted ... never committed"). On a Windows clone with `core.symlinks=false`
#     (the default unless Developer Mode / admin + explicit config), git checks the symlink
#     out as a literal ~30-byte TEXT FILE containing the POSIX target string (e.g.
#     "/Volumes/UE58Mac/ut4-content/Content") instead of a working reparse point. UE then has
#     no real Content/ directory to mount -> EditorAssetLibrary can't resolve *any* /Game/
#     path, valid or not.
#   - Separately, even the intended real-content landing zone on that box
#     (F:\ut4-content\Content) was found completely empty - the 33GB payload was never synced
#     there. Fixing the symlink/junction alone is not sufficient; the content must actually be
#     present under it.
# The PREFLIGHT check below turns that failure mode into one clear, actionable error instead
# of a wall of 31 confusing per-asset failures. It does NOT fix content provisioning - that is
# an environment/ops step (recreate Content as a real Windows junction pointing at a populated
# copy of the content, e.g. `mklink /J Content F:\ut4-content\Content` after F:\ut4-content
# actually has the payload) that must happen before this script can do anything.

import unreal

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary

# (source_to_duplicate, dead_path_to_restore)
DUPS = [
    # -- issue #4: Anton gradient + rock tiles (relocated by Epic, refs never fixed) --
    ("/Game/RestrictedAssets/Materials/Gradient_4",
     "/Game/EpicInternal/Anton/Gradient"),
    ("/Game/RestrictedAssets/Materials/RockTileTemp_2_Base_Color",
     "/Game/EpicInternal/Anton/RockTileTemp_2_Base_Color"),
    ("/Game/RestrictedAssets/Materials/RockTileTemp_2_Normal",
     "/Game/EpicInternal/Anton/RockTileTemp_2_Normal"),
    ("/Game/RestrictedAssets/Materials/RockTileTemp_3_Base_Color",
     "/Game/EpicInternal/Anton/RockTileTemp_3_Base_Color"),
    ("/Game/RestrictedAssets/Materials/RockTileTemp_3_Normal",
     "/Game/EpicInternal/Anton/RockTileTemp_3_Normal"),
    ("/Game/RestrictedAssets/Environments/Desert/RockTileTemp_Base_Color",
     "/Game/EpicInternal/Anton/RockTileTemp_Base_Color"),
    ("/Game/RestrictedAssets/Environments/Desert/RockTileTemp_Normal",
     "/Game/EpicInternal/Anton/RockTileTemp_Normal"),
    # -- issue #4: MF_SkyAndFog HDR pair (M_SunMesh). _Env is sampled through LongLatToUV
    #    (Texture2D import); _Ref_LDR pairs with the surviving DS360_067_Ref TextureCube. --
    ("/Game/RestrictedAssets/Environments/Skies/T_SuperHighresSky",
     "/Game/EpicInternal/HDR/DS360_067_Env"),
    ("/Game/RestrictedAssets/Environments/Desert/DS360_067_Ref",
     "/Game/EpicInternal/HDR/DS360_067_Ref_LDR"),
    # -- issue #4: container_temp curvature map (watercontainer sibling survives) --
    ("/Game/RestrictedAssets/Environments/Industrial/Containers/watercontainer01_curvature",
     "/Game/RestrictedAssets/Environments/Industrial/Containers/Container1_curvature"),
    # -- bonus: M_Temple_Alien_Master's missing rainbow gradient --
    ("/Game/RestrictedAssets/Materials/Gradient_4",
     "/Game/EpicInternal/Stu/Fort/TempleZoo/T_Gradient_Rainbow_01"),
    # -- issue #19: monster visuals --
    ("/Game/RestrictedAssets/Character/Skaarji/SkaarjiCharacterContent",
     "/Game/EpicInternal/Teams/IronSkull/Char_Garog/SkaarjMale01"),
    ("/Game/RestrictedAssets/Character/Skaarji/skaarji_ut4_SKELMESH",
     "/Game/EpicInternal/PK/BobDemon/bobdemon"),
    ("/Game/RestrictedAssets/Animations/Universal/UT4_Base_AnimBP",
     "/Game/EpicInternal/PK/BobDemon/bobdemon_AnimBP"),
]

# Material functions whose graphs referenced the dead packages; update propagates to users.
RESAVE_MF = [
    "/Game/RestrictedAssets/Environments/Temple/MaterialFunctions/MF_AlienTemple_Sand_01",
    "/Game/RestrictedAssets/Environments/Desert/MF_SkyAndFog",
]

# Materials to recompile + resave (bumps StateId -> invalidates any stale DDC shader map).
RESAVE_MAT = [
    "/Game/RestrictedAssets/Environments/Temple/Materials/M_Temple_Asset_Master",
    "/Game/RestrictedAssets/Environments/Temple/Materials/M_Temple_Alien_Stone_Master",
    "/Game/RestrictedAssets/Environments/Temple/Materials/Decals/M_Temple_AlienGlyph_01",
    "/Game/RestrictedAssets/Environments/Temple/Materials/M_Temple_Alien_Master",
    "/Game/RestrictedAssets/Environments/Temple/Materials/M_Temple_Alien_Stone_04",
    "/Game/RestrictedAssets/Environments/Temple/Materials/M_Temple_Alien_Stone_Floor",
    "/Game/RestrictedAssets/Environments/Temple/Materials/M_Temple_Alien_Stone_Wall_01",
    "/Game/RestrictedAssets/Environments/Fort/Materials/Sand/M_Fort_Sandpile_01",
    "/Game/RestrictedAssets/Environments/Textures/Ground/Scree/M_DesertScreeBright",
    "/Game/RestrictedAssets/Environments/Textures/Ground/Scree/M_DesertScree02",
    "/Game/RestrictedAssets/Environments/Textures/Ground/Sand/M_DesertPebbles03",
    "/Game/RestrictedAssets/Environments/Desert/M_SunMesh",
    "/Game/RestrictedAssets/Environments/Industrial/Containers/container_temp",
    "/Game/RestrictedAssets/Environments/Outside/Materials/Castle_Misc/M_Metal_plate",
]

# A shipped, non-DUPS, non-EpicInternal asset that must always be loadable if Content is
# genuinely mounted. Used purely as a preflight canary - never touched otherwise.
_CANARY_ASSET = "/Game/RestrictedAssets/Materials/M_Basic_Wall"


def _preflight():
    """Fail fast with ONE actionable diagnostic instead of cascading into 31 confusing
    per-asset failures when Content isn't actually mounted/populated (see v2 NOTES above)."""
    content_dir = unreal.Paths.project_content_dir()
    content_dir = unreal.Paths.convert_relative_path_to_full(content_dir)

    # Belt-and-suspenders for -run=pythonscript racing the initial asset-registry scan:
    # block until discovery is done so does_asset_exist/load_asset reflect reality rather
    # than an empty not-yet-populated registry.
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    try:
        registry.wait_for_completion()
    except Exception as e:
        unreal.log_warning("FIXPRE: asset registry wait_for_completion() raised: %s" % e)

    if not EAL.does_asset_exist(_CANARY_ASSET):
        unreal.log_error(
            "FIXPRE ABORT: canary asset '%s' does not resolve - Content is not really "
            "mounted/populated (project_content_dir=%s). This is almost always the git-"
            "symlinked Content/ directory checking out as a literal text file on a Windows "
            "clone with core.symlinks=false, and/or the real content payload not yet synced "
            "onto this machine. Fix the Content mount (real Windows junction to a POPULATED "
            "content copy) before re-running this script - duplicating/resaving cannot work "
            "against an empty content mount." % (_CANARY_ASSET, content_dir)
        )
        return False

    unreal.log("FIXPRE OK: content mounted (canary '%s' resolves, project_content_dir=%s)"
                % (_CANARY_ASSET, content_dir))
    return True


if not _preflight():
    # Abort before touching anything. Raising keeps the non-zero/attention-grabbing signal
    # in the commandlet log without producing a misleading 31-item failure list.
    raise SystemExit(
        "fix_missing_epicinternal_refs.py: aborted at preflight - Content not mounted. "
        "See FIXPRE ABORT log line above."
    )

fails = []

unreal.log("FIXSCRIPT: phase 1 - restore missing packages")
for src, dst in DUPS:
    try:
        if EAL.does_asset_exist(dst):
            unreal.log("FIXDUP skip (exists): " + dst)
            continue
        if not EAL.does_asset_exist(src):
            unreal.log_error("FIXDUP source missing: " + src)
            fails.append(dst)
            continue
        obj = EAL.duplicate_asset(src, dst)
        if obj is None:
            unreal.log_error("FIXDUP duplicate failed: " + dst)
            fails.append(dst)
            continue
        EAL.save_asset(dst, only_if_is_dirty=False)
        unreal.log("FIXDUP OK: %s <- %s (%s)" % (dst, src, obj.get_class().get_name()))
    except Exception as e:
        unreal.log_error("FIXDUP exception for %s: %s" % (dst, e))
        fails.append(dst)

# Sanity: Container1_n was reported suspect - prove it loads.
c1n = EAL.load_asset("/Game/RestrictedAssets/Environments/Industrial/Containers/Container1_n")
if c1n is None:
    unreal.log_error("FIXCHK Container1_n does NOT load - needs a substitute too")
    fails.append("Container1_n")
else:
    unreal.log("FIXCHK Container1_n loads OK (%s)" % c1n.get_class().get_name())

unreal.log("FIXSCRIPT: phase 2 - update material functions")
for path in RESAVE_MF:
    try:
        mf = EAL.load_asset(path)
        if mf is None:
            unreal.log_error("FIXMF load failed: " + path)
            fails.append(path)
            continue
        MEL.update_material_function(mf)
        EAL.save_asset(path, only_if_is_dirty=False)
        unreal.log("FIXMF OK: " + path)
    except Exception as e:
        unreal.log_error("FIXMF exception for %s: %s" % (path, e))
        fails.append(path)

unreal.log("FIXSCRIPT: phase 3 - recompile + resave materials")
for path in RESAVE_MAT:
    try:
        mat = EAL.load_asset(path)
        if mat is None:
            unreal.log_error("FIXMAT load failed: " + path)
            fails.append(path)
            continue
        if path.endswith("M_Metal_plate"):
            # issue #4 sidecar: missing usage flag -> default material in game
            mat.set_editor_property("used_with_static_lighting", True)
            unreal.log("FIXMAT set bUsedWithStaticLighting on M_Metal_plate")
        MEL.recompile_material(mat)
        EAL.save_asset(path, only_if_is_dirty=False)
        unreal.log("FIXMAT OK: " + path)
    except Exception as e:
        unreal.log_error("FIXMAT exception for %s: %s" % (path, e))
        fails.append(path)

if fails:
    unreal.log_error("FIXSCRIPT COMPLETE with %d FAILURES: %s" % (len(fails), fails))
else:
    unreal.log("FIXSCRIPT COMPLETE - all operations succeeded")
