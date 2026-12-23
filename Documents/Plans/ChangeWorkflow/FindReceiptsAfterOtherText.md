<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T22:05:09.946Z","dependsOn":[],"tier":2} -->
# Fix: Get-TranscriptProjection.ps1 — Codex receipts that do not start their line print no row

## Context

`.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1`
prints one `bridge-delivery` row for each `Invoke-Codex.ps1` receipt a tracked
call returns. A receipt is one line of JSON that starts with
`{"schemaVersion":"broken-engine-codex-run/v2"`. When other text stands before
the receipt on its line, no row is printed.

Confirmed root cause: `$script:BridgeReceiptOrSeparatorPattern` (line 126),
which `Find-BridgeOuterReceipt` (line 626) matches against the result text,
accepts a receipt only at the start of a line, optionally after a line number,
or after `content=` or a `<result>`, `<output>`, or `<stdout>` tag. Session
commands produce two other forms:

- A label the command printed first, as in `A-all exit=0 {"schemaVersion":...`.
- The last line of an output file that has no line end, as in
  `[PASS]{"schemaVersion":...`.

Measured on this machine's main-session transcripts for this repository, 145
receipts in 26 results have one of these forms. The checkpoint reviewer reads
the `bridge-delivery` rows as the record of what each launch returned
(`.agents/skills/next-plan-checkpoint-review/references/worker.md`), so it does
not see those receipts.

Reproduced with a synthetic Claude transcript. Each case is one `PowerShell`
`tool_use` that launches Codex and its `tool_result`; `R` is a receipt with
status `running` and its own `runId`:

| Result text | `bridge-delivery` rows today | Correct |
|---|---|---|
| `R` | 1 | 1 |
| `A-all exit=0 R` | 0 | 1 |
| a text line, then `[PASS]R` | 0 | 1 |
| `A R`, then `B R` on the next line | 0 | 2 |
| `A R` with status `completed`, then a `--- findings ---` line | 0 | 1, `findings=yes` |
| `The receipt R is printed.` | 0 | 0 |

## Design

Recommended: in `$script:BridgeReceiptOrSeparatorPattern`, let the
`(?<json>...)` alternative match anywhere in a line, and keep the current line
start rule for `(?<sep>--- findings ---)` only:

```text
(?m)(?:(?:^|content=|<(?:result|output|stdout)>)[ \t]*(?:\d+(?:\u2192|\t))?[ \t]*(?<sep>--- findings ---)|(?<json>\{"schemaVersion":"broken-engine-codex-run/[^\r\n]*?))(?:[ \t]*</(?:result|output|stdout)>)?[ \t]*\r?$
```

The receipt must still run to the end of its line, so a receipt quoted in the
middle of a sentence is not valid JSON and prints no row.

A trial of this pattern gave the "Correct" column for every row above. On the
441 session transcripts that hold a receipt it only added `bridge-delivery`
rows: 147 in 19 sessions, 22 of them `findings=yes`. No existing row was removed
or changed, and no added row repeated a run already printed from the same line.

Not recommended: listing the known labels in the pattern, because commands
choose their own labels.

## Critical files

- `.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1`

## In scope

- `$script:BridgeReceiptOrSeparatorPattern`.

## Out of scope

- `Find-BridgeOuterReceipt`, `Resolve-TrackedBridgeToolUseId`,
  `Write-BridgeDeliveryProjection`, and every row format.
- How the script finds launches and waits in a command.
- `.agents/scripts/Invoke-Codex.ps1` and how sessions print its output.
- Any transcript path or transcript text in the repository.

## Acceptance criteria

Run the script on a synthetic transcript under `Temp/`:

- Each result in the `## Context` table gives its "Correct" result.
- A receipt after a line number and a tab, and one inside `<output>` tags, still
  print their row.
- The run exits 0 and its last row is `checkpoint-span`.

The static-checks runner, invoked as `.agents/references/change-workflow.md`
`#### Step 5 — Run targeted pre-review checks` documents it, reports every row
the change triggers passing.

## Notes

Tier 2: the fix changes which rows one tool prints, which is scoped tool
behavior in `.agents/references/risk-tiers.md` `### Risk tiers`. It touches no
Tier 3 surface.

Origin: found while preparing a change to how the same script finds Codex
launches. That change's goal covers only receipts that start their line, so no
acceptance criterion of it covers this. The line start rule came with commit
e5d36fc22, before that change.
