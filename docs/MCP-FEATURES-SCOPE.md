# MCP Online Features — Scope & Phased Implementation Plan

**Target:** the from-source **UE5.8** Unreal Tournament port, playing against the user's own
master server **ut4.pick.haus** (a [timiimit/UT4MasterServer](https://github.com/timiimit/UT4MasterServer)
deployment; upstream mirror `master-ut4.timiimit.com`).

**Status:** planning only. No game code changed. Everything below is verified against the
actual repos/code (July 2026), not from memory.

**Goal ordering:** player **profile / progression / cosmetics / inventory** FIRST, then
friends/presence, party, social/chat, catalog/loot/entitlements.

---

## 0. TL;DR / recommendation

- **The master server is far more complete than assumed.** `UT4MasterServer` already ships a
  real MCP `ProfileController` that speaks the exact profile protocol the game expects
  (`QueryProfile`, `GrantXP`, `SetAvatarAndFlag`, `SetStars`, returning `profileChanges` /
  `statModified` / `fullProfileUpdate` JSON), plus `FriendsController`, `EntitlementController`,
  `RatingsController`, `StatsController`, `CloudStorageController`, `PersonaController`. So for
  **profiles, the server side is ~80% done** — the missing piece is the **client**.
- **Recommendation for Phase 1 (profiles): clean-room, do NOT port OpenMCP.** Recreate only the
  small **client-facing API surface** the open-source game already calls
  (`UUtMcpProfileManager` / `UUtMcpProfile` + a profile-command/response parser), backed by HTTP
  to the profile endpoints the master already serves, reusing our existing OAuth + base-URL
  plumbing in `OnlineSubsystemUT`. This avoids porting ~146 files of Epic-proprietary-recreation
  code (4.15→5.8 churn + XMPP/Stomp drag-in + IP risk) to get one feature.
- **The hard gaps are the XMPP-based features** (presence, party, social/chat, clans). The master
  has **no XMPP server**; UT4's party/presence/chat are all built on XMPP. Those phases require a
  new server subsystem *and* the heavy client Social module — defer them.
- **Upstream contribution is the preferred server-side path** for any real gaps (the user already
  has PR #249 open on `timiimit/UT4MasterServer`). Most profile gaps are small, generally-useful
  additions that belong upstream.

---

## 1. Current state (verified)

### 1.1 The client shim — `Source/OnlineSubsystemUT/`
Clean-room `IOnlineSubsystem` targeting UT4MasterServer. Actual files:

```
OnlineSubsystemUT.Build.cs
Private/OnlineSubsystemUT.{h,cpp}        FOnlineSubsystemImpl subclass; GetServiceBaseUrl() config parsing
Private/OnlineSubsystemUTModule.cpp      factory + platform-service registration
Private/OnlineIdentityUT.{h,cpp}         OAuth login (works end-to-end)
Private/OnlineSessionUT.{h,cpp}          browser/register/join (works end-to-end)
Private/OnlineSubsystemUTTypes.h, NboSerializerUT.h
```

`OnlineSubsystemUT.cpp` implements **Identity** and **Session**; **all other 22 interface
getters return `nullptr`** (Friends, Party, Presence, Entitlements, Store, Purchase, Chat, Stats,
User, Message, …). `GetServiceBaseUrl("account"|"ut"|"friends"|…)` already resolves per-service
base URLs from the `[OnlineSubsystemMcp.*ServiceMcp]` INI sections (with a
`MasterServerOverride` from the login dialog and a `127.0.0.1:5000` fallback). **This plumbing is
directly reusable for every new feature.**

### 1.2 The `WITH_PROFILE` conditional — `Source/UnrealTournament/UnrealTournament.Build.cs`
```
bool IsLicenseeBuild() { return !Directory.Exists("Runtime/NotForLicensees"); }
...
if (!IsLicenseeBuild()) {                      // Epic-internal builds only
    WITH_PROFILE=1; WITH_SOCIAL=1;
    PublicIncludePathModuleNames.Add("Social");
    PublicDependencyModuleNames += OnlineSubsystemMcp, McpProfileSys, UTMcpProfile, Social;
} else {                                        // <-- public tree ALWAYS takes this branch
    WITH_PROFILE=0; WITH_SOCIAL=0;
    PublicDependencyModuleNames += GithubStubs;
}
```
The public tree has no `Runtime/NotForLicensees`, so `IsLicenseeBuild()` returns **true** and the
build compiles with **`WITH_PROFILE=0` + `GithubStubs`**. `GithubStubs` provides empty base
shells (`UUtMcpDefinition`, `UUtMcpCardPackItem`, `FMcpLootEntry`, item enums) so classes like
`UUTProfileItem` still compile.

**What flipping `WITH_PROFILE=1` requires, exactly:** the modules
`OnlineSubsystemMcp`, `McpProfileSys`, `UTMcpProfile`, `Social` must **exist and compile** — they
were never in the public tree (Epic `NotForLicensees`). So you cannot "just flip the flag": you
must first *provide* those four modules (that is what OpenMCP is), or provide **API-compatible
substitutes**. Note also `WITH_PROFILE` and `WITH_SOCIAL` are **coupled in the same branch** and
`Social` is a hard dependency — naively flipping the flag drags in the entire XMPP Social stack
(199 files) even if you only want profiles. Decoupling them (define `WITH_PROFILE=1` while keeping
`WITH_SOCIAL=0`) is possible but requires auditing the ~11 `WITH_SOCIAL` sites and ~40
`WITH_PROFILE` sites so no profile-guarded code references Social types.

### 1.3 The client consumer surface — what the game actually calls under `WITH_PROFILE`
`WITH_PROFILE` guards ~34 files. `UTMcpUtils.{h,cpp}` (the ratings/MMR/wait-time consumer) is
already present and its request plumbing is `#if WITH_PROFILE` (compiled out today, but its
`FRankedTeamInfo/FAccountMmr/FAccountLeague` structs and REST paths — `/api/game/v2/ratings/...`,
`/wait_times/...` — line up 1:1 with `RatingsController`/`WaitTimesController`). The profile
proper is consumed mainly in `UTLocalPlayer.cpp` via a small, stable API:

```
McpProfileManager (UUtMcpProfileManager*) member
GetMcpProfileManager()->Init(UserId, UserId, DisplayName, OnProfilesLoaded)
GetMcpProfileManager()->GetMcpProfileAs<UUtMcpProfile>(EUtMcpProfile::Profile)
    ->GetItemsOfType<UUTProfileItem>(ItemList)      // owned cosmetics/inventory
    ->GetCountryFlag() / GetAvatar() / SetAvatarAndFlag(...)
    ->GetStat("sharedAccounts") / GetItemTemplateObject(...) 
    ->OnHandleNotification()  RefreshActiveProfile(EUtMcpProfile::Profile, cb)
```
Plus consumers in `UTPlayerState`, `UTBaseGameMode`, `UTPlayerController`, the UMG reward/chest
widgets, and `SUTProfileItemsDialog`. **This is the contract a Phase-1 implementation must
satisfy** — either by providing these classes (clean-room) or by porting them (OpenMCP).

**Note on the two "profiles":** the local **settings/progression blobs** (`UUTProfileSettings`,
`UUTProgressionStorage`) are a *separate* system saved via **CloudStorage** (already served by
`CloudStorageController`, and the port's profile-serialization fix already handles them). The MCP
profile discussed here is the **server-authoritative XP / Level / cosmetics / inventory / avatar /
flag / stars** object. `SetStars` even notes the stars are mirrored into the cloudstorage
progression file — the two systems interlock but are distinct.

---

## 2. OpenMCP — what a port would actually pull in (verified)

`klukule/OpenMCP` (public, **no license file**, UE **4.15/4.16**) is a source overlay laid into
`Runtime/NotForLicensees` + `Plugins/NotForLicensees` (i.e. designed to make `IsLicenseeBuild()`
return false and flip `WITH_PROFILE=1`). Module inventory (source files, .cpp/.h/.cs):

| Module | Files | Role | Needed for profiles? |
|---|---|---|---|
| `OnlineSubsystemMcp` | 101 | MCP `IOnlineSubsystem`, HTTP request machinery, XMPP/chat, entitlements, account-mapping | **Yes (transitively)** |
| `McpProfileSys` | 14 | profile framework: `UMcpProfileManager/Group/Profile`, item defs | **Yes** |
| `UTMcpProfile` | 31 | UT profile subclasses: `UUtMcpProfileManager/Profile`, cards, boosts, packs | **Yes** |
| `Social` | 199 | XMPP friends/chat/clans/party UI | No (social/party phases) |
| `GameSubCatalog` (+Editor) | 14 | store catalog | No (catalog phase) |
| `LootTables` | 5 | loot rolls | No (loot phase) |
| `ExcelBridgeEditor` | 9 | editor-only data import | No |

**Profile dependency graph (verified from the Build.cs files):**
`UTMcpProfile` → `McpProfileSys` → `OnlineSubsystemMcp` → **`XMPP` + `Stomp`** (hard deps).
So a "profiles-only" OpenMCP port is **~146 files** and still drags in the XMPP and Stomp engine
modules through `OnlineSubsystemMcp`. It does *not* strictly require `Social`/`GameSubCatalog`/
`LootTables`, but `UTMcpProfile` references card/boost/pack definitions that may reach into
`GameSubCatalog` (needs a compile to confirm the exact edge — flagged, not blocking the decision).

**4.15 → 5.8 API churn (why porting is expensive):**
- Every `Build.cs` uses the old `ModuleRules(TargetInfo Target)` / `Definitions.Add` /
  `UEBuildConfiguration.bCompileAgainstEngine` form → must be rewritten to
  `ModuleRules(ReadOnlyTargetRules) : base(Target)` / `PublicDefinitions` / `Target.*`.
- OSS core moved: `OnlineSubsystem` split (much is now `OnlineBase`); `FUniqueNetId` is now an
  abstract `TSharedRef` type with `FUniqueNetIdWrapper`/`FUniqueNetIdRepl` semantics changed;
  delegate macros, `FOnlineError`, HTTP request types all shifted.
- These 146 files are the densest, most engine-coupled part of the codebase — realistically a
  multi-week port with a long compile-error tail, versus reusing our already-working shim plumbing.

---

## 3. Server side — UT4MasterServer coverage (verified from `Controllers/`)

`ut4.pick.haus` runs `timiimit/UT4MasterServer` (.NET / MongoDB). Actual controllers:

| Feature | Controller / route | State |
|---|---|---|
| **Profile / progression / cosmetics / inventory** | `UT/ProfileController` → `ut/api/game/v2/profile/{id}/{clientKind}/{QueryProfile,GrantXP,SetAvatarAndFlag,SetStars}` | **Present & real.** Persists `XP`, `Level`, `GoldStars/BlueStars`, `CountryFlag`, `Avatar` on the Mongo `Account`; grants level-gated cosmetic `Item.*` templates; emits `XPProgress` notifications. |
| Ratings / MMR / league | `UT/RatingsController` → `ut/api/game/v2/ratings/*` (mmr, mmrbulk, league, team elo, match_result, rankings) | Present (matches `UTMcpUtils` exactly) |
| Stats | `UT/StatsController` → `ut/api/stats/*` | Present |
| Wait times | `UT/WaitTimesController` → `ut/api/game/v2/wait_times/*` | Present |
| Friends / blocklist | `Epic/FriendsController` → `friends/api/public/{friends,blocklist}/*` | Present (REST list/add/remove/block) |
| Entitlements | `Epic/EntitlementController` → `entitlement/api/account/{id}/entitlements` | Present |
| Cloud storage (settings + progression blobs) | `Epic/CloudStorageController` → `ut/api/cloudstorage/*` | Present |
| Account / persona lookup | `Epic/AccountController`, `Epic/PersonaController` | Present |
| Matchmaking / sessions | `UT/MatchmakingController`, `Epic/SessionController` | Present (already used by our Session shim) |
| **Presence** | — | **Absent (needs XMPP)** |
| **Party** | — | **Absent (needs XMPP + party MCP service)** |
| **Social / chat / clans** | — | **Absent (needs XMPP; Tigase-style server)** |
| **Catalog / store** | — | **Absent** |
| **Loot tables** | — | **Absent** (profile item grants are hardcoded level-gates today) |

**`ProfileController` gaps for a *complete* profile experience** (all small, upstream-friendly):
- Owned items are **regenerated each `QueryProfile`** with fresh GUIDs from a hardcoded
  level→item table; there is **no persistent inventory** and **no non-level item grants**
  (chests, purchases, gifts). Fine for "cosmetics unlock as you level"; not for store/trade.
- No profile commands beyond the four above (no `MarkItemSeen`, `EquipItem`,
  `SetLoginRewardClaimed`, `OpenCardPack`, etc.). The client may call some of these; any it calls
  and the server 404s must be handled gracefully client-side or added upstream.

### 3.1 OpenMCPServer_Private (verified readable via the user's `gh`)
Not merely "PostgreSQL." It is a **full Java/Jetty/Gradle recreation of Epic's real MCP backend**
with **both Liquibase-PostgreSQL and Mongock-MongoDB** migrations **and a bundled Tigase XMPP
server** (`Infrastructure/containers/tigase-7.1`). It is the natural backend *for* OpenMCP and
would provide the XMPP piece UT4MasterServer lacks — but it is a heavyweight, ops-alien stack
(CentOS/Jetty/JDK8/Tigase/Ansible) versus the user's lean .NET/Mongo master. **Do not adopt it for
profiles.** Its only real pull is later, as a reference (or backend) for the XMPP-dependent
social/party phases — and even then, extending UT4MasterServer or bolting a standalone XMPP server
(ejabberd/Tigase) onto it is likely cleaner than swapping the whole backend.

---

## 4. Decision: port OpenMCP vs. clean-room (per the four options)

For **profiles specifically**, weighing (i) 4.15→5.8 churn, (ii) the 146-file dependency graph +
XMPP/Stomp drag-in, (iii) IP risk, (iv) what our shim already provides, and (v) that **the master
already speaks the exact REST protocol**:

> **Recommendation: clean-room a thin profile client. Do NOT port OpenMCP for profiles.**

Rationale:
- The server side is already done and speaks the documented Epic profile protocol. The *only*
  thing missing is a client that POSTs `QueryProfile`/`GrantXP`/`SetAvatarAndFlag` and parses the
  `profileChanges` JSON. That is a few hundred lines, not 146 files.
- Our `OnlineSubsystemUT` already has OAuth token acquisition, per-service base-URL resolution,
  and the bearer-auth request pattern (proven by Identity + Session). Reuse it.
- Porting `OnlineSubsystemMcp` buys us a huge, XMPP/Stomp-coupled, IP-tainted, heavily
  API-churned dependency to deliver a feature the master already serves over plain REST.
- **IP/legal caveat (do not ignore):** OpenMCP is an **unlicensed** public recreation of Epic's
  proprietary `NotForLicensees` code, and OpenMCPServer_Private is **private**. Copying either into
  this tree — which the user may distribute — carries real copyright exposure (no license grant;
  derivative of Epic proprietary code). A **clean-room reimplementation of the open-source game's
  own public API contract**, written against the master's REST responses, avoids copying that
  code. Keep OpenMCP strictly as a **behavioral reference** (protocol shapes), never as source to
  paste. If any OpenMCP file is consulted, document it and keep the implementation independent.

**The one nuance:** the game consumes profiles through the `UUtMcpProfileManager` /
`UUtMcpProfile` C++ API under `#if WITH_PROFILE`. Two ways to satisfy it:

- **(A) API-compatible clean-room classes (recommended).** Implement small
  `UUtMcpProfileManager` + `UUtMcpProfile` classes exposing exactly the methods the game calls
  (`Init`, `GetMcpProfileAs`, `GetItemsOfType`, `GetStat`, `GetCountryFlag`, `GetAvatar`,
  `SetAvatarAndFlag`, `RefreshActiveProfile`, `OnHandleNotification`), backed by HTTP to the
  master. Then define `WITH_PROFILE=1` **without** `WITH_SOCIAL`/`Social`, so the large body of
  existing `WITH_PROFILE` game code compiles and runs **unchanged**. This is the cleanest
  long-term shape and reuses the most existing game logic.
- **(B) Keep `WITH_PROFILE=0`, add a parallel lightweight path.** Extend `UTMcpUtils` (or a new
  `OnlineProfileUT`) with a `QueryProfile` call and poke the handful of needed values
  (level → cosmetic unlocks, avatar, flag, XP) directly into the game, mirroring the existing
  `FinalizeLogin` bypass. Less code now, but leaves all the `WITH_PROFILE` UI (profile items
  dialog, chest/reward widgets) dark and accretes a second ad-hoc path.

**Recommend (A)** as the target, but **stage it via (B)**: land a minimal `QueryProfile` fetch
first to prove the round-trip end-to-end, then grow it into the API-compatible manager and flip
`WITH_PROFILE=1` (profile-only) once it covers the consumer surface.

---

## 5. Phased plan — sequence, effort, risk

Sequenced by player-visible value per unit effort. Profiles first (target #1); XMPP-gated features
last because they need a whole new server subsystem.

### Phase 1 — Player profile / progression / cosmetics / inventory  ★ target
- **Client:** clean-room profile layer (option A, staged via B). Reuse `OnlineSubsystemUT` auth +
  base URLs.
- **Server:** **mostly done.** Small upstream PRs to `timiimit/UT4MasterServer` for any missing
  commands the client calls (e.g. `MarkItemSeen`) and — if we want persistent/earned (non-level)
  cosmetics — an item-grant + persistent-inventory addition.
- **Effort:** M (client ~1–2 wks; server small). **Risk:** Low–Med. Server protocol already
  proven; risk is client-side plumbing + the `WITH_PROFILE` decoupling audit.

### Phase 2 — Entitlements  (bundle with Phase 1)
- **Client:** implement `GetEntitlementsInterface()` (currently `nullptr`) or a minimal fetch;
  drives cosmetic-ownership gating.
- **Server:** `EntitlementController` **present** — verify it returns what the client needs.
- **Effort:** S. **Risk:** Low.

### Phase 3 — Friends
- **Client:** implement `IOnlineFriends` in the shim (REST; **no XMPP needed** for the list
  itself) → `friends/api/public/*`.
- **Server:** `FriendsController` **present.**
- **Effort:** S–M. **Risk:** Low for the list; **presence status** on friends needs Phase 5.

### Phase 4 — Ratings / MMR / leagues / stats  (nearly free)
- **Client:** flip on the existing `#if WITH_PROFILE` code in `UTMcpUtils.cpp` (paths already
  match `RatingsController`) — or replicate it clean-room without the flag.
- **Server:** `RatingsController` + `StatsController` **present.**
- **Effort:** S. **Risk:** Low. Can be pulled forward next to Phase 1.

### Phase 5 — Presence  ✗ XMPP-gated
- **Client:** `IOnlinePresence` + XMPP connection.
- **Server:** **no XMPP.** Needs a new XMPP subsystem (standalone ejabberd/Tigase wired to the
  master's accounts, or adopt OpenMCPServer's Tigase).
- **Effort:** L. **Risk:** High (new infra + client XMPP port).

### Phase 6 — Party  ✗ XMPP-gated
- Built on presence/XMPP + a party MCP service; the port already carries `Party`/`Lobby` engine
  modules and null-guarded party widgets, but the transport is missing.
- **Effort:** L. **Risk:** High. Depends on Phase 5.

### Phase 7 — Social / chat / clans  ✗ XMPP-gated
- The full `Social` module (199 files) + XMPP chat + clan endpoints. Largest single chunk; highest
  IP exposure if ported from OpenMCP.
- **Effort:** XL. **Risk:** High.

### Phase 8 — Catalog / store / loot
- **Client:** `GameSubCatalog` + `LootTables` (or clean-room) + `IOnlineStoreV2`/`IOnlinePurchase`.
- **Server:** **absent** — needs new controllers (catalog, purchase, loot roll) upstream or forked.
- **Effort:** L. **Risk:** Med (no real-money flow expected; can be soft-currency/unlock only).

**Server-side gap → recommended path (per the coordinator's constraint):**
| Gap | (a) Upstream PR to UT4MasterServer | (b) Local fork | (c) OpenMCPServer Postgres/Tigase |
|---|---|---|---|
| Profile: missing commands / persistent inventory | **Preferred** — small, generally useful, fits existing `ProfileController` | if a PR stalls | overkill |
| Entitlements/Friends/Ratings tweaks | **Preferred** | — | — |
| Presence/Party/Chat (XMPP) | possible but large for a REST/.NET server | — | **Consider** — it already bundles Tigase; or bolt standalone ejabberd onto the master |
| Catalog/Store/Loot | **Preferred** (new controllers) | — | reference only |

Favor **(a) upstream PRs** wherever the endpoint is generally useful and matches UT4MasterServer's
REST/.NET/Mongo design (profile, entitlements, friends, catalog). Reserve **(c)** for the XMPP
features, where UT4MasterServer has no equivalent and a purpose-built XMPP server is warranted.

---

## 6. Phase 1 — concrete task breakdown (for approval)

**Objective:** logged-in client fetches its server-authoritative profile from ut4.pick.haus and
the game shows real Level / XP / country flag / avatar and owned (level-unlocked) cosmetics —
without the ad-hoc `FinalizeLogin` bypass swallowing the profile step.

**Pre-work / verification (no code):**
1. Point a dev client at ut4.pick.haus (or local `:5000`) and `curl` the profile round-trip with a
   real bearer token: `POST ut/api/game/v2/profile/{accountId}/client/QueryProfile?profileId=profile0&rvn=-1`
   with body `{}`. Capture the exact JSON (items + stats) as the parser's ground truth.
2. Diff that JSON against what `UTLocalPlayer`/`UTMcpUtils` expect (stat names `XP`, `Level`,
   `CountryFlag`, `Avatar`, `GoldStars`, `BlueStars`; item `templateId` `Item.<Name>`).
3. Enumerate every profile *command* the client would send (grep the game for profile command
   names) and note which `ProfileController` already handles vs. would 404.

**Client implementation (staged):**
4. **Stage B first:** add a `QueryProfile` method to `UTMcpUtils` (unguard / new method) reusing
   `OnlineSubsystemUT` identity token + `GetServiceBaseUrl("ut")`; parse `fullProfileUpdate` into a
   plain struct (level, xp, flag, avatar, owned item template IDs). Wire it into
   `OnLoginComplete` so login resolves *through* the profile fetch instead of the
   `#if !WITH_PROFILE` bypass. **Milestone: log shows real level/XP from the master.**
5. **Stage A:** implement clean-room `UUtMcpProfile` (holds the parsed profile; implements
   `GetStat`, `GetItemsOfType<UUTProfileItem>`, `GetCountryFlag`, `GetAvatar`,
   `SetAvatarAndFlag`, `OnHandleNotification`) and `UUtMcpProfileManager` (`Init`,
   `GetMcpProfileAs`, `RefreshActiveProfile`) — API-compatible with the game's call sites.
6. Map server `Item.<Name>` template IDs → the game's `UUTProfileItem` assets so
   `GetItemsOfType` returns real owned cosmetics (drives the cosmetic/character unlock gating and
   `SUTProfileItemsDialog`).
7. Implement `SetAvatarAndFlag` and `GrantXP` client calls (GrantXP is dedicated-server → report
   match XP; verify against `ProfileController.GrantXP`).
8. **Build-flag work:** define `WITH_PROFILE=1` **without** `WITH_SOCIAL`/`Social`. Audit the ~40
   `WITH_PROFILE` and ~11 `WITH_SOCIAL` sites so no profile-guarded code references Social types;
   keep the new clean-room `UUtMcpProfileManager`/`UUtMcpProfile`/`UtMcpDefinition` satisfying the
   includes that today resolve to `GithubStubs`. (Fallback: keep `WITH_PROFILE=0` and run entirely
   through Stage B if decoupling proves too invasive — decide after step 4.)

**Server implementation (only if step 3 finds gaps):**
9. For any client-issued profile command the master 404s, either handle it gracefully client-side
   or **open an upstream PR** to `timiimit/UT4MasterServer` adding the command to `ProfileController`
   (same pattern as PR #249). Likely candidates: `MarkItemSeen`, login-reward claim.
10. (Optional, later) upstream a persistent-inventory + item-grant addition if we want earned
    (non-level) cosmetics/chests — larger, defer unless the user wants it in Phase 1.

**Verification:**
11. End-to-end on ut4.pick.haus: login → profile query → menu shows correct Level/XP/flag/avatar;
    owned cosmetics selectable; `SetAvatarAndFlag` persists across relaunch (confirm the Mongo
    `Account` updates). Do this on the real master, not just local.

**Explicitly out of scope for Phase 1:** friends UI, presence, party, chat, store/catalog, loot,
persistent purchasable inventory. (Ratings/MMR + entitlements may be pulled in opportunistically —
Phases 2 & 4 — since their servers are already up.)

---

## 7. Open items to confirm with a build (noted, not done here)
- Whether `UTMcpProfile`'s card/boost/pack code reaches into `GameSubCatalog` (affects whether a
  clean-room `UUtMcpProfile` can fully replace it without catalog stubs).
- The exact list of profile *commands* the UE5.8 client emits at login/among menus (grep + a debug
  run), to finalize the server-gap list in step 3/9.
- Whether decoupling `WITH_PROFILE=1` from `WITH_SOCIAL=0` compiles cleanly, or whether Stage B
  (flag stays 0) is the pragmatic ship for Phase 1.
