<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T14:36:22.359Z","dependsOn":[],"tier":2} -->
# Reject glTF Vertical Wrap and Animation Values the Exporter Cannot Honor

## Context

The glTF scene path accepts two bad source values that its sibling paths reject.
Both gaps were confirmed in source at commit `ca0d4df83`, and both predate the
review that found them. Paths below are relative to
`DataPacker/Source/ExportJobs/Scene/`.

- **Vertical wrap mode.** `GltfSceneDecoder::ValidateSamplers`
  (`GltfSceneDecoder.cpp:430-431`) asserts that `wrapS` is repeat, but only logs
  `wrapT`. `AssimpSceneDecoder.cpp:163` asserts both axes. The model shader
  samples every material texture with `samplerRepeat`
  (`Engine/Data/Shaders/Model/Model.frag:46,200`), so a clamped or mirrored
  `wrapT` exports without an error and tiles differently from the authored
  model.
- **Animation output values.** `LoadAnimations`
  (`SceneAnimationLoader.cpp:313-331`) requires finite, increasing input times,
  then passes the output values to `EmitKeyframes` or `EmitCubicKeyframes`
  unchecked. A NaN or infinite value, cubic tangents included, reaches the
  packed animation and the runtime pose. `AssimpSceneDecoder.cpp:404` rejects
  non-finite animation values, and `RequireFiniteComponents`
  (`SceneVerticesLoader.cpp:121-130`) rejects non-finite vertex values.

A parse of the 17 tracked glTF and GLB files under `Engine/` and
`Projects/BrokenEngineSandbox/` found neither value. Assets of the private
projects were not parsed.

## Design

1. Before editing, read the `wrapT` of every sampler in every glTF and GLB file
   of every project, including the GLB files DataPacker converts from Blender
   sources. Private projects and some asset directories are ignored by Git and
   by default search, so list them by explicit path, and use the primary
   checkout for files the worktree lacks. An absent `wrapT` means repeat. If any
   sampler uses a non-repeat `wrapT`, stop and return to the user, because the
   rejection would fail that asset's export.
2. In `ValidateSamplers`, assert `wrapT` the same way as `wrapS`.
3. In `LoadAnimations`, after `pfValues` is resolved and before either emit
   call, check all `uiOutputFloatCount` values with `std::isfinite` and throw
   `std::runtime_error` in the style of the input-times error above it. That
   count already covers the cubic tangents, so one check serves every
   interpolation mode.

`ASSERT` throws `std::runtime_error` (`Common/ErrorUtils.cpp:21-29`), so both
checks fail the export through the existing failure path.

Recommendation: leave `ExportScene::kiVersion` unchanged. The checks change no
bytes for a valid asset, and no tracked asset is newly rejected. The executing
session confirms this once step 1 is done.

## Critical files

- `DataPacker/Source/ExportJobs/Scene/GltfSceneDecoder.cpp`
- `DataPacker/Source/ExportJobs/Scene/SceneAnimationLoader.cpp`

## In scope

- `GltfSceneDecoder::ValidateSamplers`: the `wrapT` assertion.
- `LoadAnimations`: the finite check on output values between resolving
  `pfValues` and emitting keyframes.

## Out of scope

- Support for clamped or mirrored sampling.
- When `ValidateSamplers` runs, and every other check in the two files.
- The Assimp path, and any asset edit.

## Acceptance criteria

- The `wrapT` read covers every project's glTF and GLB files and finds only
  repeat, or the user has decided what to do about each exception. Report any
  private asset to the user only, never in a file of this repository.
- With a temporary, uncommitted edit to a tracked asset, export fails for a
  sampler with a non-repeat `wrapT`, for a NaN linear output value, and for an
  infinite cubic tangent.
- A fresh, uncached export of an unmodified tracked animated scene writes the
  same bytes as before the change.
- DataPacker compiles and links.

## Notes

- Tier 2: the change tightens checks inside one unit at an existing boundary;
  the format and trust stay unchanged.
- No version bump means a scene with a valid cache entry is not checked until
  its next export.
- No simulation, CRC, wire, replay, threading, or shader exposure.
