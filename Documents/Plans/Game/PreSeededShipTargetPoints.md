<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T13:37:41.768Z","dependsOn":[],"tier":3} -->
# Pre-Seed Ship Target Points at Export and Aim All Targeting at Them

## Context

Ship targeting aims at a ship's model origin, or samples a point at run time,
and neither guarantees a point on the ship:

- Battleship missiles get a model-local horizontal offset from
  `game::SampleShipHitboxOffset`
  (`Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/ShipHitboxes.cpp`,
  about line 113), called at launch from `BattleshipsCombat.cpp` (about line
  264) with `rFrame.postRender.randomEngine`. It rejection-samples up to 16
  points in the hitbox's box (outline rows) or radius square (sphere rows),
  insets a hit by `kfHitboxAimInsetScale`, and returns `XMVectorZero()` (the
  origin) when every attempt misses. For a sphere row it samples the whole
  enclosing disc, so the offset often lies off the hull.
- The client-only Fighter beam endpoint (`FightersCombat.cpp`, about line 116)
  and the client-only wreck death-explosion anchor (`Wrecks.cpp`, about line
  169) both call `game::ShipHullContact` (`ShipHitboxes.cpp`, about line 167),
  whose ray runs from the shooter or a random outside start toward the target's
  origin. Fighter beam qualification (aim angle, line of sight) also uses the
  origin (`Collections/Fighters/AGENTS.md` `## Weapon Invariants`).
- The Omni blaster aims at the lead intercept of its look target's origin
  (`AcquireTarget`, then `vecWantedDirection` in `OmnisUpdate.cpp`, about lines
  340-349).

The model origin need not lie on the ship. The change that made a hit shape's
corner count a per-model `.model.json` `"hitbox"` value dropped the DataPacker
rule that a hit-shape outline must contain the model origin, and left targeting
unchanged. Diagnosis during that change found that the aligned origin of
`RavenStarConflictV2` (a Fighter model) lies on none of its top-down triangles,
in a gap open at the tail, though inside its convex hull; its sidecar and
`MolniaGltf`'s stay `"sphere"` in shipping data for now.
A ship whose hit shape excludes its origin is the case this Plan fixes: beams,
wreck explosions, and blasters aimed at the origin can land in empty space.

The user deferred this from that change into a follow-up: DataPacker pre-seeds
a set of random target points inside each ship at export time, and every ship
targeting another picks one of them at random, the way missiles already pick a
random point, instead of relying on the origin being inside the ship. The user
suggested about 8 points for Fighters up to 32 for Battleships and stations.

## Design

Recommended approach (author's recommendation; the open choice is in
`## Unresolved decisions`). Every targeting site in `## Context` moves to the
pre-seeded points, as the user asked ("for all targeting"):

1. **Bake.** `ExportHitShape` (`DataPacker/Source/ExportJobs/ExportHitShape.cpp`)
   already builds each model's aligned top-down positions
   (`ExportModel::AlignPositions`) and silhouette. Add target points to the
   HitShape chunk payload: `common::ModelHitShape` (`Common/DataFile.h`) gains a
   point count and a fixed array of model-local horizontal points sized by a
   new `common::kiModelTargetPointMaximum`. Sample each point area-weighted over
   the aligned mesh's top-down projected triangles, so every point lies inside
   the silhouette whatever the hit shape or origin; seed a `common::RandomEngine`
   with a fixed value per model (for example its path CRC) so identical inputs
   bake identical bytes. Sphere models bake points too, because the motivating
   Raven model is a sphere row. The export throws when the count is out of
   range. Points stay horizontal (z = 0, matching the missile offset contract
   `MissilesPostRender` `PostRead` enforces, `Frame/AGENTS.md` `## Invariants`).
2. **Load.** `InitializeShipHitboxes` stores the model's points in
   `ShipHitboxShape` as a span borrowed from the eager HitShape chunk, as it
   already borrows `missileTubes`, and asserts every `kShipHitboxTypes` model
   has at least one.
3. **Pick.** Replace `SampleShipHitboxOffset`'s rejection sampling with one
   uniform index draw into that span (`common::Random(count, rRandomEngine)`),
   dropping `kfHitboxAimInsetScale` and the zero-offset fallback. Missiles keep
   drawing from `rFrame.postRender.randomEngine` at launch.
4. **Fighter beams.** `FireBeam` (`FightersCombat.cpp`) qualifies and aims at
   a target point instead of the origin: before its candidate scan it takes one
   `common::RandomUnitFloat` draw from `rFrame.postRender.randomEngine`, maps it
   to an index into each candidate's points (scaled by that candidate's count
   and clamped to its last point), and runs the range, aim-angle, nearest
   distance, and line-of-sight tests against the candidate's origin plus that
   point yawed by its heading. One draw per firing attempt keeps the pick
   deterministic without a new member. The client endpoint passes the chosen
   target's same point to `ShipHullContact`, so the drawn beam ends where the
   simulation aimed.
5. **Contacts.** `ShipHullContact` takes the chosen model-local point and runs
   its ray toward the yawed point instead of the origin. The client-only wreck
   anchor draws its index from a visual random engine
   (`engine::Uuid::GenerateVisual`, as `Wrecks.cpp` already seeds one), so it
   touches neither the shared stream nor the CRC.
6. **Omni blasters.** Store a per-row model-local target offset on Omnis, drawn
   from the shared random stream when the look target's registry id changes and
   cleared with it, and aim the lead intercept at the target's origin plus that
   offset rotated by its heading.

Risk for the executing session: a per-attempt point makes a Fighter's beam
qualification vary from attempt to attempt near the range and aim-angle
limits, and the shared draw now runs on every firing attempt, including ones
that hold fire. Resolve any problem this causes within the point-based design
above.

Exposure:

- `.pack` layout: `ModelHitShape` changes size; bump `DataHeader::kiVersion`
  and `ExportHitShape::kiVersion`'s raw version per the `static_assert`s beside
  the struct. ModelViewer reads `ModelHitShape` (`ModelViewerMetadata.cpp`
  `FindSelectedModelHitShape`) and must still build.
- Sidecar format: a new sidecar field changes the `.model.json` reader
  (`Common/ModelMetadata.h`); bump the sidecar version and update every sidecar
  and the format contract in `DataPacker/Source/ExportJobs/AGENTS.md`
  `## Model Alignment` together.
- Determinism/CRC: the missile offset now takes one draw instead of up to 32 and
  yields different offsets, and Fighter beams take a new shared draw and
  qualify targets differently, so CRC-visible behavior changes; bump the
  `Frame::kiVersion` base (`Projects/BrokenEngineSandbox/Source/Frame/AGENTS.md`
  `## Invariants`) so older saves and replays are rejected. The Omni offset adds
  a CRC'd PostRender member and a collection version bump through
  `/add-collection-member`, with its transfer, save, and `PostRead` validation
  (finite, zero Z, bounded). The client-only wreck pick stays out of the CRC
  (`Engine/Source/Frame/AGENTS.md` `## Simulation and Visual State`).
- No wire or protocol change: the points come from `.pack` data both builds
  already share for hitboxes.

Risk tier: Tier 3, by the triggers "serialization or data layout" (`.pack`
HitShape payload and sidecar format) and "determinism/CRC" (missile offsets,
Fighter beam qualification, and the Omni member), across independently owned
subsystems (DataPacker and the game) in `.agents/references/risk-tiers.md`.

## Critical files

- `Common/DataFile.h` — `ModelHitShape`, new `kiModelTargetPointMaximum`,
  `DataHeader::kiVersion`
- `Common/ModelMetadata.h` — sidecar reader and version
- `DataPacker/Source/ExportJobs/ExportHitShape.cpp`, `ExportHitShape.h`
- `DataPacker/Source/ExportJobs/AGENTS.md` — `## Model Alignment`
- `Projects/BrokenEngineSandbox/Data/Models/*/**.model.json` — every sidecar
  the reader change touches
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/ShipHitboxes.cpp`,
  `ShipHitboxes.h`, `Ships/AGENTS.md`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Battleships/BattleshipsCombat.cpp`,
  `Battleships/AGENTS.md`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Fighters/FightersCombat.cpp`,
  `Fighters/AGENTS.md`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Wrecks/Wrecks.cpp`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Omnis/OmnisUpdate.cpp`,
  `Omnis.h`, `Omnis.cpp`, `Omnis/AGENTS.md`
- The game `Frame::kiVersion` base
- `Projects/ModelViewer/Source/ModelViewerMetadata.cpp`, `ModelViewerUi.cpp`
  (build fixes only)

## In scope

- `common::ModelHitShape`: add the target point count and array; add
  `kiModelTargetPointMaximum`; update the layout `static_assert`s and bump the
  versions they name.
- `Common/ModelMetadata.h`: read and validate the target point count field
  `## Unresolved decisions` settles; bump the sidecar version; update the
  sidecars to the new version with their counts.
- `ExportHitShape::Export`: sample and write the target points for every model
  as `## Design` step 1 describes; bump its raw version.
- `game::ShipHitboxShape` and `InitializeShipHitboxes`: hold and assert the
  points.
- `game::SampleShipHitboxOffset`: replace its body with the single index draw.
- `game::ShipHullContact`: aim the ray at a supplied model-local point; the
  `Wrecks.cpp` caller picks that point with a visual random engine.
- `FireBeam` in `FightersCombat.cpp`: the per-attempt shared draw, target
  qualification against the picked point, and passing that point to
  `ShipHullContact` for the client endpoint.
- Omni blaster aim in `OmnisUpdate.cpp` plus the per-row offset member.
- The `Frame::kiVersion` base bump.
- The `AGENTS.md` text these changes make false: the origin-ray wording in
  `Ships/AGENTS.md` `## Ship Invariants` and `ShipHitboxes.h`, the hitbox-sample
  wording in `Battleships/AGENTS.md` `## Weapon Invariants`, the qualification
  and contact wording in `Fighters/AGENTS.md` `## Weapon Invariants`, the wreck
  anchor wording in `Battleships/AGENTS.md` `## Wreck Invariants`, and the
  sidecar contract in `DataPacker/Source/ExportJobs/AGENTS.md`.
- ModelViewer edits needed only to keep it building.

## Out of scope

- Hit-shape outline baking, corner counts, and which models are `"sphere"`.
- Collision, area damage, pushers, navigation, and line-of-sight tests other
  than the Fighter beam's, which keep using the model origin and hitboxes.
- Fighter beam damage and its death knockback, which `ApplyBeamDamage` takes
  from the shooter position.
- Missile homing after launch, beyond the launch offset it receives.
- Any ModelViewer display of target points.
- Removing `common::ModelHitboxLevel` branches (a separate Plan,
  `Documents/Plans/Engine/RemoveDeadHitboxLevelBranches.md`, edits
  `SampleShipHitboxOffset`'s switch; whichever lands second drops or keeps that
  switch to match).

## Unresolved decisions

1. **Where the per-model count comes from.**
   - (A) A new sidecar integer field, for example `"targetPoints"`, giving each
     model its own count (about 8 for Fighter models, up to 32 for Battleship
     models, an Omni value between); models that are not ships may omit it and
     bake none, and the game asserts every `kShipHitboxTypes` model has some.
   - (B) A fixed count per `ShipType` in game code, with DataPacker always
     baking `kiModelTargetPointMaximum` points and the game using a prefix.
     No sidecar change, but the game decides a data count and every model pays
     the maximum.
   - Recommendation: (A). It puts the count beside the other per-model hit-shape
     setting the user already tunes per model, and matches the user's per-class
     numbers.

## Acceptance criteria

- DataPacker exports every model; each ship model's HitShape chunk holds its
  configured count of target points, each inside the model's aligned top-down
  silhouette (the export throws otherwise).
- `SampleShipHitboxOffset` returns one of the baked points with one random draw;
  no rejection loop, inset, or origin fallback remains.
- `ShipHullContact` aims at a supplied target point; wreck explosion anchors
  use a baked point picked with a visual random engine and do not advance
  `rFrame.postRender.randomEngine`.
- Fighter beam qualification (range, aim angle, nearest distance, line of
  sight) and the client beam endpoint use one baked point per candidate, picked
  with one shared draw per firing attempt; no beam test aims at the bare origin.
- Omni blaster aim uses the stored offset, which transfers, saves, and passes
  `PostRead` validation.
- DataPacker, the BrokenEngineSandbox client and server, and ModelViewer build.
- An `/agent-harness` replay determinism check passes. The supplied evidence
  records no harness setup; any ordinary fleet battle with Battleships firing
  missiles, Fighters firing beams, and Omnis firing blasters exercises the
  changed draws.
- Visual: with a Fighter model whose origin lies on none of its top-down
  triangles set to an outline hit shape, beam endpoints and wreck explosions
  land on the hull, judged under `.agents/references/visual-verification.md`
  with the user's sign-off.

## Notes

- The diagnosis figure for `RavenStarConflictV2` (origin on none of its
  top-down triangles, inside the convex hull) is the motivating case; setting
  that model's sidecar to a corner count is the easiest visual check once this
  lands.
- Uniform index draws keep the missile pick to one draw, cheaper than the
  current up-to-32-draw rejection loop.
