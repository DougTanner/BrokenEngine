<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T22:12:47.521Z","dependsOn":[],"tier":2} -->
# Give the right advice when a new Plan fails validation

## Context

`.agents/scripts/New-PlanFile.ps1` writes a Plan, stages it, and runs
`plan validate`. After any failure other than `busy` and `guard-unavailable`,
its `plan.validation-failed` message (`:364`) says to "fix the body and
revalidate". `.agents/references/new-plan-file.md` `## Result`, second
paragraph, says the same ("correct the body and revalidate").

The body is never the cause. `ParsePlanBytes`
(`Tools/WorktreeCli/PlanMetadata.cpp:103`) reads only the first line, the
metadata marker. The real failures are of two kinds:

- **Code `invalid-plans`, exit 0** (`RunValidate`,
  `Tools/WorktreeCli/PlanScheduler.cpp:259`, `:298`). The diagnostics are
  `invalid-metadata`, `dependency-cycle`, and `dependency-excluded`. Validation
  covers the whole tree, so they may name a Plan other than the new one.
- **Any other code, nonzero exit**, such as `scan-failed` (`:187`, `:193`) or
  `storage-failed` (`:157`). Editing a Plan's body or metadata does not fix
  these.

An author who follows today's advice edits a correct body, and the failure
stays. This comes from reading the code; no failing `plan validate` was run.

A fix that changed only the message and the document was written and then backed
out, because it changes what agents do and so is not Tier 1. It also lacked the
metadata wording and the comment change below.

## Design

Recommended wording for the message at `:364`, 225 characters against the cap in
`$script:MaximumMessageLength`:

> Plan file was written and left staged, but 'plan validate' did not pass. For
> validation.code 'invalid-plans', fix the metadata of the Plans named in
> validation.diagnostics and revalidate; for any other failure, tell the user.

"Any other failure" includes output that is not valid JSON, which leaves no
`validation.code`.

The comment at `:362` says the Plan stays staged so the caller can fix its body.
Give the reason that remains true: the Plan is kept so its text need not be
written again.

In the document paragraph, replace "correct the body and revalidate" with
"follow the returned `message`", so the advice lives only in the script. Add no
net text.

## Critical files

- `.agents/scripts/New-PlanFile.ps1`
- `.agents/references/new-plan-file.md`

## In scope

- `New-PlanFile.ps1`: the `plan.validation-failed` message text (`:364`) and the
  comment above it (`:362`).
- `new-plan-file.md` `## Result`: the second paragraph.

## Out of scope

- Control flow, exit codes, the `plan.validation-failed` code, and the result
  schema.
- The `scheduler.busy` and `scheduler.guard-unavailable` branches and the
  document paragraph about them.
- `WorktreeCli` and its diagnostics.

## Acceptance criteria

- For `invalid-plans`, the message says to fix the metadata of the Plans named
  in `validation.diagnostics`; for every other failure that reaches it, it says
  to tell the user.
- The message fits within `$script:MaximumMessageLength`.
- Neither the comment nor the document paragraph tells the author to fix the
  Plan body, and the document has no net text added.

## Notes

Tier 2: the message and the instruction file change what an agent does after a
failure (`.agents/references/risk-tiers.md` `### Risk tiers`). No runtime,
serialization, or build exposure.

An unreadable Plan file is also reported as `invalid-metadata`, with the
diagnostic message "could not read plan bytes" (`PlanMetadata.cpp:211`). The
diagnostic itself states that cause, so the recommended wording does not treat
it separately.
