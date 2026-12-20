<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-20T19:30:19.543Z","dependsOn":[],"tier":3} -->
# Let Each Model Say How Many Outline Corners It May Have

## Context

The outline of a ship, seen from above, decides whether something hits it.
DataPacker bakes it into every model as `common::ModelOutline`. Today every
model shares one limit, `kiModelOutlineVertexMaximum` (`Common/DataFile.h:378`), which
is 96. A small fighter needs far fewer corners than a station.

The user's words:

> 96-corner limit, as that makes sense then that there is a limit, keep that
> limit then for this step, and actually let's make that limit also based on the
> real-world footprint, so fighters could have like max-8-sides and massive
> capital ships or stations have the 96 (BUT push this to a followup plan)

Later, about triangle budgets, the user replaced real-world size with class,
because sizes will still change:

> pin the triangle budgets based on class of ship, Drone < Fighter < Interceptor
> < Bomber < Corvette < Friggate < Battleship/Carrier < Station (these are just
> examples, we can add more classes later as the game evolves)

**Assumption:** the corner limit goes by class too, not by footprint. An agent
told the user this, and the user has not objected. It is not the user's own
wording.

What the code does today:

- The limit came with commit `60a977a74`, "Ships get model-shaped hitboxes". No
  commit or document gives a reason for 96. It is the length of three fixed
  arrays: two in the packed `ModelOutline` (`Common/DataFile.h:386-397`), and
  one in `CollisionHitbox` (`Engine/Source/Frame/Collision.h:38-46`), which is
  written for every ship on every tick.
- `ExportModel::Export`
  (`DataPacker/Source/ExportJobs/ExportModel.cpp:227-256`) refuses a hull or an
  outline over the limit. It simplifies only the outline of a model whose
  `hitbox` setting is `outline`, by a fixed distance, and never the hull. A
  model with another setting gets its hull as its outline.
- The outline polygon is walked by the hit tests (`Collision.cpp`
  `TestAndCollectPair`, `AreaDamage::Get`) for `outline` models, and by
  `ShipHullContact` in the sample game's `ShipHitboxes.cpp` for every ship. The
  hull is read only for the box and radius of a ship when the game starts, for
  `ExportModel::HullReach`, and for shadow bounds.

Corners of the packed hulls in the sample game, read from its `Model.pack`:

| Model | Hull corners |
| --- | --- |
| `SpaceBattleshipAquamarine` | 10 |
| `RavenStarConflictV2` | 13 |
| `Spaceship` | 18 |
| `LightFighterSpaceship` | 20 |
| `SpaceFighter` | 21 |
| `BattleshipJesterz86` | 29 |
| `spaceship2` | 82 |

So a limit of 8 that only refuses would refuse every one of these. DataPacker
has to simplify the outline down to the limit.

## Design

The choices here are the author's recommendation.

1. **The setting.** The settings file beside a model, `<model file
   name>.model.json`, gets one more required number, `outlineVertexMaximum`: a
   whole number from 3 to `kiModelOutlineVertexMaximum`. Whoever makes a model
   picks it for the model's class. DataPacker never learns a class.
   - `common::ModelMetadata` gets the value, with `kiModelOutlineVertexMaximum`
     as the default, so a model without a settings file packs as today.
   - `common::ReadModelMetadata` checks it and accepts only the next `version`,
     8. There is no reading of version 7.
2. **Simplifying.** After the steps of today, an outline with more corners than
   the setting is simplified further: the same `Clipper2Lib::SimplifyPath`, with
   a distance that grows by a small factor until the count fits. An outline that
   already fits is not touched, so its bytes stay the same.
   - It applies to the outline of every model, whatever its `hitbox` setting,
     because `ShipHullContact` walks all of them.
   - The hull keeps all its corners and today's limit. No test walks it on a
     tick, and the box, radius, and hull reach then do not move.
   - One function in `Common/Math/ConvexHull.h`, beside `OffsetPolygon`, so that
     DataPacker and ModelViewer's live preview give the same shape.
   - The finished outline goes through the checks of today: at least 3 corners,
     finite values, and the model's origin inside. One check is new: a
     simplified outline must not cross itself, because every reader expects a
     simple polygon. A failed check stops the export with an error.
3. **ModelViewer.** Loading keeps the value, Save writes it back, and the
   preview in `UpdateModelOutline` simplifies to it. No control edits it, as
   with the `hitbox` setting.
4. **The sample game's models.** All eleven tracked settings files get the new
   version and the new number, as `## Unresolved decisions` settles it.
5. **Version numbers.**
   - Raise the raw number in `ExportModel::kiVersion`, so that cached models are
     made again. Pick one no old build used
     (`DataPacker/Source/ExportJobs/AGENTS.md` `## Shared Pipeline`).
   - Raise the number in the sample game's `Frame::kiVersion` when the packed
     outline of any ship changes. Old saves and replays would give other hits.
   - The packed layout does not change, so `DataHeader::kiVersion` stays.

## Critical files

- `Common/ModelMetadata.h`
- `Common/Math/ConvexHull.h`
- `Common/DataFile.h`
- `DataPacker/Source/ExportJobs/ExportModel.cpp`
- `DataPacker/Source/ExportJobs/ExportModel.h`
- `Projects/ModelViewer/Source/ModelViewerMetadata.cpp`
- `Projects/ModelViewer/Source/ModelViewerApplication.h`
- `Projects/BrokenEngineSandbox/Data/Models/` (the settings files)
- `Projects/BrokenEngineSandbox/Source/Frame/Frame.cpp`

## In scope

- `common::ModelMetadata` and `common::ReadModelMetadata`: the new value and the
  version.
- `Common/Math/ConvexHull.h`: the one function that simplifies to a count.
- `Common/DataFile.h`: only the comment above `ModelOutline`, which says that
  the outline of most models is their hull.
- `ExportModel::Export`, where it fills the outline, and the raw number in
  `ExportModel::kiVersion`.
- ModelViewer: the stored value, `LoadModelMetadata`, `UpdateModelOutline`, and
  `SaveModelMetadata`.
- The eleven `*.model.json` files under
  `Projects/BrokenEngineSandbox/Data/Models/`. Every other game project that is
  present in the session and has such files needs the same two edits in its own
  repository, because version 7 is refused.
- `Frame::kiVersion` of the sample game, under the condition in `## Design`.
- The documents this makes wrong: `DataPacker/Source/ExportJobs/AGENTS.md`
  `## Model Alignment`, and `Projects/ModelViewer/AGENTS.md`
  `## Source metadata authoring`.

## Out of scope

- Raising or removing `kiModelOutlineVertexMaximum`, and the fixed arrays.
- Simplifying the hull, the box, or the radius.
- A list of ship classes in the engine, DataPacker, or a settings file.
- A ModelViewer control for the number.
- The triangles of any model.

## Risk triggers and invariants

- Tier 3: the packed outline decides hits in the deterministic simulation
  (`.agents/references/risk-tiers.md`), and the settings file format changes.
- DataPacker simplifies offline. Client and server read the same packed outline,
  so no new arithmetic runs on a tick.
- The outline stays a simple polygon that holds the model's origin, and a ship's
  box and radius still enclose it.
- A model whose outline already fits its number gets the same outline as before.

## Acceptance criteria

1. With `outlineVertexMaximum` 96 in every settings file, the packed
   `ModelOutline` of every sample model is the same, byte for byte, as before
   the change.
2. With 8 in the settings file of `RavenStarConflictV2`, whose hull has 13
   corners, the export succeeds. The packed outline has 3 to 8 corners, does not
   cross itself, and holds the origin; the hull still has 13.
3. The export refuses a settings file of version 7, one without the new number,
   and one with 2, 97, or 8.5. Each error names the file and the reason.
4. ModelViewer loads a settings file with 8, shows an outline with at most 8
   corners after a change of the outline offset, and Save writes 8 back.
5. The packed outline of each sample model has no more corners than the number
   the user picked for it.
6. A replay determinism check through `/agent-harness` passes in the sample game
   with ships being hit. The evidence behind this Plan records no setup for such
   a run.
7. The user has seen the simplified outlines over their ships in ModelViewer's
   outline display (`.agents/references/visual-verification.md`).

## Unresolved decisions

**Which side of the old outline does the simpler one lie on?**

1. It keeps some of the old corners and drops the rest. On a convex outline it
   then lies inside: a shot close to a dropped corner misses. This is what
   `SimplifyPath` does, and no ship gets larger.
2. It encloses the old outline. Nothing that hit before misses, but ships are
   hit a little outside their shape, and for `outline` models the box, the
   radius, and the distance at which ships push each other grow. It needs new
   code.

Recommended: 1.

**Which numbers do the sample game's models get?** All are untested first
guesses.

1. By class: 8 for the two Fighter models (`RavenStarConflictV2`, `Spaceship`),
   16 for the two Omni models (`SpaceGliderGltf`, `SpaceFighter`), and 96 for
   the two battleships and everything else. Hits on fighters and Omnis change a
   little.
2. 96 everywhere. No hit changes, and the new setting waits for later models.

Recommended: 1, because it follows the user's example of 8 for fighters and
shows the setting at work.

## Notes

- For a new model, a starting point by class from the user's two ends: about 8
  for a fighter and 96 for the largest ships and stations, with the classes in
  between rising in order. Only those two ends are the user's.
- A model can still be refused when its hull has more than 96 corners.
