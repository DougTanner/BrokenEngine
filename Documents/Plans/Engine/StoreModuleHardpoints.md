<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-28T14:57:52.917Z","dependsOn":["Documents/Plans/Game/WaitForShipModels.md"],"tier":3} -->
# Store module hardpoints in model files

## Context

The user wants ships that carry separate, swappable models on hardpoints. Two
words are used through the whole series:

- **hardpoint** — a marked place on a model, as today;
- **module** — the thing mounted on a hull's hardpoint, for example a turret or
  a launcher.

Today a model's sidecar (`<model file>.model.json`) may list hardpoints of two
kinds, `missileTube` and `fighterLaunchBay`, each with a position and a
direction. DataPacker packs them, both client and server load them, and the
Battleship uses them. Nothing says where a module mounts, how far it may turn,
or where its barrels end.

The new models (hulls `Frigate`, `Fighter`, `Bomber`, `Saucer`; modules
`TwinBlasterTurret`, `BeamTurret`, `FixedBlaster`, `MissileLauncher`,
`RearTurret`, `RapidTurret`) are already committed under
`Projects/TestGame/Data/Models/<Name>/` with an empty `hardpoints` list. This
Plan extends the format and writes their entries. No game behavior changes.

Recommendations this Plan follows: the turning arc and the size belong to the
hull's hardpoint, not to the module, so one module can turn fully on one hull
and partly on another; and a module's barrel tips are hardpoints on its own
model.

## Design

### Two new kinds

| Kind | On | Extra keys |
| --- | --- | --- |
| `module` | A hull | `arcDegrees`, the whole arc from 0 to 360 centered on `direction`; `size`, `"small"`, `"medium"`, or `"large"` |
| `barrelTip` | A module | none |

- `arcDegrees` 0 is a fixed mount and 360 a full circle.
- `size` is the largest module the hardpoint takes. None of the ten models uses
  `large`, which is for the largest ships.
- Only the horizontal part of a `module` direction counts. Export fails when the
  aligned direction has none.
- The order of a hull's `module` entries is their identity: a ship's loadout is
  stored by that order.

`common::ReadModelMetadata` requires and checks the two keys for `module`, and
its version number goes up by one. Move every `*.model.json` in the checkout to
the new version in the same change; the old version is refused.

### Packed layout

- `PackedModelHardpoint` gains the half arc in radians and the size, zero for
  the other kinds.
- One hardpoint section follows the outline, in `ModelHardpointKind` order and
  in authored order within a kind. `ModelHeader` holds one 16-bit count per kind
  in place of its two counts, which keeps the header's size.
- One function in `Common/DataFile.h` returns the records of one kind. It
  replaces `MissileTubesOffset` and `FighterLaunchBaysOffset` for DataPacker,
  the engine's chunk check, and the game.

Bump the versions that the asserts beside these types name.

### ModelViewer

`Edit Hardpoints` gains the tabs `Modules` and `Barrel tips`, with their own
marker colors. A picked triangle on a deck faces up, which says nothing about
where a turret looks, so a new `module` entry starts facing the model's aligned
front. Each `module` row has controls for facing (degrees), arc (degrees), and
size, and its marker also draws the two edges of an arc between 0 and 360. Save
writes the new keys and version.

### Entries to write

| Model | Entries, in this order |
| --- | --- |
| `Frigate` | `module` front: facing the bow, arc 270, `medium`. `module` rear: facing the stern, arc 270, `medium` |
| `Fighter` | `module` left, then right: facing the bow, arc 0, `small` |
| `Bomber` | `module` front: facing the bow, arc 0, `small`. `module` rear: facing the stern, arc 120, `small` |
| `Saucer` | `module` center: facing the bow, arc 360, `small` |
| `TwinBlasterTurret` | two `barrelTip` |
| `BeamTurret` | exactly one `barrelTip` |
| The other four modules | one `barrelTip` per barrel or tube |

The Frigate's nose and the Fighter's spine have one more flat spot each. They
get no entry here and stay empty.

Reduce an arc that lets barrels swing through the hull's own shape. Check each
module's alignment: after it, the origin is the point the module turns about and
the barrels point along +X. Fix a wrong one in the sidecar's `offset` or
`rotationDegrees`. `navigationObstacle` is false on all ten.

A data build writes export outputs beside each model. Commit the ones that are
missing.

## Critical files

- `Common/ModelMetadata.h`
- `Common/DataFile.h`
- `DataPacker/Source/ExportJobs/ExportModel.cpp` and `ExportModel.h`
- `DataPacker/Source/ExportJobs/AGENTS.md`
- `Engine/Source/File/PackChunks.cpp`
- `Projects/ModelViewer/Source/ModelViewerUi.cpp`
- `Projects/ModelViewer/Source/ModelViewerMetadata.cpp`
- `Projects/ModelViewer/AGENTS.md`
- `Projects/TestGame/Source/Frame/Collections/Ships/ShipHitboxes.cpp`

## In scope

- `ModelHardpointKind`, `kpcModelHardpointKindNames`, `ModelHardpoint`, and
  `ReadModelMetadata`.
- `PackedModelHardpoint`, the counts and offset functions of `ModelHeader`, and
  their asserts and versions.
- The hardpoint part of `ExportModel::Export` and the model section check in
  `PackChunks.cpp`.
- ModelViewer's hardpoint tabs, markers, `PickHardpoint`, and
  `SaveModelMetadata`.
- `InitializeShipHitboxes`, only to read the two existing kinds through the new
  function.
- Every sidecar's version, and the hardpoints and alignment of the ten new ones.
- `## Model Alignment` and `## Source metadata authoring` in the two documents,
  and the line of `Documents/Features/Engine/EagerChunkCompression.md` that
  names a removed offset function.

## Out of scope

- Any game use of the new kinds; the turret Plans add it.
- Moving the Battleship's tubes or bays to the new kinds.
- Showing a module on a hull inside ModelViewer.
- Hardpoint names, and an up direction.

## Risk triggers and invariants

Tier 3: a serialized data layout that client and server both load.

- Packed positions, directions, and order of the existing Battleship hardpoints
  do not change.
- A chunk whose counts reach past its end is refused at load, as today.
- A bad sidecar value fails the export and is never corrected silently.

## Acceptance criteria

1. DataPacker exports, and ModelViewer and the client and server of every game
   project in the checkout build and start.
2. Each of these fails the export with a message naming the sidecar: the old
   version, a `module` without `arcDegrees` or `size`, an arc above 360, and a
   vertical `module` direction. Restore the files afterwards.
3. In TestGame, Battleships still launch missiles from their tubes and fleet
   Fighters still launch from their bay, and a replay passes the determinism
   check.
4. In ModelViewer, Save without an edit leaves a sidecar byte-identical, and a
   changed facing, arc, and size come back after a reload.
5. The user confirms in ModelViewer that every marker of the ten models sits
   where the module or barrel belongs
   (`.agents/references/visual-verification.md`).
