<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-17T20:41:40.534Z","dependsOn":[],"tier":1} -->
# Remove boilerplate comment above GetExpectedOutputKey

## Context

Round 2 `/comment-review` of the IBL cubemap orphan-reconciliation change
accepted finding `F1` (`Medium`, class `boilerplate`) and deferred it as a
separable finding at Review and resolve correctness.

In `DataPacker/Source/ExportJobs/ExportCubemapIbl.cpp:52`, the `//` comment
directly above `GetExpectedOutputKey` (`:53-56`) reads:

```cpp
// ASCII-folded normalized path key used by outputKeyCounts to detect multiple sources targeting the same output.
```

That line restates what the code already shows: `GetExpectedOutputKey`
(`:53-56`) is a one-line function returning
`common::ToLower(rOutputPath.lexically_normal().generic_string())`, and its
only caller in the file is `RunIblCubemapPass` (`:362-379`), which inserts the
key into `outputKeyCounts` and reports duplicate sources targeting the same
output. `Documents/C++StyleGuide.txt` rule 64 requires comments to state only
the constraint, invariant, ordering, or consequence the code cannot say itself.
The comment was written when the prior orphan-reconciliation comment above
`GetExpectedOutputKey` was replaced during the IBL orphan-reconciliation work,
leaving a comment that narrates the function body and sole call site.

## Design

The author recommends deleting the single `//` comment line at
`DataPacker/Source/ExportJobs/ExportCubemapIbl.cpp:52` rather than rewriting
it, because `GetExpectedOutputKey` (`:53-56`) and its single caller
`outputKeyCounts` (`:362-379`) already make the ASCII-folded normalization and
duplicate-output check self-evident, with no hidden invariant to document.

Risk tier 1 (`.agents/references/risk-tiers.md`): comment-only,
behavior-preserving local edit in `DataPacker` with no public signature,
determinism/CRC, serialization/`.pack`/`kiCubemapIblFingerprintVersion`,
replay, wire, client/server affinity, threading, allocation, shader, or
live-verification exposure. Build verification is `DataPacker` `Release|x64` via
`/compile` if required by the Change Workflow step script.

## Critical files

- `DataPacker/Source/ExportJobs/ExportCubemapIbl.cpp`

## In scope

- The single `//` comment line immediately above `GetExpectedOutputKey` in
  `DataPacker/Source/ExportJobs/ExportCubemapIbl.cpp` (`:52`).

## Out of scope

- Any code change to `GetExpectedOutputKey`, `outputKeyCounts`,
  `RunIblCubemapPass`, `ReconcileIblOutputs`, or any other function in
  `DataPacker/Source/ExportJobs/ExportCubemapIbl.cpp`.
- Every other comment in `DataPacker/Source/ExportJobs/ExportCubemapIbl.cpp`.
- `DataPacker/Source/ExportJobs/AGENTS.md` and all other files.

## Acceptance criteria

- The boilerplate `//` comment directly above `GetExpectedOutputKey` in
  `DataPacker/Source/ExportJobs/ExportCubemapIbl.cpp` is deleted.
- The diff removes only that comment line and leaves `GetExpectedOutputKey`,
  its callers, and every other line in the file unchanged.

## Notes

- Origin: accepted Round 2 `/comment-review` finding `F1` (`Medium`, class
  `boilerplate`), deferred as a separable finding at Change Workflow Step 6
  (Review and resolve correctness).
- No `dependsOn` edge is required.
