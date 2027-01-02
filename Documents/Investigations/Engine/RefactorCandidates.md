# Refactor Candidates

Design shapes in the code that a refactor would improve, kept for a later
session to review in batch. At the Change Workflow Verify and land step, main
copies these rows here word for word, dropping only session-local IDs — a row's
leading `/over-engineering-review` `<ID>`, and a `makes unnecessary:` or
`candidate:` tail that names only candidate IDs:

- `/over-engineering-review` `Design suggestions` rows the user did not accept.
- `size observation` and `refactor observation` rows from the
  `/repo-code-review` and `/glsl-review` `Residuals`, skipping a size
  observation whose last field is `no qualifying reduction`.
- At most one row from main's own context, on the `refactor observation` form in
  `.agents/skills/repo-code-review/SKILL.md` `## Handoff`.

Prefix each row with `<YYYY-MM-DD> <session branch> — `. Add new rows directly
under `## Entries`, so the newest rows are at the top. A session reviewing the
log removes each row it handles.

## Entries

- 2027-01-01 claude/005df426-1014-45d3-b712-a4c468e8154f —
  Engine/Source/Graphics/Managers/ImGuiManager.cpp:177 — have
  `SetupThemeGeometry` carry `FontScaleMain` across its whole-style reset, as it
  already does `Colors`, and update the two comments (lines 175 and 332) that
  describe the reset; a held font size then survives a resolution change instead
  of being dropped — makes unnecessary:
  Engine/Source/Graphics/Managers/ImGuiManager.cpp:329-330
- 2027-01-01 claude/d2bcd8ea-8e52-47cc-813a-f866476850bc —
  Tools/WorktreeCli/PlanSchedulerClaims.cpp:212 — list the worktrees once in
  each caller of `HealClaims`, under the scheduler guard; use that list to find
  the primary private projects, and pass it on to `HealClaims`, so `ClaimIsLive`
  takes a plain list. Both callers already stop or skip healing when that
  earlier listing fails, so a failed listing still frees no claim. — makes
  unnecessary: Tools/WorktreeCli/PlanSchedulerClaims.cpp:144
- 2026-12-31 claude/3cbd4117-460d-401d-bf04-987496a0d6e9 —
  Engine/Source/Frame/NavCellData.cpp:445 — remove the whole reset list (lines
  445-455) from `BuildNavigationAcceleration` and state in its declaration
  comment that it takes newly read `NavData`, because its only caller always
  passes a new one; ten of the eleven resets are older than this session, so
  this needs scope beyond the session-changed regions
- 2026-12-31 claude/2e58e033-41f1-45e8-a86d-21427d892fa0 —
  Engine/Source/Agent/AgentCommandServer.cpp:49 — sockets are closed by hand on
  every failure and exit path here and in
  Engine/Source/Network/NetworkDiscoveryResponder.cpp:36,
  Engine/Source/Network/NetworkDiscoveryScanner.cpp:49, and
  Engine/Source/Server/ServerMonitorHost.cpp:195 — give all four one shared
  owner type in Common that closes its socket when destroyed
- 2026-12-29 claude/f99358ac-8e04-4455-a646-6c34ba24d371 —
  Projects/TestGame/Source/Input/GameKeybinds.h:25 — let each game give the
  engine's Keybinds screen one list of finished rows (action index, ID, label)
  instead of a list of actions plus a function describing each one; a game with
  no keys of its own then supplies only an empty list — makes unnecessary:
  Projects/TestGame/Source/Input/GameKeybinds.h:25 (the `DescribeKeybind` stub
  that is never called)
- 2026-12-29 claude/7309871e-26a6-41fa-af03-9684e4a1fa5d —
  Engine/Source/Network/Client/ClientSessionRuntime.cpp:17-122 — 11,041 tokens
  in the file. Player-key persistence and signing form a cohesive unit for a
  separate follow-up.
- 2026-12-29 claude/7309871e-26a6-41fa-af03-9684e4a1fa5d —
  Engine/Source/Network/Client/ClientSessionRuntime.cpp:22 — size
  `puiPrivateKeyBlob` with the expression `sizeof(BCRYPT_ECCKEY_BLOB) +
  NetworkMessages::kiLoginPublicKeySize + 32` instead of the literal 104; the
  file layout stays the same, so no version bump — makes unnecessary:
  Engine/Source/Network/Client/ClientSessionRuntime.cpp:24
- 2026-12-29 claude/7309871e-26a6-41fa-af03-9684e4a1fa5d —
  Engine/Source/Network/Client/Client.cpp:122 — on disconnect, deliver
  everything the network simulation still holds, in order, with the existing
  `NetworkSimulation::ProcessOrFlush` and its flush argument true, instead of
  searching for one response. A rejection behind an acceptance then arrives
  last. By reading only: late state packets are parsed, then dropped by the
  disconnect branch, and a late challenge's Hello is refused by ENet — makes
  unnecessary: Client.cpp:119-130 (search from the back, single handover,
  separate clear)
- 2026-12-29 claude/fb669add-867a-4226-96aa-d27230d1b8eb —
  Engine/Source/Frame/CellStaticData.cpp:83 — have `ReadNavigationData` return a
  fresh navigation vector instead of filling the caller's, so code that clears
  old derived state before a rebuild can go
- 2026-12-28 claude/ec564841-9566-469b-b8b4-2885244f829c —
  Tools/WorktreeCli/PlanSchedulerClaims.cpp:397 — have `ResolveSessionTarget`
  set `rFailure` on every path that returns no target, not only when pushed main
  is unknown, so callers always have a message to report; in `RunValidate`, a
  main target that cannot be resolved currently skips healing silently, so its
  check needs a deliberate choice between failing and skipping — makes
  unnecessary: Tools/WorktreeCli/PlanScheduler.cpp:345,
  Tools/WorktreeCli/PlanScheduler.cpp:574
- 2026-12-27 claude/b7a3209d-4903-4839-964e-0ae33357ea0b —
  Tools/WorktreeCli/PlanRemoteClaims.cpp:364 — Limit `FetchDeletableRefs` to
  resolving the upstream, loading the computer id and fetching.
  `PrepareRemoteClaims` and the primary-target path of `ReleaseRemoteClaim`
  would then call `ReadFinishedPlans` themselves after the fetch.
  `PrepareRemoteClaims` would list leftovers only for a primary target, and
  `ReleaseRemoteClaim` would choose between leftovers and the released ref. For
  a shared target `PrepareRemoteClaims` never has a ref to delete, because the
  later claim replaces this computer's own ref for the same Plan, yet it passes
  an empty hash that no ref can match. `ResolveUpstream` still needs
  `bSharedTarget`. — makes unnecessary: the `releasedHash` parameter, the
  `bSharedRelease` check at Tools/WorktreeCli/PlanRemoteClaims.cpp:383-384, and
  the empty-hash lookup at Tools/WorktreeCli/PlanRemoteClaims.cpp:393 reached
  from Tools/WorktreeCli/PlanRemoteClaims.cpp:403
- 2026-12-27 claude/b7a3209d-4903-4839-964e-0ae33357ea0b —
  Tools/WorktreeCli/PlanRemoteClaims.cpp:496 — have `DeleteLeftoverRefs` always
  report a failed delete of any leftover ref still held, and drop its `hash`
  parameter and the empty-hash special meaning; trade-off: an `unclaim` that
  released its own ref would then also report `remoteFailure` when an older
  leftover ref could not be deleted, including for sessions that land on main —
  makes unnecessary: the `hash.empty()` mode check at
  Tools/WorktreeCli/PlanRemoteClaims.cpp:496
- 2026-12-27 claude/436bf501-1250-4ace-83df-44479a6dc783 — refactor observation:
  Projects/ModelViewer/Platforms/VisualStudio2026/ModelViewer.vcxproj:30 — the
  project that supplies ModelViewer's data is named separately in the vcxproj,
  `kDefaultDataProject`, `Resolve-CompileContext.ps1`,
  `Invoke-CompileBuild.ps1`, and `Invoke-IncludeOrderCheck.ps1` — declare it
  once as a vcxproj property that the generated header and the scripts read;
  worth it only if the data project is expected to change again.
- 2026-12-25 agy/3e6e43c2-f9e1-4b92-8516-69c7e4ef7e11 — Size observation —
  Engine/Data/Shaders/ShaderGlobalLayout.h measures 5,007 bt-token-v1 (291
  lines), above the ~5,000 bt-token-v1 threshold; splitting it is follow-up
  work.
- 2026-12-25 agy/3e6e43c2-f9e1-4b92-8516-69c7e4ef7e11 — refactor observation:
  Engine/Source/Graphics/Objects/Texture.h:112 — Texture::RecordClearColor keeps
  a defaulted VkClearColorValue parameter whose sole non-default caller was the
  removed mAmbientCombineTexture clear (all 8 surviving callers in
  RenderTargetTextures.cpp clear to zero) — remove the parameter and construct
  the zero VkClearColorValue locally in
  Engine/Source/Graphics/Objects/Texture.cpp:452.
- 2026-12-25 agy/3e6e43c2-f9e1-4b92-8516-69c7e4ef7e11 — refactor observation:
  Engine/Data/Shaders/Model/Model.frag:309-310 — sole remaining reader of
  MainLayout::fLightingDirectionalIntensity multiplies DirectionalLighting
  output by globalLayout.fLightingObjects per fragment — fold
  gCombineDirectionalEnabled and gLightingDirectionalIntensity into
  GlobalLayout::fLightingObjects in
  Engine/Source/Graphics/Render/GlobalUniforms.cpp:246 and remove
  MainLayout::fLightingDirectionalIntensity.
- 2026-12-25 agy/ee8b3386-d591-418a-adf7-c292590cc5ce — Size observation:
  Engine/Data/Shaders/ShaderGlobalLayout.h — 5,019 bt-token-v1, just above the
  size observation threshold. Any split is follow-up work.
- 2026-12-24 agy/7e560c81-c3b3-4b03-893a-729729b31bac — Size observation:
  `Engine/Data/Shaders/ShaderGlobalLayout.h` is 5,054 `bt-token-v1` (300 lines,
  over ~5,000 `bt-token-v1`); splitting via sibling layout headers is follow-up
  work outside this review.
- 2026-12-24 agy/8fb842dd-debc-498c-8e71-4fdbce510704 —
  Engine/Source/Network/Client/ClientSessionRuntime.cpp:136 — clear pLocalFrame
  in PendingForIdentity when promoting a pending cell to an authoritative
  identity (iSlot >= 0) so an authoritative pending cell never carries a local
  frame — makes unnecessary:
  Engine/Source/Network/Client/ClientSessionRuntime.cpp:319,
  Engine/Source/Network/Client/ClientSessionRuntime.cpp:267
- 2026-12-24 agy/8fb842dd-debc-498c-8e71-4fdbce510704 — size observation:
  Engine/Source/Network/Client/ClientSessionRuntime.cpp — 10539/10000
  bt-token-v1 — pending-cell staging and live terrain preparation
  (PendingForIdentity, StageLocalCell, StageStaticData, PollTerrainPreparation,
  StartTerrainPreparation, PublishPreparedCells, ResetPendingFrames) forms a
  cohesive split from transport, subscription, and clock-sync orchestration
- 2026-12-23 claude/1efa2570-3c4c-4d2b-a827-2ada4d9f41ac — size observation:
  `DataPacker/Source/Main.cpp` is 15,984 tokens over 1,535 lines; the publish
  code (`PendingPublish`, `:204-270`, `:706-774`) is one cohesive split
  candidate, and splitting is out of scope here
- 2026-12-23 claude/1efa2570-3c4c-4d2b-a827-2ada4d9f41ac —
  DataPacker/Source/Main.cpp:265 — replace the header with the same POSIX
  replace-if-exists rename the pack uses (`common::BuildReplaceRenameInfo` plus
  `FileRenameInfoEx`), through one shared helper; it can replace a name that a
  delete-sharing process still has open — makes unnecessary:
  DataPacker/Source/Main.cpp:265 (delete-before-rename) and its comment at
  263-264
- 2026-12-23 claude/1efa2570-3c4c-4d2b-a827-2ada4d9f41ac —
  `DataPacker/Source/Main.cpp:240` — each type is published as a `.pack` and a
  separate `.manifest` that must match, so publish order has to guard against a
  mismatch — store the chunk table at the start of the `.pack` and drop the
  `.manifest`; this needs a `DataHeader::kiVersion` bump and a matching change
  in `Engine/Source/File/PackChunks.cpp`
- 2026-12-23 claude/f4be5d6f-02b6-4ad9-a50f-2124de4d1dbe —
  Projects/ModelViewer/Source/Main.cpp:89 — leave the switch when there is no
  ImGui context as well as during text editing (`== nullptr ||` instead of
  `!= nullptr &&`); the application is created before Graphics, which owns the
  context, and destroyed after it (`Main.cpp:199-206`), so a live context means
  a live application; the only behavior change is that F3 and Q also do nothing
  while no context exists — makes unnecessary:
  Projects/ModelViewer/Source/Main.cpp:93 and :110
  (`gpModelViewerApplication != nullptr`)
- 2026-12-23 claude/f4be5d6f-02b6-4ad9-a50f-2124de4d1dbe —
  `Engine/Source/Input/Input.cpp:343` — the game's input poll and ModelViewer's
  `WM_KEYDOWN` case each read ImGui's internal `PlatformImeData.WantTextInput`
  to ask whether text is being typed — share one inline test in
  `ImGuiManager.h`
- 2026-12-23 claude/efa1885e-24e9-4996-b8e2-30d1e32873e8 —
  DataPacker/Source/ExportJobs/ExportScene.cpp:894 — the joint matrix loop
  repeats AssimpSceneDecoder.cpp:760-765 — one function beside
  `DefaultPosePosition` taking `SkeletonData` and the node worlds could serve
  both; too small for a reuse-rule finding
- 2026-12-23 claude/1b005436-ac1b-4ebc-9edd-5163eae32c89 —
  `Engine/Source/Frame/FrameUtils.h:400` — the only call of `DestroyElement`
  always passes the full `Members()` tuples of both collections as two extra
  arguments — let `DestroyElement` take the tuples from the collections itself,
  as `AddElement` does for growth
- 2026-12-23 claude/11acb270-2d22-4f1d-a7c6-037236826402 —
  `Engine/Source/Frame/IslandTerrain.h:59` — the server also compiles and fills
  island template fields only the client reads (`iTextureSlot`,
  `iTemplateArrayIndex`, `iMeshVertexCount`, `iMeshIndexCount`, and
  `mIslandCrcsByArea`), against `Engine/Source/Frame/AGENTS.md`
  `## Simulation and Visual State`; the cost is about 3 KB and one sort at
  startup — move the fields and the code that fills them into the `BT_CLIENT`
  blocks those two files already have
- 2026-12-23 claude/1efa2570-3c4c-4d2b-a827-2ada4d9f41ac —
  `Projects/TestGame/Source/Ui/Localization.h:9` — the header
  re-exports eight engine localization names into `game`, but game code uses
  only `InitializeLocalization`, once, at `Game.cpp:21` — include
  `Ui/LocalizationBase.h` there, call `engine::InitializeLocalization()`, and
  delete the header with its project and filter entries and the text describing
  it in both `Source/Ui/AGENTS.md` files and `RmlUiPlayerFacingUi.md`; keep the
  rule that a game string table waits for its first string
- 2026-12-23 claude/ff6ee0c2-a8d8-4ead-bb2f-21346688850f —
  `Engine/Data/Shaders/ShaderFunctions.h:141` — `DirectionalLighting` ends with
  the same 13 lines of light power math that make up the whole body of
  `AmbientLightingPrecomputed` (line 190), and `AmbientLighting` (line 205) has
  no caller — move `AmbientLightingPrecomputed` above `DirectionalLighting` and
  call it there, and delete `AmbientLighting`; `WaterLighting` stays separate
  because it sums three powers
- 2026-12-23 claude/20de312d-fa94-4680-b7a9-b589d0d1247c —
  DataPacker/Source/BlenderExport.h:6 — `BlenderExportDirty` reads and checks
  the whole `.BlenderExport` proof but returns only a `bool`, so
  `ExportScene::Export` (`ExportJobs/ExportScene.cpp:534`) parses the same file
  again to get the output hash; behavior is correct today — return the checked
  hash as an optional and compare the pinned GLB against it. In the same pass,
  remove `Attribution.cpp:16`'s copies of `PathLess` and `IsReparsePoint` by
  sharing the ones in `FileManager.cpp:84`, and drop the pack path argument
  `ExportJob::CheckDirty` never uses
- 2026-12-23 claude/f4be5d6f-02b6-4ad9-a50f-2124de4d1dbe —
  DataPacker/Source/ExportJobs/ExportTexture.cpp:268 — `ProcessLiveCubemap` and
  `ResolveCubemapFaceNames` (`ExportCubemapIbl.cpp:327`) each keep both ordered
  lists of six cubemap face filenames and the choice of PNG before JPG; they
  agree today — move the resolver and its tables beside `HasCubemapTag` in
  `Texture/Texture.h` and call it from both
- 2026-12-23 claude/1df16273-68dc-4a69-a7f4-a60e7c517a98 —
  `Engine/Source/Frame/Collections/CollectionController.h:42` — puffs and point
  lights each write their keyframe-to-scale-wrapper pairs twice, once in the
  interpolation callback and once at spawn (`PuffsUpdate.cpp:26` and `:66`,
  `PointLightsUpdate.cpp:41` and `:130`), so the two lists must be kept in step
  by hand — give each collection one function that returns a scaled keyframe,
  used by both; do it together with the 2026-12-21 `PuffsUpdate.cpp:66` row
- 2026-12-23 claude/20de312d-fa94-4680-b7a9-b589d0d1247c —
  Engine/Source/Network/NetworkDiscoveryScanner.cpp:84 — let `Poll` read the
  timer once and record the end of the scan in a flag that `PollDiscovery` reads
  in place of `IsScanning`; the scan could then never end between two clock
  reads, at the cost of one new flag replacing one function (optional; behavior
  stays the same) — makes unnecessary:
  Engine/Source/Network/NetworkDiscoveryScanner.cpp:93
- 2026-12-23 claude/f557aeb3-484b-4192-8843-d82f6c696923 —
  `Tools/WorktreeCli/PlanMetadata.cpp:103` — `ParsePlanBytes` returns a `bool`
  that repeats `Plan::bValid`, and both callers ignore it; behavior is correct
  today — return nothing and let `bValid` be the one result
- 2026-12-23 claude/1a1a423d-5816-4c5b-ba06-e9bac80e35be —
  `Projects/TestGame/Source/Frame/StatusChange.cpp:156` — each ship
  and missile `Spawn(SpawnInfo)` asserts its own position, while a Blaster that
  arrives outside its cell is still dropped silently — optional: assert once in
  `ApplySpawnStatusChange` and delete the per-type assertions. Costs the check
  on direct `Spawn` callers and a rewrite of the position rule in
  `Engine/Source/Frame/AGENTS.md`; the Blaster refusal must stay, because Omni
  muzzle shots reach it
- 2026-12-23 claude/1efa2570-3c4c-4d2b-a827-2ada4d9f41ac —
  Engine/Data/Shaders/ShaderGlobalLayout.h — size observation, 5,098
  bt-token-v1. The change affects only a comment.
- 2026-12-23 claude/237f78e2-c3b3-473f-b474-de05b6de36d3 — Size observation —
  Engine/Source/Agent/AgentCommandsClientGeneric.cpp:25-269,527-570 contains a
  cohesive capture lifecycle and three handlers suitable for a separate future
  extraction. File splitting is outside this change.
- 2026-12-23 claude/f78a6450-0a31-41e9-8221-45fe2cd7cb99 —
  `Engine/Source/Agent/AgentUiRegistry.h:83` — the item and window buffers,
  their counts and the read index are public, so `AgentInput` and
  `AgentCommandsClientGeneric.cpp` each pick the completed buffer themselves;
  behavior is correct today — make that storage private and hand readers one
  view of the completed items and one of the completed windows
- 2026-12-23 claude/f78a6450-0a31-41e9-8221-45fe2cd7cb99 —
  `Projects/TestGame/Source/Network/Client/ClientSession.cpp:184` —
  `ClientSession::OnServerLoad` and `Game::ResetGameState` each keep their own
  list of client state to clear, and the map fleet markers were once missing
  from the first; behavior is correct today — have the server load call
  `Game::ResetGameState` in place of its duplicate clears
- 2026-12-23 claude/cb787bdd-bb7a-46d9-a69b-98329db7c2ed —
  `Engine/Source/Profile/ProfileManager.cpp:330` — the list of root GPU timers
  is written out separately in the capture label colors, `RootMicroseconds` and
  the profile header's sum, and the capture label list lacks the UI root — keep
  one list of root timers and have all three read it
- 2026-12-23 claude/f4be5d6f-02b6-4ad9-a50f-2124de4d1dbe —
  DataPacker/Source/ExportJobs/Island/SubdivideBeachBand.cpp:109 — optional:
  run the depth loop on a scratch copy of the triangle list, only to create
  midpoints, and let the final pass split the untouched original list; its
  three-midpoint case already makes the same four children as `SplitInBand`.
  Costs one temporary index list and likely changes triangle order, so
  `MeasureIslandMeshes.js` must match, and `kiSplitVersion` and the
  `ExportIsland` version need another bump if any build has already used 10 and
  47 — makes unnecessary: SubdivideBeachBand.cpp:138 and the marker write at
  SubdivideBeachBand.cpp:182
- 2026-12-23 claude/49200d96-8e7a-4d93-90bf-840dd8a7fc71 —
  `Engine/Source/Network/NetworkMessages.h:62` — the header measures 5,481
  bt-token-v1, over the header size threshold, because the shared packet
  encode/decode visitors sit in the same file as every concrete packet layout;
  behavior is correct today — run
  `/reduce-file Engine/Source/Network/NetworkMessages.h` and consider moving the
  visitors to their own header
- 2026-12-23 claude/cb787bdd-bb7a-46d9-a69b-98329db7c2ed —
  `Engine/Data/Shaders/Debug/DebugRenderBillboard.vert:32` — debug circles have
  their own vertex shader and their own camera basis in the main uniforms, while
  debug boxes, spheres and lines share `DebugRender.vert`; behavior is correct
  today — orient the circle's transform on the CPU from the view matrix, as
  `DebugRender::Line` orients its own, then delete that shader and the two basis
  uniforms
- 2026-12-23 claude/f78a6450-0a31-41e9-8221-45fe2cd7cb99 — Size observation —
  Engine/Data/Shaders/ShaderGlobalLayout.h measures 5,048 bt-token-v1.
- 2026-12-22 claude/a6849d2f-f079-4566-a054-c5be99a1d043 —
  `Tools/WorktreeCli/GitTestFixture.cpp:897` — Remove the
  `Git_FixtureMutateState` self-test case (function, declaration at
  `SelfTestRunner.h:19`, table row at `SelfTestRunner.cpp:646`). It now only
  dirties the fixture and records nothing, and `Git_FixtureVerifyResetState`
  performs the same mutation itself before checking the reset. Cost: with one
  worker, the runner's own between-case `Reset` no longer meets a fully mutated
  fixture, though the verify case calls the same `Reset`. This is a user choice,
  because the plan snapshot (`Temp/WorktreeCliCleanupSnapshot3.md:115`) keeps
  the case and the table row is outside the session-changed regions — makes
  unnecessary: `Tools/WorktreeCli/GitTestFixture.cpp:897-900`
- 2026-12-22 claude/a6849d2f-f079-4566-a054-c5be99a1d043 —
  `Tools/WorktreeCli/PlanScheduler.cpp:502` — the four locked Plan command
  handlers each repeat the same opening steps: resolve the context, check the
  owner and session, find the scheduler root, take the lock; behavior is correct
  today — do those steps once at the command entry, as `RunLockCommand` does for
  the landing lock, and pass the handlers the resolved values
- 2026-12-22 claude/24200b19-5ac7-4690-a4da-55a7912582d3 —
  `Engine/Source/Frame/Collections/HexShields/HexShields.h:40` — every hex
  shield carries separate vertex-stage and fragment-stage hit intensities, but
  the Omnis, its only producer, always send the same value for both; behavior
  is correct today — keep one intensity array in `SyncData`, the collection,
  and `HexShieldLayout`, and read it in all three hex shield shaders, which
  drops the independent intensities that the `HexShields` `AGENTS.md` and
  `Engine/Data/Shaders/Objects/AGENTS.md` document
- 2026-12-22 claude/24200b19-5ac7-4690-a4da-55a7912582d3 —
  `Projects/TestGame/Source/Network/Server/ServerClientManager.h:8` —
  with fleet spawning moved out, `ServerClientManager` holds only the set of
  processed clients and calls that forward to `ServerFleetManager`; behavior is
  correct today — move that set and the connect, disconnect, and load-reset
  steps into `ServerFleetManager` and delete the class, which also changes the
  disconnect call in `Engine/Source/Network/Server/Server.cpp`
- 2026-12-22 claude/ff6ee0c2-a8d8-4ead-bb2f-21346688850f —
  `Engine/Source/Frame/Collections/Pushers/Pushers.h:74` — every synced pusher
  carries `kTypeDefault` and the only `ApplyPush` caller always includes it, so
  the include mask never rejects a row; behavior is correct today — delete
  `kTypeDefault` and the include mask and keep only the exclude mask, bumping
  `PushersInterpolate::kiVersion` because the stored flag bytes change, which
  rejects older saves and replays
- 2026-12-22 claude/9077a0b4-0378-4a18-9d4f-c820702eb77f —
  `Engine/Source/Graphics/Managers/TextureDescriptors.h:49` —
  `TextureBindingInfo` repeats fields that `DescriptorInfo` and
  `BindlessArrayConsumer` already hold, and its six callers copy them across one
  by one; the results are correct today — register from those two records and
  delete `TextureBindingInfo`, taking the binding number from the parameter and
  never from `DescriptorInfo::iExplicitBinding`, which is -1 for sequential
  descriptors
- 2026-12-22 claude/ee096387-0342-4bbd-9613-d95c00c4b7dd —
  `Engine/Source/Frame/Collections/Explosions/Explosions.h:126` — explosion
  rows never change after spawn except for released trail handles, yet they live
  in the Interpolate half and are copied again on every rendered frame; the
  result is correct today and the cost is unmeasured — if a client CPU profile
  shows the copy matters, move the columns to `ExplosionsPostRender`, as
  missiles do, and let `Update` read the previous frame's PostRender rows
- 2026-12-22 claude/ee096387-0342-4bbd-9613-d95c00c4b7dd —
  `Projects/TestGame/Source/Frame/Collections/Ships/FleetCoordination.cpp:266`
  — `ChooseFleetTactic` calls `EscortSlotPoint` twice per escorting Fighter per
  tick, and each call scans the previous frame's Fighters for the same count and
  slot; the results are correct today and the scans are short — count once and
  pass the count and slot to both point calculations, keeping the phase and
  sine/cosine arithmetic unchanged
- 2026-12-22 claude/6a016ffa-0030-4941-a0f7-a043048ca0b6 —
  `Engine/Data/Shaders/Particles/SquareParticlesRender.vert:49` — Square
  particles and the visible path of `FlipbookParticlesRender.vert:55` each
  build the same camera-facing quad corner, with the same guard for a camera at
  the particle; both copies are correct today — move only the world corner
  position into one `ShaderFunctions.h` helper, keeping sizing, texture
  rotation, projection, and the flipbook lighting path where they are
- 2026-12-22 claude/a6849d2f-f079-4566-a054-c5be99a1d043 —
  `Engine/Source/Input/Input.h:134` — both public `Input::RebindSlot` overloads
  are called only from `Input.cpp`, where four capture-completion branches each
  copy the capture slot, cancel the capture, and pass the slot back; behavior is
  correct today — make both overloads private and have them finish the capture
  from the stored slot, keeping the full-poll suppression and the separate
  cancellation
- 2026-12-22 claude/9077a0b4-0378-4a18-9d4f-c820702eb77f —
  `Tools/AgentHarness/HarnessLockCommands.cpp:189` — `RunHarnessLockCommand`
  reports an absent lock through two identical branches, and `claim` and `steal`
  build, write, and print the same replacement record separately; behavior is
  correct today and a merge saves about 16 lines — reject an absent lock once
  for every command but `claim`, and share the replacement write between `claim`
  and `steal`, keeping their separate failure messages
- 2026-12-22 claude/a6849d2f-f079-4566-a054-c5be99a1d043 —
  `Engine/Source/Graphics/Render/ShadowUniforms.cpp:84` — `PopulateShadowArea`
  and `PopulateLightingParameters` each publish the area blend in both their
  refresh and skip branches, although `TemporalAreaLatch::Update` returns the
  blend it also stores; behavior is correct today and a merge saves about seven
  lines — guard only the `Update` call, publish the latch's fields once after
  it, and make `Update` return nothing
- 2026-12-22 claude/a6849d2f-f079-4566-a054-c5be99a1d043 —
  `Engine/Source/Graphics/Objects/Pipeline.cpp:174` — `RecordDraw` and
  `RecordDrawIndirect` each hold their own copy of the push-constant, pipeline,
  and descriptor bind sequence `RecordBindPipelineAndDescriptors` owns, the
  indirect copy assuming one Set 1 per framebuffer; every current caller binds
  correctly — call `RecordBindPipelineAndDescriptors` from both, keeping their
  asserts, vertex binding, and draw commands
- 2026-12-22 claude/6a016ffa-0030-4941-a0f7-a043048ca0b6 —
  `Engine/Source/Frame/Collections/AreaLights/AreaLightsUpdate.cpp:17` — `Sync`
  rewrites the light's type every frame although `Add` already set it, the
  column is copied from frame to frame, and no caller changes it, so all four
  owners name the type twice; no mismatch or measured cost was found — delete
  `SyncData::iTypeIndex`, its three initializers, and the `SyncFighterBeam` type
  parameter, as `PointLights` and `HexShields` already do without
- 2026-12-22 claude/ee096387-0342-4bbd-9613-d95c00c4b7dd —
  `Projects/TestGame/Source/Frame/Collections/Fighters/Fighters.cpp:623`
  — the Seek and Destroy and random-spawn branches of
  `FightersPostRender::Update` repeat the same `ChooseAttackTactic` call and the
  same aim and steering steps, although their documents say both attack alike;
  behavior is correct today and a merge saves about six lines — merge the two
  branches when this steering next changes, keeping the fleet-only roaming and
  cone-gated acceleration and the random-only return to an island
- 2026-12-22 claude/6a016ffa-0030-4941-a0f7-a043048ca0b6 —
  `Engine/Data/Shaders/Lighting/LightingSpread.frag:123` — interpolates
  directionality and distance falloff per fragment, although
  `LightingUniforms.cpp` already interpolates distance falloff from the same
  pass fraction to compute the normalization, so the falloff weights and their
  normalization have two owners; no mismatch or GPU cost was found — publish
  both finished values per pass and delete the four endpoint fields when
  `GlobalLayout` next changes for lighting spread
- 2026-12-22 claude/ff6ee0c2-a8d8-4ead-bb2f-21346688850f —
  `Engine/Source/Audio/AudioManager.cpp:125` — `ConfigureLiveGraph` and
  `AttemptSilentEngineRecovery` each hold their own copy of the live-graph
  sequence that skips a native-rate graph, tries the pinned format, and falls
  back to the device default, differing only in endpoint, reset-notification
  flag, and log text — share that sequence in one private function taking the
  endpoint, and keep the pinned-first device-loss reset separate
- 2026-12-22 claude/a6849d2f-f079-4566-a054-c5be99a1d043 —
  `Engine/Data/Shaders/Water/Water.frag:271` — recomputes the clamped depth
  factor that `ComposeWaterSpecular` already returned and line 181 already read,
  so the depth curve has two owners — use `fReflectionTerrainMultiplier` in
  place of `fDepthAttenuation` and keep both multiplications, which preserves
  the current pixels
- 2026-12-21 claude/92933b68-cb14-42cc-b53f-f4b47e8fd00b —
  `Engine/Source/Frame/Collections/Puffs/PuffsUpdate.cpp:66` — make a scale
  wrapper required for every used keyframe of a puff or point-light controller,
  as all 9 registrations already do, and change both collections together so
  they stay parallel; this code predates the session and lies outside its
  changed regions — makes unnecessary: the null checks at PuffsUpdate.cpp:28,
  32, 66, 67 and PointLightsUpdate.cpp:43, 47, 51, 55, 130-133
- 2026-12-21 claude/92933b68-cb14-42cc-b53f-f4b47e8fd00b —
  `Engine/Source/Frame/Collections/WindTrails/WindTrailsRender.cpp:149` — writes
  white to the quad's `uiColor`, which no shader on the wind trail pipelines
  reads — delete the write
- 2026-12-21 claude/856b219c-d4fd-4265-a6f4-d5204098772d —
  `Common/Log/DiagnosticLog.h:42` — `FILE_LOG`, `FILE_LOG_INIT`,
  `gpDiagnosticLogs`, `kDiagnosticLogCount`, the `Singleton` base, and the
  constructor's index have no consumer, because `ProfileManager` owns the only
  `DiagnosticLog` and writes to it directly — remove them, drop the index
  argument at `Engine/Source/Profile/ProfileManager.cpp:68`, and correct the
  `FILE_LOG` mention at `Common/Log/Log.h:38`
- 2026-12-21 claude/4175ff28-811f-422e-93c1-9941417e070e —
  `DataPacker/Source/ExportJobs/ExportHitShape.cpp:127` — the
  `!stripEdges.empty()` guard around the strip `InflatePaths` call and the
  covered `Difference` no longer changes behavior, because every triangle now
  pushes its longest edge and both Clipper2 calls return empty on empty input —
  drop the guard and the indentation it adds
- 2026-12-21 claude/ea1d0af6-49a7-4a47-b58b-b9d6732e1332 —
  `DataPacker/Source/ExportJobs/ExportHitShape.cpp:131` — `if (!strips.empty())`
  guards the covered/uncovered block, but every triangle now pushes a strip, so
  `strips` is empty only when there is no triangle and the block then does
  nothing — drop the guard and run the block unconditionally
- 2026-12-19 claude/5d761472-733c-4631-9578-2b480d308329 —
  `DataPacker/Source/ExportJobs/Scene/GltfSceneDecoder.cpp:219` — have
  `InsertNormalizationRootNode` reject an animation channel with no target node
  along with the out-of-range ones, so one place checks every channel target;
  such a model still fails, but with the "references node -1" error — makes
  unnecessary: `GltfSceneDecoder.cpp:219`, `SceneAnimationLoader.cpp:246` (the
  negative-target case), `SceneAnimationLoader.cpp:247-250`
- 2026-12-19 claude/a855f087-b0ce-4d18-9972-41739560c1d2 —
  `Engine/Source/Graphics/AnimationData.cpp:149` — require every clip to be
  longer than zero, failing the export in the glTF path as the Assimp path
  already does (`AssimpSceneDecoder.cpp:530`) and rejecting `0.0f` in
  `AnimationData::Load`; the cost is that a single-pose glTF clip could no
  longer be packed, which commit fc1b02879 deliberately kept valid and the Plan
  puts out of scope; the only two animated TestGame `scene.gltf` files last
  2.04 s and 6.67 s — makes unnecessary:
  `Engine/Source/Graphics/AnimationData.cpp:229-233` and the zero test at
  `Projects/ModelViewer/Source/ModelViewerApplication.cpp:435`
- 2026-12-19 claude/a855f087-b0ce-4d18-9972-41739560c1d2 —
  `Projects/TestGame/Source/Frame/Collections/Ships/ShipModels.h:11`
  — remove the ship animation clocks (`pAnimationTimes` in Omnis, Fighters,
  Battleships, and Wrecks) until a ship model has an animation, because no
  current ship model does and the clocks never advance; this changes Collection
  layout, so it needs its own change with any version bump that layout requires
  — makes unnecessary: `Engine/Source/Graphics/AnimationData.cpp:229-233`,
  `Engine/Source/Graphics/AnimationData.cpp:502-506`,
  `Projects/TestGame/Source/Frame/Collections/Omnis/OmnisUpdate.cpp:46-49,103-109`,
  and the matching Battleships and Fighters lookups
- 2026-12-19 claude/a855f087-b0ce-4d18-9972-41739560c1d2 —
  `Projects/TestGame/Source/Frame/Collections/Battleships/BattleshipsRender.cpp:66`
  — this file, `FightersRender.cpp:55`, and `OmnisRender.cpp:104` each repeat
  the find-or-null animation lookup that `engine::FindAnimationData` provides —
  call `engine::FindAnimationData` in all three
- 2026-12-19 claude/5d761472-733c-4631-9578-2b480d308329 —
  DataPacker/Source/ExportJobs/ExportTexture.cpp:8 — `ExportTexture::Handles`
  and `ExportTexture::Export` repeat the intermediate texture suffixes in
  several hand-kept lists — keep one list of intermediate formats beside
  `TextureIntermediateSuffix` with a lookup from extension to format, and have
  matching, raw routing, and format selection all read it
- 2026-12-19 claude/cc52800f-17aa-4634-bd9f-5976f4add189 —
  DataPacker/Source/ExportJobs/Texture/Texture.cpp:767 — have both IBL cubemap
  writers (`ExportCubemapIbl.cpp:510,558`) write the same magic-prefixed header
  as `Texture::Save`, so one header layout exists; this changes an on-disk
  format, needs a `kiCubemapIblFingerprintVersion` bump, and means regenerating
  the tracked `.R16G16B16A16_SFLOAT` files and their `.IblExport` proofs — makes
  unnecessary: the magic-less header branch at `Texture.cpp:773-778` and the
  two-layout `bHadMagic` distinction at `Texture.h:81`
- 2026-12-18 agy/848a2576-486b-41e3-bb45-721164659197 — Size observation —
  DataPacker/Source/ExportJobs/Island/BeachPass.cpp:877 — the shoreline segment
  and signed-distance implementation forms a cohesive potential follow-up split
  from beach profile processing.
- 2026-12-18 agy/1914e456-77ef-4352-9577-619226b7ffc0 —
  DataPacker/Source/ExportJobs/ExportIsland.cpp:985 — Load, validate, and hash
  BeachColorTuning.json once into memory during BakeIslandIntermediates
  (matching how Main.cpp loads TuningConstants.json once before exports) and
  read that immutable in-memory tuning struct and fingerprint in
  PublishedIslandBake and ExportIsland instead of re-reading
  BeachColorTuning.json from disk on every fingerprint and leaf export — makes
  unnecessary: DataPacker/Source/ExportJobs/ExportIsland.cpp:985,
  DataPacker/Source/ExportJobs/ExportIsland.cpp:836
- 2026-12-18 agy/1914e456-77ef-4352-9577-619226b7ffc0 — Size observation
  DataPacker/Source/ExportJobs/Island/BeachPass.cpp:13 — The field descriptors,
  authored JSON reader and fingerprint form a cohesive extraction candidate
  separate from beach processing.
- 2026-12-18 agy/3adbab00-30a8-4f12-94a0-60843cb9a0df —
  Common/StringUtils.cpp:59 — Bound Utf8CutSize's backward continuation-byte
  scan to at most 3 bytes (matching UTF-8's 4-byte maximum code-point length)
  so it always returns at least iMaximumSize - 3 on malformed runs instead of
  walking back to 0 — makes unnecessary: Common/Log/Log.cpp:76
- 2026-12-18 agy/bc75f221-c235-4205-8972-52fdd7da44cf — Size observation —
  DataPacker/Source/ExportJobs/ExportIsland.cpp:659-759 contains a cohesive
  thumbnail decoding and averaging pair suitable for a separate manager
  follow-up.
- 2026-12-17 agy/73d20e79-0c5e-4818-b91c-0149ae96e9b7 —
  DataPacker/Source/BlenderExport.cpp:155 — validate the canonical source
  against the input roots with `RequireInputRootPath(canonicalSource)` at the
  start of `FindBlenderCandidateImages` (matching `ExportBlenderScene.py`'s
  `main()` and preventing an out-of-root symlinked source from walking an
  external directory tree during `BlenderExportContentKeyInput`) — makes
  unnecessary: DataPacker/Source/BlenderExport.cpp:217
- 2026-12-15 agy/23856179-283d-46db-bbba-2715c5cb510e — Size observation
  DataPacker/Source/ExportJobs/ExportShader.cpp:26–298 — The shaderc loader and
  include callbacks form a cohesive extraction candidate for separate follow-up.
- 2026-12-11 claude/5349d1f1-947a-4c77-9800-7ea741dc7c42 —
  DataPacker/Source/ExportJobs/ExportShader.cpp:680 — have
  UpdateCacheMetadata write each dependency path's UTF-16 bytes
  (generic_wstring) instead of its UTF-8 bytes (generic_string), and have
  ReadDependencyMetadata build the path from a std::wstring, which does no
  code-page conversion and cannot throw; this also removes the throw
  generic_string raises on an unpaired surrogate, and the record format change
  needs no second bump because this change already moves
  kiDependencyMetadataVersion to 3 — makes unnecessary:
  DataPacker/Source/ExportJobs/ExportShader.cpp:434-442
- 2026-12-11 claude/95cff309-b325-436b-8bce-e0ac49c106e8 —
  DataPacker/Source/ExportJobs/ExportShader.cpp:612 — decode the whole
  dependency text from the system ANSI code page to wide text once in
  ParseDependencyFile, then compare input roots and split tokens on the wide
  text. That removes EncodeSystemAnsi and replaces two per-token conversions
  with one. The length and invalid-text checks then run once per file instead
  of once per token — makes unnecessary: ExportShader.cpp:502,
  ExportShader.cpp:504 (EncodeSystemAnsi as a whole), and the per-token
  repeats of :511/:516
- 2026-12-11 claude/95cff309-b325-436b-8bce-e0ac49c106e8 —
  DataPacker/Source/ExportJobs/ExportShader.cpp:574 — Collect shader include
  dependencies inside DataPacker (for example with shaderc's library
  include-resolver callback, which gives wide paths directly) instead of
  parsing glslc's ANSI -MD file. ExportJobs/AGENTS.md ## Shader Dependencies
  would need rewording. — makes unnecessary: ExportShader.cpp:487-516
  (code-page query and ANSI encode/decode checks), 523 prefix encoding, and the
  root-prefix/whitespace delimiting heuristics at 542-616
- 2026-12-11 claude/ddf5955a-927e-4945-a074-f29097927039 —
  DataPacker/Source/Main.cpp - 16492/10000 bt-token-v1 - pack lock preflight
  and pending pack publication form a cohesive extraction.
- 2026-12-11 claude/d46ea26a-8534-4e3f-8b90-4a513fb16d79 —
  DataPacker/Source/Main.cpp — 16498/10000 bt-token-v1 — manifest and pack
  publication with retry and lock handling.
- 2026-12-11 claude/d46ea26a-8534-4e3f-8b90-4a513fb16d79 —
  DataPacker/Source/ExportJobs/ExportIsland.cpp — 15269/10000 bt-token-v1 —
  island texture encoding and beach material processing.
- 2026-12-11 claude/d46ea26a-8534-4e3f-8b90-4a513fb16d79 —
  DataPacker/Source/ExportJobs/ExportScene.cpp — 11013/10000 bt-token-v1 —
  scene pre-export processing and generated-output publication.
- 2026-12-11 claude/d46ea26a-8534-4e3f-8b90-4a513fb16d79 —
  DataPacker/Source/ExportJobs/Island/BakeRoute.cpp — 10091/10000 bt-token-v1
  — raw Gaea elevation and ambient-occlusion readers.
- 2026-12-11 claude/5349d1f1-947a-4c77-9800-7ea741dc7c42 —
  DataPacker/Source/Main.cpp - 16,486/10,000 bt-token-v1 - ReadTuningConstants
  and its private schema checks form a cohesive split.
- 2026-12-11 claude/e906c07a-55e1-4312-8be9-736ee93549ea —
  Engine/Source/Graphics/Managers/CommandBufferRecordMain.cpp:529 —
  RecordWaterFoam could track one square layer side and drop the iHeight
  clamps left from the old 2:1 texture.
- 2026-12-11 claude/e906c07a-55e1-4312-8be9-736ee93549ea —
  Engine/Source/Graphics/Managers/RenderTargetTextures.cpp - 10,828/10,000
  bt-token-v1 - water displacement, FFT, and foam creation form a cohesive
  resource group.
- 2026-12-11 claude/e906c07a-55e1-4312-8be9-736ee93549ea —
  Engine/Source/Graphics/Managers/CommandBufferRecordMain.cpp - 10,617
  bt-token-v1 - water FFT, displacement and foam form one cohesive recording
  group.
- 2026-12-10 claude/808d0c22-0e30-4efd-98f0-2cf1d199a62d —
  Engine/Source/Graphics/Render/WaterUniforms.cpp:423 — the clamped linear
  camera-height fade (start/end, span floored by std::max) is written out again
  at WaterMainUniforms.cpp:166 and WaterFftUniforms.cpp:51 — one shared water
  fade helper taking framing, start, and end.
- 2026-12-10 claude/9f082500-6a6e-4117-9f3b-e7342bebf155 — Common/StringUtils.cpp:26 — make every producer of text passed to common::Utf8ToWide emit UTF-8 (path::u8string or a UTF-8 path formatter instead of the ANSI-code-page path::string() in DataPacker report text and in exception messages that reach ShowStartupError), so the function only ever sees UTF-8 and the second ANSI decode of the whole text has no input left — makes unnecessary: Common/StringUtils.cpp:26-30
- 2026-12-10 claude/b55c5e76-d5f9-487d-bdc0-8374f873fb73 — DataPacker/Source/ExportJobs/Island/BeachPass.cpp:647 — when bEncodeTextures is set, size duneWeight to zeros before the early return so it always matches colorWeight's size — makes unnecessary: DataPacker/Source/ExportJobs/ExportIsland.cpp:428
- 2026-12-10 claude/b55c5e76-d5f9-487d-bdc0-8374f873fb73 — DataPacker/Source/ExportJobs/ExportIsland.cpp - 15321/10000 bt-token-v1. Texture synchronization and encoding form a cohesive split from chunk construction.
- 2026-12-10 claude/b55c5e76-d5f9-487d-bdc0-8374f873fb73 — DataPacker/Source/ExportJobs/Island/BeachPass.cpp - 12208/10000 bt-token-v1. The signed shore-distance transform forms a cohesive split from the beach pass.

- 2026-12-10 claude/c127c108-dad2-49f1-a720-594c77854adc — DataPacker/Source/Main.cpp - 15384/10000 bt-token-v1 - tuning input and header generation form a cohesive split already recorded in round 1.
- 2026-12-10 claude/c127c108-dad2-49f1-a720-594c77854adc — DataPacker/Source/ExportJobs/ExportIsland.cpp - 13987/10000 bt-token-v1 - payload construction forms a cohesive split already recorded in round 1.
