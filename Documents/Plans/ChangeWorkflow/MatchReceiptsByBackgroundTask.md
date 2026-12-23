<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T23:23:22.002Z","dependsOn":[],"tier":2} -->
# Fix: Get-TranscriptProjection.ps1 — receipts read from a background task print no row when the launch used a variable

## Context

`.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1`
prints one `bridge-delivery` row for each `Invoke-Codex.ps1` receipt a session
got back. The checkpoint reviewer uses those rows to match large results to the
Codex run that made them
(`.agents/skills/next-plan-checkpoint-review/references/worker.md`).

When a Codex launch runs in the background, a later call often reads the
receipts from the task's output file. The script must then find which launch
each receipt belongs to. It fails when the launch command held a shell variable,
as in `-OutFile Temp/out-$s.txt` inside a loop, and prints no row.

Confirmed root cause: `Resolve-TrackedBridgeToolUseId` (line 705) knows two ways
to find the launch, and both compare text from the unexpanded command with a
value from the receipt:

- The receipt's `runId` against the `-Wait` argument (line 706). `-Wait $id`
  never equals a real run ID.
- The receipt's `outFile` against the `-OutFile` argument (line 713).
  `temp/out-$s.txt` never equals a real path.

Reproduced with synthetic Claude transcripts. Each has a `PowerShell` `tool_use`
that runs Codex, its `tool_result` whose record carries
`toolUseResult.backgroundTaskId` `b1`, a second `tool_use`, and that call's
`tool_result` holding the receipts, each at the start of its line:

| First command | Second command | `bridge-delivery` rows today | Correct |
|---|---|---|---|
| one launch, `-OutFile Temp/out-a.txt` | reads `tasks\b1.output` | 1 | 1 |
| loop of two launches, `-OutFile Temp/out-$s.txt` | reads `tasks\b1.output` | 0 | 2 |
| loop of two waits, `-Wait $i` | reads `tasks\b1.output` | 0 | 2 |
| one launch, `-OutFile Temp/out-$s.txt` | reads another file | 0 | 0 |

## Design

Recommended: use the background task ID as a third way to find the launch. The
host gives that ID in the result of the call it moved to the background, and the
task's output file is named after it, so the link needs no value from the
command.

- When a tracked bridge call's `tool_result` record has a
  `toolUseResult.backgroundTaskId`, remember which `tool_use_id` it belongs to.
- When a later `tool_use` input contains a remembered task ID, remember the
  launch for that reading call.
- In `Resolve-TrackedBridgeToolUseId`, when neither `runId` nor `outFile` finds
  a launch, return the one the reading call is linked to. When the call is
  linked to more than one launch, return nothing, as today.

A trial of this design gave the "Correct" column for every row above. On the 17
past session transcripts on this machine that had an unmatched receipt, it added
105 `bridge-delivery` rows in 12 sessions, 88 of them `findings=yes`. It removed
or changed no row, and no reading call was linked to more than one launch.

Not recommended: treating the variable in `-OutFile` as a wildcard. It does not
cover `-Wait $id`, and it can pick the wrong launch: past sessions used the same
`-OutFile` text in several launches, and in one session it matched 4 receipts to
launches that did not make them.

## Critical files

- `.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1`

## In scope

- `Resolve-TrackedBridgeToolUseId` and its one call.
- `$state`: the entries that hold the two new links.
- The Claude `tool_use` and `tool_result` branches of the main loop: recording
  those links.
- The header comment's `bridge-delivery` entry, which names `runId` and
  `outFile` as the only ways to find the launch.

## Out of scope

- `$script:BridgeReceiptOrSeparatorPattern`, `Find-BridgeOuterReceipt`,
  `Write-BridgeDeliveryProjection`, and every row format.
- The `agy` branch, whose deliveries already carry the launch's ID.
- How the script finds launches and waits in a command. A launch it does not
  recognize, such as one whose script path is a variable (`-File $s`) or whose
  arguments are splatted, still gets no rows.
- `.agents/scripts/Invoke-Codex.ps1`.
- Any transcript path or transcript text in the repository.

## Acceptance criteria

Run the script on synthetic transcripts under `Temp/`:

- Each case in the `## Context` table gives its "Correct" number of rows, and
  each row carries the `tool_use_id` of the first command.
- A call that reads the output files of two background launches with variable
  `-OutFile` paths prints no `bridge-delivery` row.
- Every run exits 0 and its last row is `checkpoint-span`.

The static-checks runner, invoked as `.agents/references/change-workflow.md`
`#### Step 5 — Run targeted pre-review checks` documents it, reports every row
the change triggers passing.

## Notes

Tier 2: the fix changes which rows one read-only tool prints, which is scoped
tool behavior in `.agents/references/risk-tiers.md` `### Risk tiers`. It touches
no Tier 3 surface.

A `next-plan-checkpoint-review` receipt found this way also goes through
`Write-BridgeDeliveryProjection`, which can record it as that checkpoint's
handoff. The `checkpoint-span` row may then change, as it does today for a
launch with a plain `-OutFile` path.

Origin: found while preparing a change to how the same script finds a receipt
inside its line. That change leaves the search for the launch alone, and no
acceptance criterion of it covers this. The defect came with
`Resolve-TrackedBridgeToolUseId` in commit 6f12e8753.
