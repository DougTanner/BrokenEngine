<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T13:35:13.637Z","dependsOn":[],"tier":1} -->
# Name kuiModels in the ship hitbox table comment

## Context

The comment above `kShipHitboxTypes`
(`Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/ShipHitboxes.h:33`)
reads:

```text
// Indexed by ShipType; each per-model array by ShipController, matching each type's Render model table.
```

"Render model table" is no identifier and appears nowhere else in the
repository. The table it means is the file-local `kuiModels` array each ship
type's Render file defines: `Battleships/BattleshipsRender.cpp:21`,
`Fighters/FightersRender.cpp:22`, and `Omnis/OmnisRender.cpp:24`, all under
`Projects/BrokenEngineSandbox/Source/Frame/Collections/`. Each lists its fleet
model, then its random-spawn model, the order of `ShipController`
(`Ships/ShipTypes.h:31`) and of every per-model array in `kShipHitboxTypes`.
The comment's claim is therefore true; only the name is wrong.

Root cause: the comment uses a coined name where `Documents/C++StyleGuide.txt`
rule 64 requires the code identifier, so a reader searching for the table finds
nothing.

Origin: a Medium `/comment-review` finding, accepted and deferred as separable
in Review and resolve correctness of the change that sizes ship effects from
the model that spawns them. That change was reviewed as uncommitted work on
baseline `d7fc56a02d71f1f8c7e13fe3d6ea7db0fe1b0667`, where the comment already
used the coined name at line 30; the change reworded the rest of the sentence.
No acceptance criterion depended on it.

## Design

Recommended replacement, which keeps the sentence and swaps only the coined
name for the identifier and where it lives:

```text
// Indexed by ShipType; each per-model array by ShipController, matching kuiModels in each type's Render file.
```

## Critical files

- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/ShipHitboxes.h`

## In scope

- The one-line comment directly above `kShipHitboxTypes` in `ShipHitboxes.h`.

## Out of scope

- Every value, declaration, and other comment in `ShipHitboxes.h`.
- `kuiModels` and the Render files that define it.

## Notes

- Tier 1: a comment-only documentation edit with no behavior, signature, or
  invariant exposure. It touches no simulation, CRC, serialization, `.pack`,
  wire, replay, threading, or shader content.
- The diff alone decides completion.
