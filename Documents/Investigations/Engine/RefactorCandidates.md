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
under `## Entries`, so the newest rows are at the top and main reads only the
top of the file. A session reviewing the log removes each row it handles.

## Entries

- 2026-12-07 claude/134b5f15-dd4e-48a2-8ad1-5665009182bc — Size observation —
  Engine/Data/Shaders/Water/Water.frag measures 6,648 bt-token-v1, over the
  ~5,000 threshold; it was already over at Baseline, and the `water.` prefixes
  made it slightly larger; splitting it into ShaderFunctions.h or a *Common.h
  file is follow-up work
- 2026-12-07 claude/7a73b731-747a-45c1-ad01-f1e90d7aa7fd — size observation —
  Engine/Data/Shaders/Water/Water.frag is 6534 bt-token-v1, above the ~5000
  threshold; this was already true before the change; splitting it via
  ShaderFunctions.h or a Water *Common.h is follow-up work
- 2026-12-07 agy/bbd09e02-9e89-46fe-8f59-a4e60e16bcd9 — Size observation:
  Engine/Data/Shaders/Terrain/Terrain.frag is 5,610 bt-token-v1 (337 lines, over
  ~5,000 threshold); splitting via ShaderFunctions.h/*Common.h is follow-up
  work.
- 2026-12-07 agy/bbd09e02-9e89-46fe-8f59-a4e60e16bcd9 — Size observation:
  Engine/Data/Shaders/Water/Water.frag is 6,558 bt-token-v1 (392 lines, over
  ~5,000 threshold); splitting via ShaderFunctions.h/*Common.h is follow-up
  work.
- 2026-12-07 agy/bbd09e02-9e89-46fe-8f59-a4e60e16bcd9 — Size observation:
  Engine/Data/Shaders/ShaderGlobalLayout.h is 7,039 bt-token-v1 (424 lines,
  dual-language shared header over ~5,000 threshold).
- 2026-12-07 claude/76808dfb-cfc2-40af-94db-f0beb0b96ea1 — size observation —
  Engine/Data/Shaders/ShaderGlobalLayout.h is 7039 bt-token-v1, over the ~5,000
  shader threshold (existed before this change; splitting it is follow-up work,
  not this change)
- 2026-12-06 claude/8085c48e-cf1a-43a2-9de2-bfaaa4ec6150 — size observation —
  Engine/Data/Shaders/Terrain/Terrain.frag is 5615 bt-token-v1, over the ~5,000
  threshold; splitting it through ShaderFunctions.h or a Terrain *Common.h is
  follow-up work
- 2026-12-06 claude/e31f1b2f-796d-4401-bc7d-49712a5b0eda — Size observation -
  Engine/Source/Graphics/Render/WaterUniforms.cpp:290 - 13,998/10,000
  bt-token-v1. Retained-foam preparation and history form a cohesive split
  candidate.

- 2026-12-06 claude/e31f1b2f-796d-4401-bc7d-49712a5b0eda — Size observations
  (bt-token-v1) - ShaderGlobalLayout.h 7,007 and Water.frag 6,555.

- 2026-12-06 claude/7c018e76-027f-4c43-80d2-a69854574f41 — Size observation:
  Projects/ModelViewer/Source/ModelViewerApplication.cpp - 17,289/10,000
  bt-token-v1 - the lighting controls, comparison state, and preset I/O share
  one descriptor table and form a cohesive extraction candidate.

- 2026-12-06 claude/7c018e76-027f-4c43-80d2-a69854574f41 —
  Engine/Source/Ui/WrapperBase.h:127 — have engine::Wrapper::Set(float) keep
  mfCurrent when given a non-finite value, so every UI write path rejects
  NaN/inf at the one sink instead of at each SliderFloat call site (outside the
  approved plan: snapshot `## Out of scope` excludes changing Wrapper::Set) —
  makes unnecessary: Engine/Source/Ui/MenuUtils.cpp:66,
  Projects/ModelViewer/Source/ModelViewerApplication.cpp:1062, :1175,
  Engine/Source/Ui/Screens/TweaksScreen/TweaksScreen.cpp:215
- 2026-12-06 claude/16858ab0-db14-4272-8192-03e779e90333 — Size observation:
  Engine/Data/Shaders/Water/Water.frag measures 6,768 bt-token-v1, above the
  shader size observation threshold.

- 2026-12-06 claude/cab45207-784e-432c-ac42-392412ac3255 — Size observation:
  Engine/Source/Graphics/Render/GlobalUniforms.cpp:531 measures 11,515/10,000
  bt-token-v1. The cohesive PopulateTerrainParameters split is already
  recorded in the 2026-12-04 agy/ba4ef7a2 row below.

- 2026-12-06 claude/cab45207-784e-432c-ac42-392412ac3255 — Size observation:
  Engine/Data/Shaders/Terrain/Terrain.frag measures 5,200 bt-token-v1.

- 2026-12-06 claude/cab45207-784e-432c-ac42-392412ac3255 — Size observation:
  Engine/Data/Shaders/ShaderGlobalLayout.h measures 6,962 bt-token-v1.

- 2026-12-06 claude/e31f1b2f-796d-4401-bc7d-49712a5b0eda — Size observation:
  Engine/Data/Shaders/Water/Water.frag measures 6,785 bt-token-v1.

- 2026-12-05 agy/53172e16-3a61-4aa5-96be-c0cfc8d1fdfd — Size observation:
  Engine/Data/Shaders/ShaderGlobalLayout.h measures 7,005 bt-token-v1.

- 2026-12-05 agy/53172e16-3a61-4aa5-96be-c0cfc8d1fdfd — Size observation:
  Engine/Data/Shaders/Terrain/Terrain.frag measures 5,388 bt-token-v1.

- 2026-12-05 claude/e88f9b72-7da6-4342-9d35-15180a808f2f — Size observation:
  Engine/Source/Graphics/Render/WaterUniforms.cpp:855 - 13950/10000
  bt-token-v1 - The main-pass water publication and its Gerstner staging form
  a cohesive split from global water publication, with beach bounds and foam
  emission shared by both.
- 2026-12-05 claude/e88f9b72-7da6-4342-9d35-15180a808f2f — Size observation -
  Engine/Data/Shaders/Water/Water.frag is 6,550 bt-token-v1, above the review
  threshold of approximately 5,000.
- 2026-12-05 agy/02e1138b-6ff8-4bf5-b2de-4f0beb4e10bd — Size observation:
  Engine/Source/Graphics/Render/WaterUniforms.cpp:49 — 13,768/10,000
  bt-token-v1 — the beach clock and reduced-UV publication form a cohesive
  split with their camera-cell and continuity state.

- 2026-12-05 claude/b7b04f2a-1867-4010-b1b6-6e22790dec7f — Size observation -
  Tools/WorktreeCli/PlanScheduler.cpp:337 - 16,090 bt-token-v1. Claim-record
  validation, storage, and healing form a cohesive split from command dispatch
  and selection.
- 2026-12-05 agy/8dbf6d4f-684d-478a-9344-4fab3e30b220 — Size observation:
  Engine/Source/Network/Client/Client.cpp — 10,801/10,000 bt-token-v1 —
  coordinate packet receipt and per-slot ACK tracking form a cohesive
  extraction boundary.
- 2026-12-05 agy/b4104aa2-fc3f-41d9-9931-f781b2e50706 — Size observation —
  Engine/Source/Graphics/Render/WaterUniforms.cpp:390 — 13,862/10,000
  bt-token-v1 — Retained foam history publication is a cohesive split.
- 2026-12-05 agy/b4104aa2-fc3f-41d9-9931-f781b2e50706 — Size observations in
  bt-token-v1 are Engine/Data/Shaders/ShaderGlobalLayout.h at 6,850 and
  Engine/Data/Shaders/Water/Water.frag at 6,823.
- 2026-12-04 agy/db9a5ede-f3e5-4ef7-8ec0-b07b4c8a2148 — Size observation —
  Engine/Source/Graphics/Render/WaterUniforms.cpp:325 — 12,362 bt-token-v1.
  Retained foam history publication is a cohesive split candidate.
- 2026-12-04 agy/db9a5ede-f3e5-4ef7-8ec0-b07b4c8a2148 — Size observations in
  bt-token-v1 are ShaderGlobalLayout.h at 6,256, Water.frag at 5,755, and
  Terrain.frag at 5,255.
- 2026-12-04 agy/ba4ef7a2-2e33-445b-99bb-cd6b24aa0773 — Size observation —
  Engine/Source/Graphics/Render/GlobalUniforms.cpp:531 — 10,795 bt-token-v1.
  PopulateTerrainParameters is a cohesive split candidate.
- 2026-12-04 agy/ba4ef7a2-2e33-445b-99bb-cd6b24aa0773 — Size observation —
  Engine/Data/Shaders/ShaderGlobalLayout.h measures 5,607 bt-token-v1.
- 2026-12-03 agy/ce54549d-0cc9-4ec0-92f6-b6883393dad7 — Size observation —
  Engine/Source/Graphics/Managers/CommandBufferRecordMain.cpp:489 —
  10,432/10,000 bt-token-v1 — water FFT, displacement, and foam recording form
  a cohesive split.
- 2026-12-03 agy/ce54549d-0cc9-4ec0-92f6-b6883393dad7 — Size observation —
  Engine/Source/Graphics/Managers/RenderTargetTextures.cpp:500 — 10,202/10,000
  bt-token-v1 — lighting texture, framebuffer, and history lifecycle forms a
  cohesive split.
- 2026-12-03 agy/ce54549d-0cc9-4ec0-92f6-b6883393dad7 — Measure-Tokens reported
  2,740 for LightingSpread.frag and 5,316 for ShaderGlobalLayout.h. The shared
  header exceeds the review size threshold.
- 2026-12-03 agy/3e9cb568-be3f-4f23-af51-112426474c77 — Size observation —
  DataPacker/Source/ExportJobs/ExportIsland.cpp:413 — 11,116/10,000 bt-token-v1
  — BC texture encoding and its helpers form a cohesive unit that could move
  out of the island payload exporter.
- 2026-12-03 agy/539f7e94-45d4-452e-92cc-e68dbfa0095f — Size observation —
  Engine/Source/GameBase.cpp:780 — 10,416/10,000 bt-token-v1 — Camera
  selection, render dispatch, and retained-effect reset form a cohesive client
  rendering responsibility.
- 2026-12-02 agy/8a23eaef-ff2f-45ba-aa9d-3946593145a0 — Size observation —
  Engine/Source/Network/Server/Server.cpp — 11,258/10,000 bt-token-v1 —
  Player-name file encoding and I/O form a cohesive split from connection state
  and packet dispatch.
- 2026-12-02 agy/4282b7e6-f6cf-45c3-abfd-367909c6d682 — Size observation:
  Engine/Data/Shaders/Water/Water.frag measures 5,505 bt-token-v1 tokens, above
  the review's size threshold.
- 2026-12-02 agy/4fc235ce-62a7-44a6-bca4-0459ef459bf5 —
  Engine/Source/Graphics/Render/LightingUniforms.cpp:162 — Replace vec2
  f2WeightSumInverse with float fWeightSumInverse in
  SpreadPassNormalizationLayout (GlobalLayout uses layout(scalar), so no
  16-byte padding is required) and read the scalar directly in
  LightingSpread.frag — makes unnecessary:
  Engine/Source/Graphics/Render/LightingUniforms.cpp:162
- 2026-12-02 agy/c1e302b8-50a3-4b06-b90e-197532698f9e — size observation:
  Projects/BrokenEngineSandbox/Source/Frame/Collections/Fighters/Fighters.cpp:537
  — 10,652/10,000 bt-token-v1 — FightersPostRender::Update is a cohesive split
  candidate.
- 2026-11-29 agy/008b2f34-64cc-461c-85d1-4545ab204663 — Size observation —
  Projects/BrokenEngineSandbox/Source/Frame/Collections/Fighters/Fighters.cpp:750
  — 10,119/10,000 bt-token-v1 — The paired LogDifferences implementations form a
  cohesive diagnostics split.
- 2026-11-26 agy/b4fa1a59-32a9-406a-bc97-2a13634c6bdc —
  Projects/ModelViewer/Source/ModelViewerApplication.cpp — 17,307/10,000
  bt-token-v1 — island selection and flight-body updates form a cohesive
  responsibility.
- 2026-11-26 agy/b4fa1a59-32a9-406a-bc97-2a13634c6bdc —
  Engine/Source/Graphics/Render/GlobalUniforms.cpp — 10,101/10,000 bt-token-v1
  — shadow uniform publication forms a cohesive block under
  PopulateShadowParameters.
- 2026-11-25 agy/67048fc4-9412-489e-bec4-ad39620046af — Size observation:
  Engine/Source/Graphics/Render/GlobalUniforms.cpp:242 — 10,119/10,000
  bt-token-v1 — its five consecutive shadow-population functions form a
  cohesive candidate for a separate shadow-uniform implementation file.
- 2026-11-25 agy/67048fc4-9412-489e-bec4-ad39620046af — Size observation:
  Engine/Source/Graphics/Render/GlobalUniforms.cpp — 10,456/10,000 bt-token-v1
  — the smoke swirl, wind, and curl time offsets adjacent to base-height
  publication form a cohesive block for SmokeUniforms.cpp.
- 2026-11-25 agy/67048fc4-9412-489e-bec4-ad39620046af — Size observation —
  Engine/Data/Shaders/ShaderGlobalLayout.h measures 5,238 bt-token-v1, the only
  reviewed file above 5,000.
- 2026-11-25 agy/1dfed8ef-db5a-4dd6-8c28-98737a8d519e —
  Projects/BrokenEngineSandbox/Source/Input/GameKeybinds.cpp:78 — Have both
  loaders share the existing sequence of header, exact-length, EOF,
  key-validity, and duplicate checks. Each loader can keep its own versioned
  file type and publish its table only after the shared read succeeds. This
  removes the second implementation of those checks.
- 2026-11-25 agy/3ec6e101-2641-4d39-887d-7da8d04df722 —
  Projects/BrokenEngineSandbox/Source/Game.cpp:157 — Share the selected ship's
  coordinate lookup across camera shake, tracking, and reconciliation. Let each
  caller supply its existing fallback coordinate. — makes unnecessary: the
  repeated ownership checks at
  Projects/BrokenEngineSandbox/Source/Graphics/Camera.cpp:80 and
  Projects/BrokenEngineSandbox/Source/Network/Client/ClientReconciler.cpp:36
- 2026-11-25 agy/3ec6e101-2641-4d39-887d-7da8d04df722 — Size observation:
  Engine/Source/Agent/AgentCommandsClientGeneric.cpp — 11,797/10,000 bt-token-v1
  — key parsing and scripted UI input commands form a cohesive group.
- 2026-11-25 agy/d7526070-354e-4684-946f-69451661d537 —
  Engine/Source/Frame/Collections/HexShields/HexShieldsRender.cpp:29 — Size the
  shield buffer from the same renderable cells the draw visits, counting the
  camera cell once. That makes the reserved capacity an upper bound on emitted
  shields — makes unnecessary:
  Engine/Source/Frame/Collections/HexShields/HexShieldsRender.cpp:57
- 2026-11-25 agy/d7526070-354e-4684-946f-69451661d537 —
  Engine/Source/Graphics/Render/LightingUniforms.cpp:336 — Compute the
  zero-or-one refresh count once and use it for both the spread instance count
  and the compute dispatch Z count — makes unnecessary:
  Engine/Source/Graphics/Render/LightingUniforms.cpp:351
- 2026-11-25 agy/d7526070-354e-4684-946f-69451661d537 — Size observation at
  Engine/Data/Shaders/ShaderGlobalLayout.h — 5,405 bt-token-v1, above the
  review skill’s approximate 5,000-token threshold.
- 2026-11-25 agy/3fbdabf7-211b-4353-93ea-b970b8e32e36 — Size observation —
  `Tools/WorktreeCli/PlanScheduler.cpp` measures 12,164/10,000 `bt-token-v1` —
  claim-record validation, lookup, and healing form a cohesive follow-up split.
- 2026-11-24 agy/7d3e43fa-1ef7-4ffe-9344-2e2e7dc7393b —
  Projects/BrokenEngineSandbox/Source/Frame/Collections/Battleships/Battleships.cpp:436
  — Place terrain bounce immediately after pusher response inside the existing
  live-ship branch — makes unnecessary: Battleships.cpp:500.
- 2026-11-24 agy/7d3e43fa-1ef7-4ffe-9344-2e2e7dc7393b —
  Projects/BrokenEngineSandbox/Source/Frame/Collections/Fighters/Fighters.cpp:666
  — Place terrain bounce immediately after knockback inside the existing
  dying-ship branch. Keep the live Fighter’s terrain rise after the X correction
  — makes unnecessary: Fighters.cpp:669.
- 2026-11-24 agy/7d3e43fa-1ef7-4ffe-9344-2e2e7dc7393b — Size observation:
  `Engine/Data/Shaders/ShaderGlobalLayout.h` is 5557 `bt-token-v1` (over
  ~5,000); splitting is follow-up work.
- 2026-11-24 agy/c8b8acf3-a87f-45e0-b77c-5c12d7bd857c — Engine/Source/Network/Client/ReconcileReplayTick.cpp:90 — Check remaining capacity in the full-replay loop before each tick, so an injected full state can reset the budget. Both catch-up loops already enforce their budgets, which would let the shared tick function return void. — makes unnecessary: the success assertion at Engine/Source/Network/Client/ReconcileReplayTick.cpp:273
- 2026-11-24 agy/9242e034-2cbe-469a-98a8-faf3a29768e1 — Size observation — Engine/Data/Shaders/ShaderGlobalLayout.h measures 5,467 `bt-token-v1`.
- 2026-11-23 agy/0dd9242c-5f71-4111-812c-71056a74cb82 — Size observation — Measure-Tokens.ps1 reports 5,448 bt-token-v1 for Engine/Data/Shaders/ShaderGlobalLayout.h, above the skill’s approximate 5,000-token threshold.
