<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T17:41:12.591Z","dependsOn":[],"tier":3} -->
# Store one shield hit intensity per Omni direction

## Context

`OmnisInterpolate` keeps two client-only columns that always hold the same
values: `pHexShieldVertexIntensities` and `pHexShieldFragmentIntensities`
(`Projects/BrokenEngineSandbox/Source/Frame/Collections/Omnis/Omnis.h:112-113`).
Every write treats them alike:

- `OmnisPostRender::Spawn` clears both (`Omnis.cpp:265-266`).
- `ApplyDamage` picks one slot and sets both to 1 (`OmnisCombat.cpp:44-55`).
- `OmnisInterpolate::Update` applies the same decay to both
  (`OmnisUpdate.cpp:122-132`), then multiplies both by the same fade when it
  fills the shield's `SyncData` (`OmnisUpdate.cpp:166-174`).

A repository search finds no other writer or reader. The derived-members rule
in `.agents/references/cpp-conventions.md` says to compute such a value rather
than store it, unless a comment gives a hot-path reason; there is none. The
copy costs 16 floats per client Omni row and 16 extra decays per update, and
every future change to the hit effect must be written twice.

Found by reading the code at commit `da43e050d`; the duplicate predates the
analysis session that found it. There is no visible defect.

## Design

Recommended: keep one column, for example `pHexShieldIntensities`. Slot choice,
decay, and spawn use it alone. In the `SyncData` loop, compute the faded value
once and assign it to both `pfVertexIntensities[j]` and
`pfFragmentIntensities[j]`.

Bump `OmnisInterpolate::kiVersion`, because removing a column changes the
client's build-local collection layout. That version feeds `Frame::kiVersion`,
so existing saves and replays are rejected, as the no-compatibility rule in the
root `AGENTS.md` intends.

## Critical files

- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Omnis/Omnis.h`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Omnis/Omnis.cpp`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Omnis/OmnisUpdate.cpp`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Omnis/OmnisCombat.cpp`

## In scope

- `OmnisInterpolate`: the two intensity columns, `ClientMembers()`, and
  `kiVersion`.
- The intensity lines in `OmnisPostRender::Spawn`, `ApplyDamage`, and
  `OmnisInterpolate::Update`.

## Out of scope

- The engine `HexShields` collection, its `SyncData`, and its two channels.
- The shader layout and the hex shield shaders.
- `pHexShieldDirections`, the decay and fade values, and the normal transform.
- `SharedMembers()`, the CRC, and server code other than the version constant.

## Acceptance criteria

1. One intensity column remains, and both `SyncData` intensity fields receive
   the same faded value they receive today.
2. A hit still takes the first slot with the lowest intensity and sets it to 1,
   and the decay still stops at zero.
3. `OmnisInterpolate::kiVersion` is bumped once.
4. The BrokenEngineSandbox client and server compile and link.

## Notes

- Tier 3: the change alters a collection's data layout and the save and replay
  version. The columns are client-only, outside the CRC and the shared
  cross-build format, so simulation results and wire bytes do not change.
- Reading the diff settles criteria 1 to 3, because both columns hold equal
  values today. No visual change is expected.
- No unit tests.
