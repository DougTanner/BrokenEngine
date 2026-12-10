<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T18:17:42.219Z","dependsOn":[],"tier":3} -->
# Fingerprint the BeachPass.cpp Tuning Constants

## Context

`GetBeachPassFingerprint()`
(`DataPacker/Source/ExportJobs/Island/BeachPass.cpp`) hashes only the tuning
constants declared in `BeachPass.h`
(`kfBeachCloseRadiusMeters` through `kfBeachSandbarDistanceMeters`). The
namespace-scope `constexpr` tuning constants at the top of `BeachPass.cpp`
(`kfCoveEmbaymentRadiusMeters` through `kfEdgeFadeMarginMeters`: embayment,
variation, foreshore/backshore, sandbar, smoothing, and edge-fade values) also
shape the beach heights, weights, and synchronized textures, but none of them
is hashed.

The fingerprint is the only thing that ties those constants to cached and
published island outputs: it joins the chunk input fingerprint
(`ExportIsland::GetInputFingerprint`), the BC texture marker
(`ExportIsland::GetTextureFingerprint`), and the route publication identity
(`PublicationIdentity` in
`DataPacker/Source/ExportJobs/Island/PublishedIslandBake.cpp`). No version
covers them either (`DataPacker/Source/ExportJobs/Island/AGENTS.md`
`## Versioning`). So editing a `BeachPass.cpp` constant changes no fingerprint
or version: DataPacker keeps the cached chunks, the tracked BC textures, and
every `BakedIsland.json` as valid, and island outputs go stale silently. The
gap predates the tuning-constants change that surfaced it (found while
researching island load time).

## Design

Recommended design (author's recommendation; the claiming session's plan review
may revise it): add every namespace-scope tuning constant of `BeachPass.cpp` to
the hashed array in `GetBeachPassFingerprint()`, after the `BeachPass.h`
entries, leaving the constants where they are. Rationale: the smallest change
that makes the existing fingerprint cover all beach tuning; moving the
constants into the header would widen their visibility for no consumer.

Changing the hashed set changes the fingerprint value even with no constant
edited, which invalidates all tracked `Engine/Data/Islands/**/BakedIsland.json`
publications. An ordinary DataPacker run then fails with "Invalid published
island route" (`UsePublishedIslandBake`) for every session until they are
republished, so the fix and the republished files land together:

1. Run `git sparse-checkout disable` in the worktree, then, before any code
   edit, run a `/compile` Local generation build of the BrokenEngineSandbox
   client without `-AllowGaeaExport` and copy the generated Islands `.pack` and
   `.manifest` from its `Output/Data` to a `Temp/` directory as the baseline.
2. Edit `GetBeachPassFingerprint()`.
3. Republish every route with a `/compile` Local generation build of the
   BrokenEngineSandbox client passing `-AllowGaeaExport`; acceptance criterion
   2 is the island re-bake authorization `/compile` requires for that flag.
   Whether Gaea itself reruns depends on the machine's author cache; a missing
   cache can make this a long run.
4. Commit the rewritten `BakedIsland.json` files with the code change.
5. Update the `## Versioning` sentence in
   `DataPacker/Source/ExportJobs/Island/AGENTS.md` that says changing a
   `BeachPass.h` constant requires a republish so it covers every BeachPass
   tuning constant.

Exposure: the publication identity of tracked delivered island data, which
every DataPacker run validates. With no constant value changed, the chunk
payloads, `.pack` bytes, and tracked BC textures stay byte-identical, so no
`ExportIsland` version, `kiTextureVersion`, or `Frame::kiVersion` change and no
determinism, CRC, replay, or wire effect is expected.

## Critical files

- `DataPacker/Source/ExportJobs/Island/BeachPass.cpp` —
  `GetBeachPassFingerprint()`
- `Engine/Data/Islands/**/BakedIsland.json` — republished `beachPass` values
- `DataPacker/Source/ExportJobs/Island/AGENTS.md` — `## Versioning`

## In scope

- The hashed constant array in `GetBeachPassFingerprint()`.
- The republished `BakedIsland.json` files, with only their `beachPass` value
  changed.
- The `## Versioning` sentence about BeachPass constants in the Island
  `AGENTS.md`.

## Out of scope

- Any BeachPass constant value or algorithm change.
- Moving constants between `BeachPass.cpp` and `BeachPass.h`.
- Version bumps (`ExportIsland` job version, `kiTextureVersion`,
  `Frame::kiVersion`) and fingerprint changes for other island passes.
- Any change to delivered leaf files (`Elevation.r32`, `MeshProcessed.bin`,
  `BakedDimensions.json`, BC textures).

## Acceptance criteria

1. `GetBeachPassFingerprint()` hashes every namespace-scope tuning constant in
   `BeachPass.cpp` and every `BeachPass.h` tuning constant it hashed before.
2. A `/compile` Local generation build of the BrokenEngineSandbox client with
   `-AllowGaeaExport` republishes every route and succeeds.
3. `git diff` over `Engine/Data/Islands` shows only the `beachPass` value
   changed in each `BakedIsland.json`; every delivered leaf file and its
   recorded hash are unchanged. The Islands `.pack` and `.manifest` that the
   criterion 2 build generated are byte-identical to the design step 1
   baseline copies. Any other difference stops the work for re-planning, since
   it means the republish did not reproduce the published outputs.
4. A following `/compile` Local generation build of the client and server
   without `-AllowGaeaExport` succeeds.

## Notes

- After the fix, a `BeachPass.cpp` constant edit takes the same republish
  route as a `BeachPass.h` edit.
