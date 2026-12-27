<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T02:49:10.199Z","dependsOn":[],"tier":1} -->
# Name Cell::iConfirmedTick in Harness Command Reference

## Context

In `.agents/skills/agent-harness/references/command-reference.md` (lines
333-336), the `describe_scene` bullet's `cellStates` sentence reads:

```text
  `cellStates` has one row per `subscribedCoords` entry and reports that cell's
  reconciliation state: `confirmedTick` is -1 until the cell adopts a full
  state, and again after a resync reset, and `tailTick` is the newest snapshot
  tick.
```

The owning code is `engine::Cell::iConfirmedTick` in
`Engine/Source/GameBase.h:89` (`int64_t iConfirmedTick = -1;`), which
`BuildCellState` in `Engine/Source/Agent/Commands/DescribeScene.cpp:24` copies
directly into `result["confirmedTick"]`.

Root cause: the reference copies the numeric sentinel `-1` owned by
`engine::Cell::iConfirmedTick` instead of naming the owning identifier. Root
`AGENTS.md` (`## Directives`, Progressive disclosure) requires docs to name the
owning identifier and never copy numbers, defaults, ranges, or tuning values
that code owns.

Origin: a pre-existing, out-of-scope residual reported by
`/progressive-disclosure-review` during the `Cell::TailFrame` return-reference
change on baseline `df6969820ade0c60919ce4b8e1fe66616e2cff8c`. That baseline
already held the `confirmedTick` `-1` wording at
`.agents/skills/agent-harness/references/command-reference.md:334-335`; the
change only deleted the obsolete `tailTick` `-1` clause and rewrapped the
sentence. No acceptance criterion of that change depended on the
`confirmedTick` sentinel text.

## Design

Recommended edit: update the `cellStates` sentence in the `describe_scene`
bullet of `.agents/skills/agent-harness/references/command-reference.md` to
replace the copied `-1` sentinel with the owning identifier
`Cell::iConfirmedTick` (`Engine/Source/GameBase.h`), keeping the rest of the
bullet unchanged:

```text
  `cellStates` has one row per `subscribedCoords` entry and reports that cell's
  reconciliation state: `confirmedTick` starts at `Cell::iConfirmedTick`'s
  default (`Engine/Source/GameBase.h`) until the cell adopts a full state (and
  after a resync reset), and `tailTick` is the newest snapshot tick.
```

Reflow only the edited sentence to stay within 80 columns. Naming
`Cell::iConfirmedTick` removes the duplicated literal while keeping the field's
unconfirmed meaning clear without changing any command or agent behavior.

## Critical files

- `.agents/skills/agent-harness/references/command-reference.md`

## In scope

- The `confirmedTick` sentinel wording in the `describe_scene` `cellStates`
  sentence of `.agents/skills/agent-harness/references/command-reference.md`,
  plus 80-column reflow of that sentence.

## Out of scope

- Other commands, bullets, and copied numbers elsewhere in
  `.agents/skills/agent-harness/references/command-reference.md`.
- `Engine/Source/GameBase.h`, `Engine/Source/Agent/Commands/DescribeScene.cpp`,
  and all other C++ or shader files.

## Notes

- Risk trigger: Tier 1 — documentation-only rewording of unchanged
  `describe_scene` output semantics in
  `.agents/skills/agent-harness/references/command-reference.md` with no
  agent-behavior, code, signature, layout, or invariant change.
  Determinism/CRC, serialization, `.pack` / `kiVersion`, replay, wire,
  affinity, threading, allocation, shader, build, and live-verification paths
  are untouched.
- The diff alone decides completion; no build or live check is needed.
