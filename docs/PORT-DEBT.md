# Port debt ledger

**MILESTONE 2026-07-19: UnrealTournamentServer compiles (0 errors) and LINKS.**
Census log: census32.log. Editor target build in progress.

Smoke test (docker, content bind-mounted): binary boots, engine initializes,
then SIGSEGV loading the 4.15-era uncooked UT-Entry package
(FPackageFileSummary / FEngineVersion read past buffer). Uncooked 4.15 assets
must go through the editor upgrade path before runtime targets can use them.

Grep tag: `UE5-PORT-DEFERRED`. Anything that COMPILES but is wrong at runtime
goes here. The census loop cannot see these — that is the whole point.

## 1. `tearoff` — TearOff() is net-mode gated. **RESOLVED 2026-07-19.**

`AActor::TearOff()` (Actor.cpp:3345) only sets `bTearOff` on ListenServer or
DedicatedServer. The 4.15 code wrote `bTearOff = true` directly, which worked in
every net mode. UT4 reads `GetTearOff()` in **41 places** as a death/destroyed
flag — `AUTCharacter::IsDead()` is literally `GetTearOff() || IsPendingKillPending()`.

Consequence: in **standalone** (the G6 completion bar) and on clients, characters
never register as dead. Feign-death, corpse handling, `CanPickupObject`, ragdoll
gating and bot target selection all key off it.

`bTearOff` is private with no public unconditional setter (only a `friend
UE::Net::FTearOffSetter`). **Needs a UT-side replicated flag, not a substitution.**
Sites: UTCharacter.cpp:1691, UTProjectile.cpp:978, UTRemoteRedeemer.cpp:276/353,
UTProj_WeaponScreen.cpp:120.

**Resolution:** `UUTGameplayStatics::ForceTearOff(AActor*)` (UTGameplayStatics.cpp).
Calls the engine `TearOff()` first — on listen/dedicated servers that sets the flag
and fires `NotifyActorTearOff` on every net driver (Actor.cpp:3345). If the gate
refused (standalone), it writes `bTearOff` through the property system —
legitimate because it is `UPROPERTY(Replicated)` (Actor.h:367) — and calls
`UNetPushModelHelpers::MarkPropertyDirty` for demo-driver coherence. An
`ensureMsgf` trips loudly if a future engine drops the UPROPERTY. All 5 write
sites converted; all 41 `GetTearOff()` read sites untouched by design.

## 2. `movementbase` — AUTCharacter::SetBase is dead. **RESOLVED 2026-07-19.**

5.8 routes base changes through the `FMovementBaseInterfaceData*` overload; the
`UPrimitiveComponent*` form UT4 overrides is a deprecated forwarder the engine
never calls. Lifts and elevators break silently.

## 3. `movementbase` — ClientAdjustPosition_Implementation is dead. **RESOLVED 2026-07-19.**

Same cause. Client-side movement correction silently stops arriving; manifests as
desync, not as an error. Tagged at UTCharacterMovement.h:705.

**Resolution (2 and 3):** both overrides migrated to the `FMovementBaseInterfaceData*`
signatures the engine actually dispatches to (UCharacterMovementComponent::SetBase
CharacterMovementComponent.cpp:2424/2445; correction dispatch 11019/11477/11566).
`using ACharacter::SetBase;` keeps the UPrimitiveComponent* forwarder callable on
AUTCharacter*. ClientNoBaseAdjustPosition_Implementation migrated off deprecated
GetMovementBase(), and its `SetBase(NULL)` ambiguity resolved with the engine
static_cast idiom (CharacterMovementComponent.cpp:2472). Remaining UT-internal
RPC plumbing (ProcessServerMove / UTServerMoveHandleClientError) still uses the
deprecated UPrimitiveComponent MovementBaseUtility overloads — deprecated but
functional; churn only, not silent failure.

## `replay-checkpoint` — UT checkpoint-timing polish dropped. Tagged in UTDemoNetDriver.h.

4.15 overrode UDemoNetDriver::ShouldSaveCheckpoint() to defer replay checkpoint
saves while the local player was alive and mid-action (hitch avoidance) and force
them at intermission/death. 5.8 moved the policy into non-virtual
FReplayHelper::ShouldSaveCheckpoint (ReplayHelper.h:102, called at
DemoNetDriver.cpp:1776) with no delegate or virtual seam. Engine cadence
(`demo.CheckpointUploadDelayInSeconds`, default-driven) now applies. Cost: possible
hitches at checkpoint time mid-fight in replays; no gameplay impact. Revisit only
if replay UX matters.

## Build-infra incident 2026-07-19: 5h15m clang wedge on Module.UnrealTournamentEditor.gen.cpp

clang 20.1.8 spun at 99.7% CPU, flat 0.8GB RSS, for 5h15m on the 7-line unity
gen blob for UnrealTournamentEditor. Killed; hand-recompiled from its .rsp
afterwards: **7.4 seconds** (then a stale-generated-header error, separately
explained). Not reproducible with current inputs.

Root-cause hypothesis (high confidence): source files were being rewritten
in-place (truncate+write) by port scripts WHILE the build ran; other TUs in the
same window emitted "null character ignored" on files that are byte-clean on
disk now - i.e. compilers read zero pages of torn files. A torn header feeding
the lexer garbage fits tiny-input/flat-memory/unbounded-time exactly.

Mitigations: (1) never edit sources while a build is running (now policy),
(2) port scripts should write-to-temp+rename if concurrent editing is ever
needed again. Unity stays ON for the module; revisit only if a wedge recurs on
a quiescent tree.

## `modular-export` — UT subclasses of non-exported engine classes. Editor-only failures.

Monolithic targets (game/server) compile every module into one binary, so a
missing `*_API` export macro on an engine base class costs nothing. The MODULAR
editor target links each module as a .so, and symbols of non-exported bases
cannot cross the boundary. Two instances so far:
- Compat/Party*.h stubs declared PARTY_API (macro from a deleted module) — fixed,
  now UNREALTOURNAMENT_API.
- UTReplayStreamer subclasses FHttpNetworkReplayStreamer
  (HttpNetworkReplayStreaming.h:215, no export macro). **Excluded from editor
  builds** in UnrealTournament.Build.cs; replays still work in game/server
  targets. Proper fix: reimplement on INetworkReplayStreamer (exported) instead
  of the concrete HTTP streamer.

### modular-export round 2 (editor link, census11)

Six undefined symbols at editor link, all UT uses of engine symbols that
monolithic targets resolved for free. Zero engine files patched:
- FUniqueNetIdWrapper::ToString / FNetPropertyConditionManager::* were exported
  all along (COREONLINE_API/NETCORE_API) - the module just never linked
  CoreOnline/NetCore. Added as dependencies.
- FPlayerMuteList::IsPlayerMuted is unexported; routed through the exported
  APlayerController::IsPlayerMuted wrapper (PlayerController.h:1008).
- FEditorBuildUtils::bBuildingNavigationFromUserRequest is an unexported static
  read via an inline getter (EditorBuildUtils.h:202). The 4.27 port patched the
  engine for this; 5.8 stays clean: editor RebuildAll now assumes
  user-requested (GIsEditor), automatic dirty-rebuild detection in Tick loses
  the user-request distinction (minor editor-only behavior).
- UTextureRenderTarget2D::CalcTextureMemorySizeEnum is unexported but needed by
  UUTCanvasRenderTarget2D's vtable; replaced with a 4-bytes/pixel approximation
  (stat display only).

## Editor bring-up (M1/M2) - 2026-07-19

**M1 DONE:** UnrealTournamentEditor compiles (every TU, including the ~48k-line
Slate tail and both editor modules) and LINKS. Engine delta still ZERO.

**M2 DONE (with caveat):** the editor opens - full UE 5.8 UI, UT project loaded,
viewport rendering, PIE controls present. Screenshot captured. Caveat: this was
under gdb; without a debugger startup still aborts on one assert (below).

Environment fixes (config, not code):
- `r.WarnOfBadDrivers=0` - RADV 23.2.1 is deny-listed and the modal prompt blocks
  startup. This is the suppression the engine itself names (DynamicRHI.cpp:164).
  `-unattended` is NOT equivalent: it also sets FApp::IsUnattended(), which makes
  the same code path exit early - observed as the editor quitting instantly.
- `r.Vulkan.AllowDynamicRendering=0` - RADV 23.2.1 does not provide
  vkCmdBeginRendering; FVulkanCommandBuffer::BeginDynamicRendering
  (VulkanCommandBuffer.cpp:181) jumps through a null pointer and kills the RHI
  thread. NOTE: setting this in [SystemSettings] logs "deferred - dummy variable
  created" because VulkanRHI registers the CVar later; it needs a mechanism that
  applies after module load. Real fix is Mesa >= 25 on the box.
- `HttpConnectionTimeout` 0 -> 30 - UT used 0 for "no timeout"; 5.8 hard-asserts
  `check(HttpConnectionTimeout > 0)` (CurlHttp.cpp:1048), fatal on first request.
- `r.TranslucencyLightingVolumeDim` -> `r.TranslucencyLightingVolume.Dim` (5.7
  rename) - was firing a deprecation ensure on every startup.

Code fixes:
- UUTGameUserSettings: four `FindConsoleVariable` results were dereferenced
  unchecked. `r.PostProcessAAQuality` does not resolve when UT applies settings
  (renderer CVars register later) -> null deref, the first hard editor crash.
- UUTUnrealEdEngine::Init console sweep now skips deprecated CVar shadow objects
  via IsShadowObject()/IsDeprecated() (IConsoleManager.h:539/553) - APIs that did
  not exist in 4.15.
- UT_LOADMAP_DEFINITION and AUTWorldSettings::GetWorldSettings now use the
  unchecked `GetWorldSettings(false, false)`.

### `worldsettings-checked` - editor-startup assert. **RESOLVED 2026-07-20.**

The new ue58-editor:mesa image produced a full symbolized callstack without gdb:
the offender was `AddLevelSummaryAssetTags` (UnrealTournament.cpp:59), the
FWorldDelegates::GetAssetTagsWithContext static delegate. The Content Browser
tag cache (FAssetPropertyTagCache::TryCacheClass, AssetPropertyTagCache.cpp:98)
invokes GetAssetRegistryTags on the UWorld **CDO** (/Script/Engine.Default__World),
which has no PersistentLevel. In 4.15 the delegate never saw CDOs. Fixed that one
caller with unchecked `GetWorldSettings(false, false)` + the existing null check.
The other 76 checked call sites remain untouched by design. No sweep.

### M2 caveat retired 2026-07-20 - editor opens WITHOUT gdb

Root cause of the whole driver saga: the old container image was Ubuntu 22.04
with Mesa/RADV 23.2.1 - the HOST driver (Mesa 25.2.3) was never the problem.
New image `ue58-editor:mesa` (Ubuntu 24.04 + kisak-mesa PPA) ships
mesa-vulkan-drivers 26.1.5. On it, with the worldsettings fix above, the editor
starts clean in ~15s: no gdb, no crash, no driver prompt.

Both driver workarounds retired from DefaultEngine.ini [SystemSettings]:
- `r.WarnOfBadDrivers=0` - RADV 26.1.5 passes the denylist check honestly.
- `r.Vulkan.AllowDynamicRendering=0` - was never applying anyway (deferred dummy
  CVar); the successful runs used dynamic rendering on the new driver.
Also renamed 4x `r.TranslucencyVolumeBlur` -> `r.TranslucencyLightingVolume.Blur`
in DefaultScalability.ini (5.7 rename; was a handled ensure on every startup).

## Unverified-edit categories (no compiler has read these)

- ~18 files under `#if !UE_SERVER` edited by sweep, never compiled — the client
  target has never been built.
- Anything under `WITH_EDITOR`, and both editor modules.
- ~~Every engine call substituted for a raw member write whose 5.8 body was not
  read.~~ **Audit completed 2026-07-19 — see next section.**

## Desk audit of engine-call substitutions (2026-07-19)

Method: read the 5.8 body in `ue58-src`, grep every port call site, compare with
the 4.15 original. Verdicts:

| Engine call | 5.8 body | Sites | Verdict |
|---|---|---|---|
| `AActor::TearOff()` | net-mode gated, NotifyActorTearOff (Actor.cpp:3345) | 5 | **BROKEN in standalone — fixed, see section 1** |
| `MarkComponentsAsGarbage(bool)` | virtual (Actor.h:3291); OnComponentDestroyed + MarkAsGarbage, same shape as 4.15 MarkComponentsAsPendingKill | 1 override (UTWeaponAttachment.h:179), signature matches, calls Super | OK |
| `SetReplicatingMovement` | raw write + MARK_PROPERTY_DIRTY (Actor.cpp) | 0 yet; 11 raw `bReplicateMovement =` ctor writes still to port | safe substitution when census reaches them |
| `APlayerState::SetScore/SetIsInactive/SetIsSpectator/SetIsOnlyASpectator` | raw write + dirty-mark, no conditionals (PlayerState.cpp) | 7/2/0/3 | OK — faithful |
| `AWorldSettings::SetPauserPlayerState` | inline virtual raw write (WorldSettings.h:936) | 4 | OK — faithful to 4.15 `Pauser =` |
| `AActor::SetInstigator` | raw write + dirty-mark | 5 | OK |
| `SetRelativeRotation_Direct` / `SetRelativeScale3D_Direct` | raw field write, **no UpdateComponentToWorld** (SceneComponent.h) | 10 | OK — every site was a raw `RelativeRotation/Scale3D =` write in 4.15; where 4.15 relied on a later transform update the port preserves it (e.g. UTCarriedObject.cpp OnRep attach block keeps the explicit `UpdateComponentToWorld()`) |
| raw `RelativeLocation =` upgraded to full `SetRelativeLocation` | MoveComponent, sweep=false, overlap update | UTDroppedAmmoBox.h:22 (ctor), UTProjectile.cpp:143/157/501/506 (no-collision visual comp) | OK — no semantic change; UTCarriedObject.cpp:1055 switched to `_Direct` to exactly match 4.15 |
| `GetReplicatedMovement_Mutable()` | marks ReplicatedMovement dirty on every call (Actor.cpp:6963); unlike `SetReplicatedMovement` it does NOT call `UpdateReplicatePhysicsCondition()` on bRepPhysics change (Actor.cpp:6969) | 12 | 2 reader sites fixed to const `GetReplicatedMovement()`; bRepPhysics writes tagged `UE5-PORT-DEFERRED(repphysics)` — benign while these actors never simulate physics |

## `repphysics` — bRepPhysics writes skip UpdateReplicatePhysicsCondition. Benign, tagged.

`AUTCarriedObject::GatherCurrentMovement` and `AUTProjectile::OnRep_UTProjReplicatedMovement`
force `bRepPhysics = false` through `GetReplicatedMovement_Mutable()`. If either actor ever
gains a physics-simulating root, the replicate-physics custom condition will go stale on the
server. Tagged at both sites.

## M3 attempt 2026-07-20 - DM-Outpost23 loads and renders; editor then freezes

**What works.** With the content tree bind-mounted, the editor loads
`/Game/RestrictedAssets/Maps/DM-Outpost23` from the command line: **5832 actors**
in the Outliner, level geometry, lighting, character meshes and team colors all
render in the perspective viewport. Screenshots captured. Zero asserts, zero
fatals, no crash. The 4.15 package format is read by the 5.8 editor without a
conversion pass. Example_Map loads the same way.

Load errors are few and benign so far:
- Example_Map: 16 load errors, all `CreateExport: Failed to load Outer` for
  `MatineeActor_0` / `InterpData_0` - the expected Matinee casualty. The map
  loads without them.
- DM-Outpost23: **3** load errors (M_86D_Robot_* materials referencing
  /Game/EpicInternal/ textures that were never shipped in the extracted content).

### OPEN: `occlusion-query-deadlock` - render thread hangs on RADV

After the map loads, the editor stops advancing: log stops, viewport stops
repainting, main thread parks in a futex. gdb (attach with symbols) shows the
render thread deadlocked:

    RenderThread 0
      FGPUOcclusionSerial::AddPrimitives          SceneVisibility.cpp:3507
      FGPUOcclusionPacket::OcclusionCullPrimitive
      RHIGetRenderQueryResult(..., bWait=true)    DynamicRHI.h:1210
      FVulkanDynamicRHI::RHIGetRenderQueryResult  VulkanQuery.cpp:262
      FTaskBase::WaitWithNamedThreadsSupport      TaskPrivate.cpp:242   <- never returns

A blocking wait on a Vulkan occlusion query result that never completes on RADV
26.1.5 / Radeon 680M. Not a UT code path - this is engine renderer code, and
`r.HZBOcclusion=0` (which forces the hardware-query path over HZB) is the
**engine's own default** in BaseDeviceProfiles.ini:352, not a UT deviation. So
this is an engine/driver interaction, not port debt in the strict sense, but it
blocks M4.

Launching with `-ExecCmds="r.AllowOcclusionQueries 0"` gets visibly further -
materials resolve, characters render correctly team-colored red/blue, the
"Sky Light waiting on Shaders" banner clears, and the window still repaints on
resize minutes after the log goes quiet - but it still stalls. Note the ExecCmd
applies only after engine init, so occlusion queries are live during load;
setting it in [SystemSettings] instead is the next thing to try, then
`r.HZBOcclusion=1`.

Confounder to rule out first: this box is compiling ~23k assets for the first
time (last HUD read "Preparing Textures (710) / Animation Sequences (852) /
Static Meshes (111)") on a 6800U iGPU with no shared DDC. Some of the apparent
freeze is genuine work. The occlusion backtrace is real and independent of that,
but the two need separating before concluding.

**M4 (PIE a match) not reached.** Input automation now available on the box for
the next session: `wtype` and `xdotool` installed via nix profile;
`hyprctl dispatch focuswindow/fullscreen` works for window management. Slate
windows ignore WM close requests - move them offscreen with
`hyprctl dispatch movewindowpixel` instead.

### `occlusion-query-deadlock` update, same day - CVar applied properly, stall moved

Setting `r.AllowOcclusionQueries=0` in `[SystemSettings]` (not `-ExecCmds`, which
lands after engine init and so leaves queries live through the whole load) is a
clear improvement and is now committed to DefaultEngine.ini:

- Confirmed applied: `LogConfig: Set CVar [[r.AllowOcclusionQueries:0]]`.
- The editor then ran **continuously for minutes** with the map loaded - frame
  counter advancing in the log, successive screenshots differing.
- **DM-Outpost23 renders fully**: red/blue team characters with correct PBR
  materials, level signage and decals, the UT lineup marker, FlakAmmoPickup /
  LinkAmmoPickup actors listed in the Outliner, 5832 actors, "All Saved".
  This is the M3 screenshot.

It still eventually stalls, but in a **different place**. gdb (symbolized) on the
stalled process:

    RHIThread
      FVulkanContextCommon::FlushCommands        VulkanContext.cpp:153
      FBaseGraphTask::Wait                       TaskGraphInterfaces.h:576
      FTaskBase::WaitWithNamedThreadsSupport     TaskPrivate.cpp:242   <- parked

So the wait moved from "occlusion query result" to "command buffer flush" - both
are waits on GPU completion. Render thread and main thread park behind it.

**Do not call this a deadlock yet.** Evidence against:
- `journalctl -k` shows **no amdgpu resets, ring timeouts or GPU faults** over
  the whole session. A wedged GPU would normally log one.
- The viewport HUD at the last live frame read "LIGHTING NEEDS TO BE REBUILT
  (10309 unbuilt objects)" alongside thousands of assets still compiling, on a
  Radeon 680M iGPU with a cold DDC. Enormous genuine GPU work is in flight.

The honest reading is one of: (a) a real fence/submission deadlock in the 5.8
Vulkan RHI on RADV, or (b) the iGPU is simply saturated and progress is
pathological rather than stopped. Separating them is the first job next session.
Cheapest discriminators, in order:
1. Let one run sit for an hour untouched and diff frame counters - slowness
   shows progress, deadlock does not.
2. Warm the DDC first (`-run=DerivedDataCache -fill`) so the load is not
   competing with the compile.
3. Build lighting, or load a smaller map (DM-Chill) to cut GPU load, and see if
   the stall point moves with scene complexity - it should if this is (b).
4. Only then suspect the RHI.

**M4 (PIE a match) still not reached** - PIE could not be started while the
editor was in a stalled window. Both `xdotool key alt+p` and a direct click on
the toolbar Play button were delivered (X focus confirmed) with no effect.

## landscape-splines — DM-Underland excluded from cook

**Status:** DEFERRED (2026-07-20)

`ULandscapeSplineSegment::ForeignWorlds` (a SoftObjectProperty) cannot be
deserialized from 4.15-era packages by the 5.8 loader:

    LogClass: Error: Failed loading tagged SoftObjectProperty
      /Script/Landscape.LandscapeSplineSegment:ForeignWorlds.ForeignWorlds.
      Read 4B, expected 0B. Package: /Game/RestrictedAssets/Maps/DM-Underland

This trips `check(Tag.Size == Loaded)` at CoreUObject/Private/UObject/Class.cpp:1930
and SIGSEGVs the cook commandlet. It is an ENGINE property, not UT4 code — the
property was deprecated between 4.15 and 5.8 and 5.8 ships no upgrade path for
the old on-disk form.

**Scope:** 4 maps contain LandscapeSplineSegment — DM-Underland (shipping) plus
WIP/FR-Fort, WIP/FR-Loh, Test/FR-Loh_asdf (not shipping). Every other map is clean.

**Workaround in place:** cook an explicit `-Map=` list of the 5 clean playable maps
plus UT-Entry, rather than `-CookAll`. One bad property in one map was aborting the
entire cook.

**Proper fix (untried, in rough order of preference):**
 1. Load DM-Underland in the editor and resave it — the editors deprecation path
## landscape-splines — DM-Underland excluded from cook

**Status:** DEFERRED (2026-07-20)

`ULandscapeSplineSegment::ForeignWorlds` (a SoftObjectProperty) cannot be
deserialized from 4.15-era packages by the 5.8 loader:

    LogClass: Error: Failed loading tagged SoftObjectProperty
      /Script/Landscape.LandscapeSplineSegment:ForeignWorlds.ForeignWorlds.
      Read 4B, expected 0B. Package: /Game/RestrictedAssets/Maps/DM-Underland

This trips `check(Tag.Size == Loaded)` at CoreUObject/Private/UObject/Class.cpp:1930
and SIGSEGVs the cook commandlet. It is an ENGINE property, not UT4 code — the
property was deprecated between 4.15 and 5.8 and 5.8 ships no upgrade path for
the old on-disk form.

**Scope:** 4 maps contain LandscapeSplineSegment — DM-Underland (shipping) plus
WIP/FR-Fort, WIP/FR-Loh, Test/FR-Loh_asdf (not shipping). Every other map is clean.

**Workaround in place:** cook an explicit `-Map=` list of the 5 clean playable maps
plus UT-Entry, rather than `-CookAll`. One bad property in one map was aborting the
entire cook.

**Proper fix (untried, in rough order of preference):**
 1. Load DM-Underland in the editor and resave it — the editor deprecation path
    may differ from the one the cooker takes. Cheapest to test; verify, do not assume.
 2. Add a CoreRedirect to drop the property on load.
 3. Patch the Landscape load path to tolerate the legacy size.

Do NOT "fix" this by relaxing the Class.cpp assert globally — that assert guards
every tagged property in the engine, and trading it away to recover one map would
convert future serialization mismatches into silent data corruption.

## gameplayabilities-plugin — module linked, plugin never enabled (RESOLVED)

**Status:** RESOLVED (2026-07-20)

The staged client SIGSEGVd during `FEngineLoop::PreInitPostStartupScreen`, long
before any rendering. gdb backtrace:

    #0 FNativeGameplayTag::ValidateTagRegistration()      <- SIGSEGV
    #1   this = StaticTag_GameplayCue    (native tag owned by GameplayAbilities)
    #2 FNativeGameplayTag::GetGameplayTagTableRow
    #3 UGameplayTagsManager::ConstructGameplayTagTree   (GameplayTagsManager.cpp:645)
    #4 UGameplayTagsManager::InitializeManager          (line 1211)
    #5 UGameplayTagsManager::Get()
    #6 FGameplayTag::ImportTextItem     <- importing a tag out of INI config
    ...
    #24 UClass::CreateDefaultObject

`Source/BlueprintContext/BlueprintContext.Build.cs:48` depends on the
GameplayAbilities MODULE, but the plugin was never listed in
`UnrealTournament.uproject` (only 6 plugins were, none of them this one).

UE 4.15 tolerated depending on a plugin module without enabling the plugin. In a
MONOLITHIC build the linker resolves `StaticTag_GameplayCue` regardless, so it
builds and links clean — but UE5 validates the module->plugin mapping when
registering native gameplay tags, finds no descriptor, and dereferences null.

The preceding handled ensure said so explicitly and was the tell:

    Unable to find information about module 'GameplayAbilities' in plugin
    'GameplayAbilities'   [NativeGameplayTags.cpp:122]

**Fix:** added `{"Name": "GameplayAbilities", "Enabled": true}` to the .uproject
Plugins array. Client relinked clean in 103s.

**Lesson worth keeping:** the crash log showed 63x "Loading a material resource
None with an invalid ShaderMap!" and 75 materials failing to compile immediately
before the SIGSEGV, which made materials look like the obvious culprit. They were
not — they are a real but SEPARATE bug (see below). The proximate log noise was
not the cause. Getting an actual symbolicated backtrace took ~10 minutes and
saved hours of editing materials that would not have fixed the crash. Do not
infer a crash cause from whatever was logged last.

## content-mount — the cook was cooking an empty folder (RESOLVED)

**Status:** RESOLVED (2026-07-20)

`UnrealTournament/Content` is a SYMLINK on the host to the extracted community
content. The container bind-mounted the symlink TARGET path, but the symlink
still dangled inside the container, so `Content/` appeared empty. The cook
"succeeded" while cooking nothing but engine fonts, and every downstream
"missing asset" error was a symptom of this, not of absent content.

**Fix:** mount the content directly ONTO the Content path rather than relying on
symlink resolution:
    -v $CONTENT:/ue/UnrealTournament/Content:ro
Result: 23,224 uassets / 139 umaps visible; cook went 0 -> 10,039 packages.

**Lesson:** verify what the CONTAINER sees, not what the host has. `find` without
`-L` also under-reports through symlinks.

## arfilter-classnames — FARFilter::ClassNames vs ClassPaths (RESOLVED)

**Status:** RESOLVED (2026-07-20)

UE5 replaced `FARFilter::ClassNames` (TArray<FName>) with `ClassPaths`
(TArray<FTopLevelAssetPath>). The old field STILL EXISTS on the struct, so UT4
compiled clean -- but `FAssetRegistryImpl::CompileFilter` ensures
`ClassNames.Num() == 0` and then null-derefs, crashing the client inside
`UUTGameInstance::BeginLevelLoading`.

**Fix:** UnrealTournament.cpp -- both filter sites now use ClassPaths /
GetClassPathName(), with redirects via FindPreviousPathNamesForClass (which
returns TArray<FString> in 5.8, not TArray<FName>).

This is the archetype of the dangerous port bug: a deprecated-but-present API
that compiles and links, then fails at runtime.

## slate-style-singletons — null style instance on first use (RESOLVED)

**Status:** RESOLVED (2026-07-20)

`SUTStyle::Get()` and `SUWindowsStyle::Get()` both did `return *StyleInstance;`
with no initialization check. Initialize() was called ONLY from
UTLocalPlayer.cpp:352. In UE5 both are now reached before that:
  - SUTStyle: PreLoadMap -> BeginLevelLoading -> CreateLoadingMovieOverlay
  - SUWindowsStyle: DeferredStartGameInstance -> BenchmarkDetailSettings ->
    ShowMessage -> SUTMessageBoxDialog::Construct

**Fix:** both Get() methods now call Initialize() first. Initialize() already
guards on IsValid(), so it is idempotent and existing callers are unaffected.
These are the only two style singletons of this shape in the project.

## ppblend-orders — third parallel array added in UE5 (RESOLVED)

**Status:** RESOLVED (2026-07-20)

4.15's APlayerCameraManager had two parallel arrays (PostProcessBlendCache,
PostProcessBlendCacheWeights). UE5 added a third: PostProcessBlendCacheOrders.
AUTPlayerCameraManager::ApplyCameraModifiers wrote the first two directly at 4
sites and never the third, so ULocalPlayer::CalcSceneView looped over
Weights->Num() and indexed an EMPTY Orders array -> RangeCheck(0) every frame.

**Fix:** all 4 sites mirror the operation onto PostProcessBlendCacheOrders with
VTBlendOrder_Base (the engine default, and the value that reproduces 4.15
semantics where cached blends applied before the main camera). Two sites use
Insert(...,0) to control precedence, so the mirror uses Insert rather than
AddCachedPPBlend, which only appends.

## rhi-thread-deadlock — FVulkanContextCommon::FlushCommands (OPEN)

**Status:** OPEN -- worked around with -onethread

The client dies with "GameThread timed out waiting for RenderThread after 60.00
secs" (RenderingThread.cpp:1106). A full thread dump (gdb attach, all threads)
shows this is NOT the render thread:

  RenderThread 0  -- IDLE in FNamedTaskThread::ProcessTasksNamedThread(bAllowStall=true)
  RHIThread       -- BLOCKED in FVulkanContextCommon::FlushCommands
                     (VulkanContext.cpp:153) -> FBaseGraphTask::Wait
                     -> FTaskBase::WaitImpl, waiting on a task that never completes

So the RHI thread deadlocks in FlushCommands; the render thread has no work; the
game thread's fence never signals. This is the same FlushCommands stall flagged
earlier in the port -- now PROVEN with a thread dump rather than suspected.

**Tried:**
  - `-norhithread`   -> still times out
  - lavapipe (software Vulkan) -> fails earlier at VulkanUtil.cpp:488 (lacks
    features UE5 requires), so it cannot be used to isolate the driver
  - `-onethread`     -> NO deadlock; runs 6+ minutes stably. This is the current
    workaround, not a fix.

**Important counter-evidence against a plain driver bug:** the EDITOR rendered
DM-Outpost23 successfully in this same container and driver (Mesa 26.1.5 / RADV,
Radeon 680M). So Vulkan is not fundamentally broken here.

**Current symptom with -onethread:** client launches, loads UT-Entry AND
DM-Outpost23 (audio device registers against both), plays menu music, window is
created and can be made fullscreen -- but the scene renders uniform grey. On-screen
engine text ("REFLECTION CAPTURES NEED TO BE REBUILT (1 unbuilt)") DOES draw,
so canvas/Slate text works while the 3D scene does not.

**Next candidates:** compare against the host Mesa (25.2.3) instead of the
container's 26.1.5; check whether the main menu widget is actually being created;
determine whether the grey is "scene rendered empty" or "scene never submitted".

## epicinternal-content — 103 assets never publicly distributed (OPEN)

**Status:** OPEN -- cosmetic impact only

`/Game/EpicInternal/` is absent from the community content download but
referenced 194 times during the cook. 103 distinct assets: Halloween cosmetics,
BP_Beanie/BP_SkullMask, the 86D_Robot character textures, HDR reflection probes,
wind/smoke effect meshes.

This is the direct cause of ~70 of the 75 material compile failures (all in
Weapons/Weapon_Effects), which report "Requires valid texture" / "Missing input
texture" and fall back to the Default Material. The remaining few are real
content bugs (MF_Mud|MatLayerBlend_Standard passes float3 into a float4 in 5.8;
some sampler-type mismatches).

Not a launch blocker -- the engine falls back gracefully. Weapon effects will
look wrong until these are either sourced elsewhere or repointed at substitutes.

## slate-input — mouse-button events not reaching Slate (OPEN)

**Status:** OPEN — blocks all client UI interaction

Symptoms (user-reported, both XWayland and native Wayland, Mesa 25.2.8):
 - Cursor moves; menu items "sort of" highlight on hover (motion events arrive)
 - Clicks do NOT register on any Slate button/dropdown
 - "START MATCH" / "JOIN WARMUP" are NOT Slate buttons — they are HUD spectator
   messages (UTHUDWidget_Spectator.cpp:183/187, Canvas DrawSimpleMessage). You
   ready up by PRESSING FIRE: UTPlayerController.cpp:493 binds StartFire ->
   OnFire() (1618) -> ServerRestartPlayer() (1631). So "can't start match" is the
   same root cause as "can't click menus": mouse-button input isn't reaching the
   game/Slate.

Confirmed NOT the cause: XWayland pointer focus (fails on native Wayland too),
mouse capture (MouseCaptureMode=NoCapture), the loading-movie overlay (removed).

Open leads, untested/inconclusive:
 - UE5 SDL3 (SDL 3.4.4) mouse-BUTTON event delivery under Hyprland — motion
   flows, buttons may not. SDL_EVENT_LOGGING=2 test was inconclusive (injected
   xdotool events didn't land, so 0 events proved nothing).
 - Enhanced Input mismatch: DefaultInput.ini:92-93 forces EnhancedPlayerInput /
   EnhancedInputComponent, but UT4 creates legacy UUTPlayerInput
   (UTPlayerController.cpp:551) and binds actions in CODE (BindAction), not
   config. Warning at startup: "UEnhancedInputLocalPlayerSubsystem ... does not
   have a valid PlayerInput object". Try setting DefaultInputComponentClass back
   to /Script/Engine.InputComponent and DefaultPlayerInputClass to
   /Script/Engine.PlayerInput.
 - Window/resolution: Hyprland resizes the window (req 1280/1600 -> tile
   1906x1025). Coordinate mismatch is a weaker hypothesis (Slate+SDL both work in
   window space) but not ruled out.

Next: enable SlateDebugger input logging (SlateDebugger.Event.Enable /
Slate.LogInputEvents) to see whether Slate receives the mouse-down at all, then
bisect above.

## mcp-online — no MCP source; must write clean-room OSS shim (DECISION)

**Status:** DECISION RECORDED — this is the path to online/master-server play

Two independent research passes (verified against Epic's actual private repo and
the UT4UU repos) concluded:

 - OnlineSubsystemMcp SOURCE was never public. UnrealTournament.Build.cs gates it
   behind !IsLicenseeBuild(); the public tree ships a `GithubStubs` module of
   empty shells so it compiles WITHOUT MCP. It lived only in Epic's Perforce.
   The only local copy is a UE4.15 Win64 DLL — unusable for Linux/UE5.
 - UT4UU is NOT a shortcut: its plugin C++ is closed-source (only a C# installer
   + compiled binaries are public), and its architecture is Funchook inline
   detours against the fixed 2017 UE4.15 binary layout — fundamentally
   non-portable to a from-source UE5.8 build.

THE PLAN: write a clean-room `OnlineSubsystemUT` module compiled into UE5.8 that
speaks UT4MasterServer's REST API. Everything needed is OPEN and in-hand:
 - UT4MasterServer (running locally: API :5000, web :5001, mongo :27015). Routes:
   account/api/create/account, account/api/oauth/token (grant_type=password),
   account/api/oauth/exchange, ut/api/matchmaking/session*, friends/api/public/*,
   ut/api/game/v2/{profile,ratings}/*, wait_times/*.
 - UT4MasterServer/Files/Engine.ini — the service->domain->ServiceName map the
   shim reads for base URLs (BaseServiceMcp=entitlement, GameServiceMcp=ut,
   AccountServiceMcp=account, OnlineFriendsMcp=friends, +Persona/Image/etc).
 - The game's own open-source UTMcpUtils.h/cpp — the client-side consumer. Its
   only coupling to the closed plugin: Online::GetSubsystem(World, MCP_SUBSYSTEM)
   and McpSubsystem->GetMcpGameService()->GetBaseUrl().

Auth handshake to implement in IOnlineIdentity:
 1. POST account/api/oauth/token (grant_type=password, Basic client id:secret) -> access_token
 2. GET  account/api/oauth/exchange (Bearer access_token) -> code
 3. engine consumes -AUTH_LOGIN=unused -AUTH_PASSWORD=<code> -AUTH_TYPE=exchangecode
Test account already created: testuser / TestPass123! (password sent as SHA512 hex).

Scope order: (1) module skeleton + factory so Online::GetSubsystem resolves;
(2) base-URL config parsing so GetBaseUrl() works; (3) IOnlineIdentity auth;
(4) IOnlineSession matchmaking. Keep WITH_PROFILE=0 (GithubStubs) initially.
Note the hardcoded datarouter.ol.epicgames.com telemetry endpoint — change the
constant directly in a from-source build (UT4UU only needed a binary hack for it).

## slate-input — RESOLVED via Vulkan swapchain min-image fix + vsync off

**Status:** RESOLVED (2026-07-20)

Root cause was NOT input routing — it was the app going unresponsive to the
compositor. Engine VulkanRHI/Private/VulkanSwapChain.cpp:524 used the requested
backbuffer count (3) verbatim when maxImageCount==0 (unlimited, which Wayland /
RADV reports as [4,0]), ignoring minImageCount (4). The undersized swapchain
starved present/acquire; in -onethread mode the single thread blocked in present,
stopped pumping the window event loop, and Hyprland showed "Application Not
Responding" and withheld ALL input. Symptom looked like hover-works-clicks-dont.

Fix: clamp to Max(requested, minImageCount) even when maxImageCount==0. Plus run
with r.VSync=0 so present never blocks the single thread (CPU 8% -> 98%, i.e.
blocked -> busy-rendering). Verified: user typed a username into the login form
and clicked buttons.

Note: "Sign In" still hangs the single thread on a network timeout — that is the
MISSING AUTH BACKEND (see mcp-online), not input. The OSS shim async Login
resolves it. Multi-threaded rendering still deadlocks separately in
FVulkanContextCommon::FlushCommands (unrelated; -onethread remains required).

## gpu-hang-match-start — RESOLVED: profile PlayerFOV=0 collapsed camera (not a GPU hang)

**Status:** RESOLVED (2026-07-21)

The "GPU hang at match start" (flat grey/tan screen + red LIGHTING NEEDS TO BE
REBUILT banner, log stops, HUDDIAG never fires, backtraces landing in
drmSyncobjTimelineWait) was NOT a RADV/driver bug and NOT a hang at all. gdb of
the "hung" client showed the game thread alive: ticking the world, submitting
AMDGPU_CS at ~70% CPU, GPU 100% busy at uncapped fps. ToggleDebugCamera rendered
DM-Chill flawlessly from the same spot. showdebug camera revealed the real bug:
CamLoc valid, ViewTarget correct, **FOV: 0.000000**. A zero FOV collapses the
projection so every pixel samples one surface -> full-screen flat color. The
drmSyncobjTimelineWait frames were ordinary end-of-frame fence waits.

Root cause chain: auto-login testuser -> UT4MasterServer returns a profile blob
whose floats deserialize as 0 (saved by a mismatched build / missing fields) ->
UUTProfileSettings::ApplySettings does PlayerController->ConfigDefaultFOV =
PlayerFOV (= 0) -> camera manager DefaultFOV = 0. Separately the HUD spawned
with bShowUTHUD/bShowHUD false, so AHUD::PostRender never called DrawHUD
(HUDDIAG=0 even in working views). "Intermittent" == whether profile apply won
the race against spawn.

Fixes (all client code, binary swap only, no recook):
- UTProfileSettings.cpp VersionFixup(): sanitize PlayerFOV (non-finite or outside
  [FOV_CONFIG_MIN,FOV_CONFIG_MAX] -> 100) on every profile load.
- UTProfileSettings.cpp ApplySettings(): clamp the ConfigDefaultFOV assignment.
- UTPlayerController.cpp SpawnPlayerCameraManager(): sanitize ConfigDefaultFOV
  before applying to the camera manager (belt & suspenders for non-profile paths).
- UTHUD.cpp BeginPlay(): force bShowUTHUD/bShowHUD true on spawn (console
  'showhud' still toggles); logs prior values as PORTFIX line.

Verified: fresh boot logs "PORTFIX: profile PlayerFOV 0.000000 invalid, resetting
to 100", HUDDIAG=5 at warmup, and after clicking START MATCH (Slate button at
~(919,1040) in 1920x1080 fullscreen) the match renders first-person with weapon,
HUD and live bots.

LEAD (probably explains in-game fire/keys dead): ApplySettings also rebuilds ALL
PlayerInput ActionMappings/AxisMappings from profile GameActions — a zeroed
profile wipes in-game bindings. Same sanitization approach applies.

Debugging notes: NixOS captures cores (coredumpctl list/dump). gdb vs this binary:
attach with the staged UnrealTournament.debug copied next to the swapped binary;
NEVER 'set $pc = ...' in gdb (overwrites the program counter -> instant SIGSEGV
on detach; two such self-inflicted crashes during this investigation); large UE
type graphs (AController, APlayerCameraManager) OOM-kill gdb (exit 137) — query
small types or use the in-game console (grave key opens it; xdotool type works).

================================================================================
dedicated-server-crash-match-start (replay recording NetGUID collision)
================================================================================
SYMPTOM: Client connects to a dedicated server fine (auth, travel to server map,
replicated pre-game scoreboard with real pings), but the moment the match starts
("Match is about to start" -> InProgress) the SERVER SIGSEGVs and the client falls
back to the main menu with "Network Error: Connection to server timed out!". Only
the dedicated server crashes; standalone/listen DM/CTF/Blitz never do.

ROOT CAUSE: AUTGameMode::HandleMatchHasStarted (UTGameMode.cpp:2122) auto-starts
demo/replay recording: GetGameInstance()->StartRecordingReplay(...). In
UUTGameInstance::StartRecordingReplay (UTGameInstance.cpp:~536) the port manually
assigns a NetGUID for each destroyed level actor
(Info.NetGUID.ObjectId = (++GuidCache->UniqueNetIDs[1] << 1) | 1) then calls
GuidCache->RegisterNetGUID_Internal(). On a dedicated server the demo net driver
shares GUID space with the LIVE game net driver, so the manually-computed GUID
collides with one already registered -> check(!ObjectLookup.Contains(NetGUID))
fires at PackageMapClient.cpp:3339 (fatal). Standalone has no live net driver, so
no collision -> that path was never exercised until real multiplayer.

Backtrace: RegisterNetGUID_Internal <- StartRecordingReplay(UTGameInstance:536)
<- HandleMatchHasStarted(UTGameMode:2122) <- SetMatchState(InProgress) <- BeginGame.

AGGRAVATING FACTOR: AUTGameMode::UTIsHandlingReplays() had a
  #if !(UE_BUILD_SHIPPING)
      return GetNetMode() == NM_DedicatedServer;   // ignores bRecordReplays!
  #endif
so Development/dedicated builds ALWAYS recorded replays regardless of config -- a
command-line -ini override of bRecordReplays could not disable it.

FIX (UTGameMode.cpp:2556 UTIsHandlingReplays): removed the non-shipping force-on
branch; now returns  bRecordReplays && GetNetMode() == NM_DedicatedServer .
bRecordReplays defaults false (no ctor init, not in any .ini) -> replay recording
off on the server -> StartRecordingReplay is never called at match start -> crash
gone. All match-start StartRecordingReplay callers (UTGameMode:2122,
UTShowdownGame:251, UTFlagRunGame:2000) are gated by UTIsHandlingReplays(); the
only other caller is the on-kill killcam (UTGameState:1321), a separate path.

ALSO FIXED (surfaced by the first server build): UTLocalPlayer.cpp:5983
FinalizeLogin() called CloseAuth() unguarded, but CloseAuth is declared
"#if !UE_SERVER" (UTLocalPlayer.h:485). Broke the server target only (client built
fine). Wrapped the call in "#if !UE_SERVER".

DEFERRED: server-side replays stay disabled. To re-enable, fix the destroyed-actor
NetGUID assignment in UUTGameInstance::StartRecordingReplay to allocate through the
demo driver own GUID space without colliding with the live driver (or skip
already-registered GUIDs) -- see the "copied from AssignNewNetGUID_Server()" block.

VERIFIED 2026-07-21: rebuilt UnrealTournamentServer target, swapped binary+debug
into StagedBuilds/LinuxServer. Client connects to 127.0.0.1:7777, joins warmup,
spawns first-person with HUD/weapon, scoreboard shows real network pings (Alanna
52ms, Gaargod 52ms, Othello 56ms). Server survives the FULL match lifecycle warmup->InProgress->time-limit->Overtime (Up 22 min, 0 new cores); old binary
crashed within seconds of match start). Repro/launch: ~/workspace/run-server.sh +
~/workspace/run-connect.sh.

================================================================================
dedicated-server-bots-passive (bots spawn but never fight on a dedicated server)
================================================================================
RESOLVED 2026-07-21 — bots now path + fight on the dedicated server (verified in a
networked DM on DM-Outpost23: scoreboard Pagan 3/3, Raven 2/2, Leeb 1/2, bot
killed the human; screenshot ~/workspace/logs/scoreboard.png).

SYMPTOM (was): BotFill bots spawned (names/pings/pawns fine) but never moved or
fought; whole scoreboard stayed 0/0 after minutes of InProgress.

TWO ROOT CAUSES, both UE5-port artifacts:

1) NO USABLE UT NAVMESH ON THE SERVER (bots fully passive, no squads/enemies).
   Config/DefaultEngine.ini still used the 4.15-era section names
   [/Script/Engine.NavigationSystem] and [/Script/Engine.RecastNavMesh]. In
   UE5 the classes live in the NavigationSystem module, so the sections were
   silently IGNORED: SupportedAgents stayed empty -> engine fell back to a
   single "Default" agent with plain RecastNavMesh. Consequences:
   - The 2026-07-21 nav "bake" (done with the same broken config) destroyed the
     maps' AUTRecastNavMesh and saved a plain engine RecastNavMesh-Default
     instead — no UT path node graph at all.
   - At server runtime GetUTNavData() (UTRecastNavMesh.h:715) does
     Cast<AUTRecastNavMesh>(GetDefaultNavDataInstance()) -> NULL, and
     AUTBot::Tick gates its ENTIRE decision loop on NavData != NULL, silently.
   FIX (config): renamed sections to [/Script/NavigationSystem.NavigationSystemV1]
   and [/Script/NavigationSystem.RecastNavMesh]; in SupportedAgents replaced the
   removed FNavDataConfig key NavigationDataClassName= with
   NavDataClass=/Script/UnrealTournament.UTRecastNavMesh (+ PreferredNavData=);
   added DefaultAgentName=UT; dropped RequiredNavigationDataClassNames (property
   gone in 5.8). Standalone note: pre-bake standalone bots only worked because
   the old 4.15 maps' nav data was version-invalid -> runtime rebuild in a
   TICKING game world -> AUTRecastNavMesh::Tick built the node network on the
   fly. Baked/static navmesh never ticks a rebuild, so a correct BAKED
   AUTRecastNavMesh (tiles + PathNodes) is required.

2) ALL DETOUR PATH QUERIES FAILED (bots then found routes/squads/enemies and
   SHOT at visible targets, but never moved: GetMovePoints failed 100%).
   The UE5 port filled the NEW costLimit parameter of
   dtNavMeshQuery::findPath(start, end, spos, epos, costLimit, filter, ...)
   with 0.0f at all three UT call sites in Private/UTRecastNavMesh.cpp
   (lines ~509 CalcPolyDistance, ~905 island linking during node build,
   ~2462 FindPolyPath). Detour skips any node whose total cost exceeds
   costLimit (DetourNavMeshQuery.cpp:1820 "if (total > costLimit)"), so a
   0.0 limit rejects EVERY expansion -> every findPath returns fail/partial ->
   FindPolyPath/DoStringPulling and FUTPathLink::GetMovePoints fail ->
   AUTBot clears MoveTarget each frame and stands still.
   FIX (code): pass TNumericLimits<dtReal>::Max() (engine's own unlimited value,
   see PImplRecastNavMesh.cpp:1420) at all three call sites.

REBAKE TOOLING: plain ResavePackages -BuildNavigationData can NOT bake UT maps —
UT's node network/special links are built from AUTRecastNavMesh::Tick polling,
which never runs in a commandlet, so tiles get saved with 0 PathNodes. Added
UUTNavBakeCommandlet (Source/UnrealTournament/{Public,Private}/UTNavBakeCommandlet.*):
loads each map, deletes stale non-UT nav data actors, runs a synchronous
FNavigationSystem::Build, then explicitly calls BuildNodeNetwork() +
BuildSpecialLinks(MAX_int32) and saves. Usage (editor image, content mounted rw):
  UnrealTournamentEditor-Cmd UnrealTournament.uproject -run=UTNavBake \
    -MAP=DM-Outpost23+DM-Chill+DM-BioTower+CTF-Face+CTF-TitanPass -unattended
Baked 2026-07-21 (node counts: Outpost23 112, Chill 149, BioTower 132, Face 174,
TitanPass 244 — counts with WORKING pathfinding; an earlier bake before fix (2)
produced inflated counts from failed island links). FR-* maps in Maps/WIP are
NOT yet re-baked with the fixed config/code — run UTNavBake on them before
shipping Blitz on a dedicated server. The Linux CLIENT stage also predates the
config fix (its pak has the dead ini section + plain navmesh maps) — restage the
client for correct standalone/offline bot play.

Deploy: rebuilt UnrealTournamentServer, re-ran UTNavBake, recooked+staged
LinuxServer. Repro/verify: run-server.sh + run-connect.sh, JOIN WARM UP,
wait for InProgress, hold Tab — frags/deaths climb within a minute.

================================================================================
missing-font-glyph-fallback (Blitz stars + any non-Latin glyph render blank)
================================================================================
SYMPTOM: In Blitz (FlagRun) the scoring stars (the U+2605 BLACK STAR glyph) never
render on the HUD -- the in-round attacker bonus under the clock showed "60"
instead of "* * * 60", and the round-end DrawScoreAnnouncement stars were blank.
Scoring LOGIC was fine (team score updated). Generalizes to ANY codepoint not in
UT's shipped fonts.

ROOT CAUSE (UE 4.15 -> UE5 Slate regression): UT's fonts (fntScoreboard_*, fnt_Chat,
etc.) are Runtime composite fonts embedding only Rajdhani/Exo2, which have no
U+2605, and their CompositeFont.FallbackTypeface is EMPTY. In 4.15, Slate served a
missing codepoint from a global "localized fallback" font (DroidSansFallback.ttf,
which contains U+2605). UE5 removed that global per-codepoint fallback:
FCompositeFontCache::GetFontDataForCodepoint (SlateCore/Private/Fonts/
FontCacheCompositeFont.cpp) now only consults the composite font's own
FallbackTypeface, and the last-resort font is disabled in cooked builds
(!FPlatformProperties::RequiresCookedData() gate in LegacySlateFontInfoCache.cpp:51).
Net: glyph index 0 -> face reset -> nothing drawn, everywhere the glyph is used.

FIX (code-only, no content re-import, no re-cook): UTHUD.cpp
- Added static helper EnsureFallbackGlyphFont(UFont*): if a Runtime font's
  CompositeFont.FallbackTypeface has no entries, append
  Engine/Content/Slate/Fonts/DroidSansFallback.ttf ("Regular", Default hinting,
  LazyLoad) as the fallback typeface (same font the engine uses for its own legacy
  default). DroidSansFallback.ttf already ships inside the pak (verified in
  Manifest_UFSFiles_Linux.txt).
- Called it for ChatFont/TinyFont/SmallFont/MediumFont/LargeFont/HugeFont/NumberFont
  after the FObjectFinders in the AUTHUD constructor. Patches the shared UFont CDOs
  in memory before any Slate caching, so every draw site is covered with no per-site
  edits: in-round bonus (GetRoundStatusText), round-end DrawScoreAnnouncement
  (pound/woosh animation untouched), scoring-plays rows, win conditions.

VERIFIED 2026-07-21: live Blitz on FR-Fort shows "* * * 60" gold rendering under the
round timer (~/workspace/logs/stars.png, stars-reopen.png) and stars at round end
(user-confirmed). Client rebuilt Development/Linux and the stage binary is md5-
identical to Binaries/Linux (no re-stage needed since content/paks were untouched).

CAVEAT: any UFont NOT loaded through AUTHUD (e.g. a widget referencing
fntScoreboard_Score directly) still lacks the fallback. Nothing star-related does;
if another missing-glyph case surfaces, add the same one-line helper call for that
font. Only UTHUD.cpp was modified; nav/replay/CloseAuth/FOV fixes untouched.
