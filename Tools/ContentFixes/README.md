# Content fixes for the UE 5.9 port

## fix_materials_59.py

Editor-Python fixer for stock UT4 materials that fail to compile in the 5.9 cook ("Failed to compile Material for
platform SF_VULKAN_SM5/SM6, Default Material will be used in game"). It is deterministic and idempotent: it finds nodes
by structure and name (no GUIDs), logs every change, saves only packages it changed, and a second run changes nothing.

### What it fixes

| Failing material (map)                              | Cause (5.9 compile error)                                                                                         | Change |
|-----------------------------------------------------|-------------------------------------------------------------------------------------------------------------------|--------|
| `MiddleTerrain` (CTF-TitanPass terrain)             | `(Function MF_Mud\|MatLayerBlend_Standard) (Node BlendMaterialAttributes) Arithmetic between types float3 and float4` | In `MF_Pebbles`, the vector MPC parameter `MudColor` (float4) multiplies a texture channel straight into the BaseColor of the "Wet" attribute. The script inserts one ComponentMask (R,G,B) on that edge. BaseColor is float3 like in the other layers, so the engine's BlendMaterialAttributes in MF_Mud's `MatLayerBlend_Standard` call compiles. Same rendering as before (the dropped alpha was never used for BaseColor). |
| `M_TubaWater` (DM-BioTower water)                    | `(Node TextureSampleParameterCube) Sampler type is Color, should be Linear Color for Overcast02_HDR3`           | SamplerType Color -> Linear Color on that node. |
| `M_ShockRifle_Clean` (`Materials_Old`)              | `(Node TextureSampleParameter2D) Sampler type is Color, should be Linear Color for T_ShockRifle_M`              | Same one-liner on its two TextureSampleParameter2D nodes. This clears that error, but the material still fails for a second, unrelated reason (`TextureObjectParameter ... Requires valid texture` in `ML_Paint_MASTER`: NULL textures), so it keeps the default material. It is a legacy `Materials_Old` asset and is left at that. |

The sampler rule is generic: any texture node with SamplerType Color whose texture is not sRGB becomes Linear Color
(values sampled do not change, since the texture is not sRGB). It runs over the three materials above and over the
`Environments/Tuba/Materials` and `Weapons/ShockRifle/Materials` folders, so siblings with the same defect are fixed too
(M_TubaWater_02, M_TubaWatersurfLow, M_PDO_Sand, M_ShockRifle). Materials that compile today are never touched.

### Deliberately left alone

Dead or unused, or they need source textures that do not exist in the stock content. The script only lists them:
`M_TaccomPost` (SceneColor in a post-process material), `M_FluidSmoke_Unlit` (ParticleSubUV without a texture),
`M_Invis_Skin_Monster`, `M_86D_Robot_*`, `M_RobotMetal_TEMP` (+`_Team`), `M_NecrisMale_Body_MASTER_ALT_RK`, and
`M_ShockRifle_Clean` (`Materials_Old`) for its remaining NULL-texture error.

### How a release cook runs it

Run it once on the content tree before cooking, in the same editor image/engine as the cook. It modifies the base-pak
content (7 packages), so on a release it is part of the base pak republish for all three OSes. Never run it on a shared
content tree that other jobs are reading; use the release build's own tree.

```sh
# from the engine root; paths are the cook host's
./UnrealTournament/Binaries/Linux/UnrealTournamentEditor-Cmd \
    /path/to/UnrealTournament/UnrealTournament.uproject \
    -run=pythonscript -script="/path/to/UnrealTournament/Tools/ContentFixes/fix_materials_59.py" \
    -EnablePlugins=PythonScriptPlugin,EditorScriptingUtilities \
    -nullrhi -unattended -nopause -nosplash -nocrashreports -stdout \
    -SharedDataCachePath=<ddc dir>
```

Then run the normal cook (`-run=Cook -TargetPlatform=...`). Options (environment variables):

* `UT4_FIX_DRY_RUN=1` lists what would change and saves nothing.
* `UT4_FIX_REPORT=<file>` appends the log to this file. Default: `<project>/Saved/Logs/fix_materials_59.log`. (Python
  `print`/`unreal.log` output is not echoed to the editor log in the commandlet on this build, so read this file.)

Expected output of the first run: `done: 8 sampler fix(es), 1 float4 fix(es)` followed by 7 `saved ... ok` lines. A
second run prints `nothing to change: content already fixed` and saves nothing, so it is safe to leave in the cook
pipeline. `-nullrhi` skips the material recompile in the script (no renderer); the cook recompiles them anyway.

### Verifying

After the fix, a cook of `CTF-TitanPass` and `DM-BioTower` should log no `Failed to compile Material` for `MiddleTerrain`
or `M_TubaWater`:

```sh
grep -c "Failed to compile Material" cook.log
grep "Failed to compile Material" cook.log | sed 's/.*Materials\/\|Content\///; s/\.uasset.*//' | sort -u
```
