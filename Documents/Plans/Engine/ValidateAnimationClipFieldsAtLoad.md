<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-18T22:06:37.346Z","dependsOn":[],"tier":3} -->
# Validate AnimationClip Name and Duration at Pack Load

## Context

`AnimationData::Load` (`Engine/Source/Graphics/AnimationData.cpp:144-151`)
validates each packed `common::AnimationClip`'s `uiChannelStart` and
`uiChannelCount` against `mHeader.uiChannelCount`, but does not validate
`AnimationClip::pcName` or `AnimationClip::fDuration`
(`Common/DataFile.h:169-176`, referenced through `AnimationData::mpAnimations`
at `Engine/Source/Graphics/AnimationData.h:42`):

1. **Unterminated `pcName`**: `common::AnimationClip::pcName` is a fixed
   `char[common::AnimationClip::kiMaxNameLength]` array (64 bytes). If a corrupt
   `.pack` chunk omits a NUL byte within those 64 bytes, runtime C-string
   consumers — such as
   `Projects/ModelViewer/Source/Agent/AgentCommands.cpp:50,94` and
   `Projects/ModelViewer/Source/ModelViewerUi.cpp:215,229` — read past
   `pcName` into adjacent `AnimationClip` fields (`fDuration`, `uiChannelStart`,
   `uiChannelCount`) or subsequent pack memory during comparison, formatting,
   and UI rendering.
2. **Non-finite or negative `fDuration`**: `AnimationData::Load` accepts
   negative, `NaN`, or infinite `fDuration` values unchecked. Downstream
   consumers either compute `std::fmod` against an invalid duration
   (`AnimationData::AdvanceLoopingTime` at
   `Engine/Source/Graphics/AnimationData.cpp:224-233`) or clamp with
   `std::max(0.0f, fDuration)`
   (`Projects/ModelViewer/Source/Agent/AgentCommands.cpp:227,241`), silently
   substituting zero for a corrupt negative duration instead of rejecting the
   corrupt chunk.

Both gaps violate `Engine/Source/File/AGENTS.md` `## Packed Assets` (corrupt
runtime `.pack` chunks must fail hard at load time rather than soft-failing or
substituting a placeholder) and `Engine/Source/Graphics/AGENTS.md`
`## Assets and Capture` (validate pack-derived fields before use). Both checks
are safe for every valid DataPacker export: `BeginAnimationClip`
(`DataPacker/Source/ExportJobs/Scene/SceneAnimationLoader.cpp:211-221`)
zero-initializes `pcName` and writes a NUL terminator within
`kiMaxNameLength - 1`, and both `SceneAnimationLoader.cpp:159,182,321` and
`AssimpSceneDecoder.cpp:512-516,529-531` emit finite, non-negative `fDuration`
values (including valid `0.0f` durations for single-keyframe clips).

Originating gaps: proven pre-existing out-of-scope residuals surfaced during
Round 1 C++ correctness review of ModelViewer capture consumers (`CXX001`,
`CXX002`), where `Engine/Source/Graphics/AnimationData.cpp` was untouched; and
`/over-engineering-review` finder design suggestion `DS-1`, which noted that
enforcing finite non-negative `fDuration` in `AnimationData::Load` makes the
two defensive `std::max(0.0f, resolvedAnimation.pClip->fDuration)` clamps in
`CommandCapture`
(`Projects/ModelViewer/Source/Agent/AgentCommands.cpp:227,241`) unnecessary.

## Design

Recommended design (author's recommendation; the claiming session's plan review
may revise it):

1. In `AnimationData::Load`
   (`Engine/Source/Graphics/AnimationData.cpp:144-151`), extend the existing
   per-clip validation loop to reject any clip where:
   - `std::memchr(rClip.pcName, '\0', sizeof(rClip.pcName)) == nullptr`
     (missing NUL terminator within `common::AnimationClip::kiMaxNameLength`);
     or
   - `!std::isfinite(rClip.fDuration) || rClip.fDuration < 0.0f` (non-finite or
     negative duration, while preserving valid `0.0f` durations).
2. Route both rejections through the loop's existing
   `throw std::ios_base::failure("AnimationData::Load");` failure path.
   Rationale: `LoadAnimationDataFromEagerChunks`
   (`Engine/Source/Graphics/AnimationData.cpp:475-488`) already catches
   `std::ios_base::failure`, logs the corrupt GLTF CRC at `kError`, and
   rethrows to halt startup in every configuration, matching all other eager
   animation corruption checks in `AnimationData::Load`.
3. In `game::CommandCapture`
   (`Projects/ModelViewer/Source/Agent/AgentCommands.cpp:227,241`), remove the
   two defensive `std::max(0.0f, resolvedAnimation.pClip->fDuration)` clamps
   and read `resolvedAnimation.pClip->fDuration` directly in both the
   `animationTime` (`:227-228`) and `animationFraction` (`:241-242`) branches.
   Rationale: once `AnimationData::Load` rejects non-finite and negative
   `fDuration` values at the `.pack` load boundary, every loaded
   `AnimationClip::fDuration` is finite and `>= 0.0f`, so downstream clamping
   of negative durations in `ModelViewer` is redundant defensive code.

Exposure:

- **Affinity**: client-only (`#if defined(BT_CLIENT)` in `AnimationData.cpp`;
  `ModelViewer` is a standalone client executable).
- **Determinism / CRC**: none; `gAnimationDataMap` holds client-only render
  animation data outside `SharedCrcMembers` (`AnimationData.h:59-61`).
- **Serialization / `.pack` / `kiVersion`**: no format, layout, or version
  change (`Common/DataFile.h` and DataPacker outputs are untouched).
- **Trust boundary**: tightens validation inside `AnimationData::Load` at the
  existing eager `.pack` load boundary without changing the format or trust
  policy, and removes downstream defensive clamping in
  `Projects/ModelViewer/Source/Agent/AgentCommands.cpp` that becomes redundant
  under that invariant.
- **Threading / allocation / replay / wire / shader**: none.
- **Build**: client targets compiling `Engine/Source/Graphics/AnimationData.cpp`
  (Sandbox client and `ModelViewer`).
- **Verification**: corrupt-chunk rejection is an unreachable failure path on
  valid packs, so verify by code reading and clean builds per Change Workflow
  Step 5, plus confirm normal valid packs still load if a client or ModelViewer
  smoke check is run.

## Critical files

- `Engine/Source/Graphics/AnimationData.cpp` — `AnimationData::Load` per-clip
  validation loop (lines 144-151) and `LoadAnimationDataFromEagerChunks`
  (lines 475-488)
- `Projects/ModelViewer/Source/Agent/AgentCommands.cpp` — `CommandCapture`
  `animationTime` and `animationFraction` branches (lines 227-228, 241-242)
- `Engine/Source/Graphics/AnimationData.h` — `AnimationData::mpAnimations`
  declaration (line 42, read-only reference)
- `Common/DataFile.h` — `common::AnimationClip` layout and `kiMaxNameLength`
  (lines 169-176, read-only reference)

## In scope

- Adding NUL-termination validation for `AnimationClip::pcName` and finite
  non-negative validation for `AnimationClip::fDuration` in
  `AnimationData::Load` (`Engine/Source/Graphics/AnimationData.cpp:144-151`),
  preserving valid `0.0f`-duration clips and failing through the existing
  `std::ios_base::failure("AnimationData::Load")` path.
- Removing the two defensive
  `std::max(0.0f, resolvedAnimation.pClip->fDuration)` clamps in
  `game::CommandCapture`
  (`Projects/ModelViewer/Source/Agent/AgentCommands.cpp:227,241`) so both
  branches read `resolvedAnimation.pClip->fDuration` directly.

## Out of scope

- Changing `Common/DataFile.h`, `.pack` binary layout, or
  `DataHeader::kiVersion`.
- Changing DataPacker animation export code (`SceneAnimationLoader.cpp`,
  `AssimpSceneDecoder.cpp`).
- Changing other `Projects/ModelViewer/` or game animation consumers beyond the
  two negative-duration clamps in `CommandCapture`
  (`Projects/ModelViewer/Source/Agent/AgentCommands.cpp:227,241`).
- Adding new harness commands or hand-edited corrupt `.pack` fixtures.

## Acceptance criteria

1. Static read: `AnimationData::Load`
   (`Engine/Source/Graphics/AnimationData.cpp:144-151`) verifies that every
   clip's `pcName` contains a NUL byte within `sizeof(rClip.pcName)` and that
   `rClip.fDuration` is finite and `>= 0.0f` (allowing `0.0f`), throwing
   `std::ios_base::failure("AnimationData::Load")` on violation before
   `LoadAnimationDataFromEagerChunks` exposes the data.
2. Static read: `game::CommandCapture`
   (`Projects/ModelViewer/Source/Agent/AgentCommands.cpp:227-228,241-242`)
   reads `resolvedAnimation.pClip->fDuration` directly without clamping
   negative durations via `std::max(0.0f, ...)`.
3. Build verification: client targets compiling `AnimationData.cpp`
   (`BrokenEngineSandbox` client and `ModelViewer`) build cleanly with zero
   warnings or errors.

## Notes

- Tier 3 (`.agents/references/risk-tiers.md`): spans independently owned
  subsystems (`Engine/Source/Graphics` and `Projects/ModelViewer`), tightening
  validation at the existing `.pack` load boundary in
  `Engine/Source/Graphics/AnimationData.cpp` and removing the now-redundant
  downstream negative-duration clamps in
  `Projects/ModelViewer/Source/Agent/AgentCommands.cpp`; no binary format,
  layout, or trust-policy change.
