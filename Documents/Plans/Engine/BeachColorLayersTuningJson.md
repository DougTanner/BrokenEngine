<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T23:52:01.225Z","dependsOn":["Documents/Plans/Engine/RemoveBeachStreamCrossings.md"],"tier":3} -->
# Expose the Beach Colour Layer Tuning in TuningConstants.json

## Context

The island beach bake draws three colour layers that remain once
`Documents/Plans/Engine/RemoveBeachStreamCrossings.md` removes Stream
Crossings: the strandline and the soft damp band in `SyncBeachColor`
(`DataPacker/Source/ExportJobs/ExportIsland.cpp`), and dune grass clumps that
`ApplyBeachPass` (`DataPacker/Source/ExportJobs/Island/BeachPass.cpp`) writes
to `BeachPassMasks::duneWeight` and removes from `colorWeight`, which also
drops sand from `Masks` in `SyncBeachMasks`. Both colour layers place
themselves against a run-up distance that `SyncBeachColor` scales by the wave
exposure field `ComputeWaveExposure` produces.

Their strength and positioning values are compiled in:

- Strandline and damp: `static constexpr` locals in `SyncBeachColor`
  (`kfDampReach`, `kfDampDarken`, `kfRunUpDistanceMeters`, `kpfStrandline`)
  plus inline literals for the run-up exposure range, the strandline strength,
  primary and secondary line offsets and width, secondary-line strength, and
  break-noise wavelength, and the damp edge noise amplitude, edge softness,
  and noise wavelengths.
- Dune and exposure: namespace-scope constants at the top of `BeachPass.cpp`
  (`kfDuneInlandStartMeters`, `kfDuneInlandFullMeters`,
  `kfDuneClumpWavelengthMeters`, `kfDuneSpeckleWavelengthMeters`,
  `kfDunePatchWavelengthMeters`, `kfDuneStrength`, `kfExposureFetchMeters`,
  `kfExposureLandFillMeters`, `kfExposureSmoothMeters`).

None of them is in `GetBeachPassFingerprint()`, so each try needs a C++ edit, a
manual `ExportIsland::kiTextureVersion` and constructor `Version(...)` bump
(`DataPacker/Source/ExportJobs/Island/AGENTS.md` `## Island Outputs`), and a
DataPacker rebuild.

The user, signing off the change that added these layers, asked for a
follow-up that adds these values to the shared pre-compile tuning JSON so they
can experiment with strength and positioning. That file is the game project's
`Data/TuningConstants.json` (only `Projects/BrokenEngineSandbox` has one
today): `MainThread` in `DataPacker/Source/Main.cpp` reads and validates it
before any export (`ReadTuningConstants`, a trust-boundary reader), already
hands `kiIslandScalePermille` to the Island export through
`ExportIsland::siIslandScalePermille`, and generates `TuningConstants.h` from
it (`DataPacker/Source/AGENTS.md` `## Output Structure`). `ReadTuningConstants`
requires exactly the two sections `simulation` and `client`;
`BuildTuningConstantsHeader` emits both into `TuningConstants.h`, which every
client and server unit includes through `Pch.h`, and folds `simulation` into
`kiSimulationTuningFingerprint`, which `Frame::kiVersion` composes.

## Unresolved decisions

1. Which JSON section holds the beach values.
   - (a) A new third section, recommended name `islandBake`, that
     `ReadTuningConstants` validates with the same name and number rules and
     `kpTuningRules`, that `MainThread` hands to the Island export, and that
     `BuildTuningConstantsHeader` does not emit. A tweak then leaves
     `TuningConstants.h` byte-identical (no client or server rebuild) and
     changes no frame version. Cost: the "exactly two sections" rule and its
     error text change.
   - (b) The existing `client` section. No section-rule change, but every
     tweak rewrites `TuningConstants.h`, rebuilding every client unit through
     `Pch.h`, and emits constants no runtime code reads.
   - (c) The `simulation` section. Rejected: every tweak would change
     `kiSimulationTuningFingerprint` and so `Frame::kiVersion`, invalidating
     saves and replays for a colour-only change.

   Recommendation: (a), because experimenting is the purpose and (a) is the
   only option where a tweak rebuilds no game code. Under any option, the
   tracked island textures live under `Engine/Data/Islands` and are shared by
   every game project, while the values live in one project's JSON; with one
   game project today this is accepted, and a second game project with
   different values would re-encode the shared textures.

## Design

Recommended design (author's recommendation; the claiming session's plan review
may revise it), written for decision 1 option (a):

1. Keys. Add one key per value below to the chosen section, each initialized
   to the value the code uses at claim time, named by the existing C++ name
   where one exists and otherwise by a `kf` name in the same family:
   - Exposure: `kfExposureFetchMeters`, `kfExposureLandFillMeters`,
     `kfExposureSmoothMeters`, and the run-up exposure range minimum and
     maximum.
   - Strandline: the run-up height (the numerator of
     `kfRunUpDistanceMeters`), strength, primary and secondary offsets, width,
     secondary strength, break-noise wavelength, and the three `kpfStrandline`
     colour components.
   - Soft damp: `kfDampReach`, `kfDampDarken`, edge noise amplitude, edge
     softness, and its two noise wavelengths.
   - Dune: `kfDuneInlandStartMeters`, `kfDuneInlandFullMeters`,
     `kfDuneStrength`, `kfDuneClumpWavelengthMeters`,
     `kfDuneSpeckleWavelengthMeters`, `kfDunePatchWavelengthMeters`.

   Leave in code: noise seeds, `kfNoiseGain` (also shapes `WarpedNoise`
   generally), `kiExposureRayCount` (sizes a `std::array`),
   `kiExposureCellTexels` (a resolution), the smoothstep shape literals, and
   the fallback sand colour.
2. Reading. `ReadTuningConstants` accepts the third section and requires every
   key above, throwing naming the file, section, and key when one is missing,
   as it does for `kiIslandScalePermille`. Add a `kpTuningRules` row for each
   key whose reader fails outside a range, naming the reader: every noise
   wavelength `> 0` (`BeachNoise` divides), the strandline width and damp edge
   softness `> 0` (divisors and smoothstep edges), and
   `kfDuneInlandStartMeters < kfDuneInlandFullMeters` (a paired row; equal
   smoothstep edges divide by zero). `BuildTuningConstantsHeader` stays
   unchanged.
3. Plumbing. Declare one plain struct of these values in `BeachPass.h` with a
   static instance that `MainThread` fills before any job, mirroring
   `ExportIsland::siIslandScalePermille`; `ComputeWaveExposure`, the dune code
   in `ApplyBeachPass`, and `SyncBeachColor` read it in place of the removed
   constants and literals. Remove the replaced constants.
4. Invalidation. Append every struct value to the hashed array in
   `GetBeachPassFingerprint()`, so a JSON edit changes the chunk input
   fingerprint, the BC texture marker, and every route's publication identity
   with no manual version bump. Editing a value on published routes then needs
   `BT_DATAPACKER_ALLOW_GAEA_EXPORT=1`, the existing route for a `BeachPass.h`
   constant; without it an ordinary run, including the game build's
   pre-build DataPacker run, fails with an invalid published route.
5. Republish. Changing the hashed set changes the fingerprint with no value
   changed, so every tracked `BakedIsland.json` becomes invalid. Before any
   code edit, run `git sparse-checkout disable`, run a `/compile` Local
   generation build of the BrokenEngineSandbox client without
   `-AllowGaeaExport`, and copy the generated Islands `.pack`, `.manifest`,
   and `TuningConstants.h` from its `Output/Data` to a `Temp/` directory as the
   baseline. After the edit, republish with a `/compile` Local generation build
   passing `-AllowGaeaExport` (acceptance criterion 3 is the island re-bake
   authorization `/compile` requires for that flag) and commit the rewritten
   `BakedIsland.json` files with the change.
6. Documents. Update `DataPacker/Source/AGENTS.md` `## Output Structure` for
   the third section; in `DataPacker/Source/ExportJobs/Island/AGENTS.md`
   `## Island Outputs`, replace the file-local colour constants sentence and
   the tuning route with the JSON section, the fingerprint coverage, and the
   `BT_DATAPACKER_ALLOW_GAEA_EXPORT=1` Release DataPacker try route; and
   reword the tuning comment at the top of `BeachPass.h` if it no longer
   matches.

Under option (b) the section steps change: the keys go into `client`, step 2
adds no section, and acceptance criterion 4's header check is replaced by
"`TuningConstants.h` gains only the new `client` constants".

Exposure: an authored-input format DataPacker validates
(`TuningConstants.json`), the publication identity of every tracked route, and
the Islands chunk input fingerprint. With values unchanged, chunk payloads,
`.pack` bytes, and tracked BC textures stay byte-identical, so no
`ExportIsland` version, `kiTextureVersion`, or `Frame::kiVersion` change and no
determinism/CRC, replay, wire, shader, or runtime change is expected.

## Critical files

- `Projects/BrokenEngineSandbox/Data/TuningConstants.json` — the new keys
- `DataPacker/Source/Main.cpp` — `kpTuningSections`, `kpTuningRules`,
  `ReadTuningConstants`, `MainThread`
- `DataPacker/Source/ExportJobs/Island/BeachPass.h` — the tuning struct and
  the header comment
- `DataPacker/Source/ExportJobs/Island/BeachPass.cpp` — the exposure and dune
  constants, `ComputeWaveExposure`, the dune block of `ApplyBeachPass`,
  `GetBeachPassFingerprint()`
- `DataPacker/Source/ExportJobs/ExportIsland.cpp` — `SyncBeachColor`
- `Engine/Data/Islands/**/BakedIsland.json` — republished `beachPass` values
- `DataPacker/Source/AGENTS.md` — `## Output Structure`
- `DataPacker/Source/ExportJobs/Island/AGENTS.md` — `## Island Outputs`

## In scope

- The new keys in `TuningConstants.json` and the section that holds them.
- In `Main.cpp`: the section list, the section-count check and its message,
  the required-key check, the new `kpTuningRules` rows, and filling the
  struct in `MainThread`.
- The tuning struct in `BeachPass.h`; the replaced constants and literals in
  `BeachPass.cpp` and `SyncBeachColor`; the hashed array in
  `GetBeachPassFingerprint()`.
- The republished `BakedIsland.json` files, with only their `beachPass` value
  changed.
- The two `AGENTS.md` regions and the `BeachPass.h` comment named in design
  step 6.

## Out of scope

- Any change to a tuning value, or to beach heights, geometry constants, and
  the `BeachPass.cpp` constants that
  `Documents/Plans/Engine/BeachPassFingerprintCppConstants.md` covers.
- The Stream Crossings layer
  (`Documents/Plans/Engine/RemoveBeachStreamCrossings.md`).
- `BuildTuningConstantsHeader`, `kiSimulationTuningFingerprint`, and any
  runtime, shader, or in-game Tweaks change.
- Version bumps and any delivered leaf file other than `BakedIsland.json`.

## Acceptance criteria

1. Static read: no strandline, damp, dune, or exposure strength or position
   value listed in design step 1 remains as a constant or literal in
   `BeachPass.cpp` or `SyncBeachColor`; each is read from the struct, and
   `GetBeachPassFingerprint()` hashes every struct value.
2. A DataPacker run with one beach key removed from the JSON fails naming that
   key, and one with a wavelength set to 0 fails naming its bound; restore the
   file after each.
3. A `/compile` Local generation build of the BrokenEngineSandbox client with
   `-AllowGaeaExport` republishes every route and succeeds.
4. `git diff` over `Engine/Data/Islands` shows only the `beachPass` value
   changed in each `BakedIsland.json`; the generated Islands `.pack`,
   `.manifest`, and `TuningConstants.h` are byte-identical to the design
   step 5 baseline copies. Any other difference stops the work for
   re-planning.
5. A following `/compile` Local generation build of the client and server
   without `-AllowGaeaExport` succeeds.

## Notes

- Tier 3, trigger: serialization or data layout and trust boundary — the
  change alters the validated format of `TuningConstants.json` and rewrites
  every tracked route's publication identity, which every DataPacker run
  validates.
- `Documents/Plans/Engine/BeachPassFingerprintCppConstants.md` also extends
  `GetBeachPassFingerprint()` and republishes every `BakedIsland.json`; the
  overlap is minor and either may land first, the second rebasing its hashed
  array and republishing again.
