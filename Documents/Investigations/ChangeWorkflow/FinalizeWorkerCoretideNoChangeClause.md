# Finalize worker's Coretide no-change clause

A review found that `.agents/skills/finalize-changes/references/worker.md`
`## Steps` step 3 (lines 115-121) keeps a hand-applied rule a program could
decide: when the worker's own `Invoke-FinalizeCoretide.ps1 -Prepare` reports
`none` (`coretide.no-changes`) and the brief carries no step-9 proven Coretide
landing result, each Coretide path of `landing.reviewed` counts as a recorded
no-change decision. The root `AGENTS.md` `## Directives` instruction-changes
rule makes such a rule a script or tool result wherever a program can decide
it. A decision is needed first, so this record sits here. Line numbers are at
the commit that adds this record.

## What the clause covers

`-Prepare` reports `none` with code `coretide.no-changes` only when the clone
holds no commit its upstream lacks
(`.agents/skills/finalize-changes/scripts/Invoke-FinalizeCoretide.ps1`
lines 106-107), so the Coretide merge base with upstream is `HEAD` itself.

`Get-SessionChangeInventory` in `.agents/scripts/SessionChangeInventory.psm1`
reads the `Coretide-Snapshot` and `Coretide-Baseline` lines from the message
of any commit-valued head (`Get-InventoryRoundField`, lines 1178-1181; read
for the head at line 1502). A present `Coretide-Snapshot` replaces the
clone's `HEAD` as the Coretide head (line 1515); without
`-LandedCoretideCommit`, a present `Coretide-Baseline` replaces the merge
base as the Coretide baseline (line 1511). Nothing limits this to
review-round snapshots, so a `-Landing` head whose message carries those
lines gets them too.

So the clause covers Coretide rows of `landing.reviewed` only when the
`-Landing` head's message carries either line. Each line applies on its own,
so a `Coretide-Baseline` line alone can yield rows from that baseline to the
clone's `HEAD`. When the message carries neither, the baseline and head are
both the clone's `HEAD`, `landing.reviewed` holds no Coretide row, and the
clause's scope is empty.

## Open decision

Should the `-Landing` inventory's `landing.reviewed` honor or ignore
`Coretide-Snapshot` and `Coretide-Baseline` lines in the head's message? A
`-Landing` inventory whose head's message carries either line never passes
(`Get-ReviewRoundCoverageFailure` in
`.agents/scripts/SessionChangeInventory.psm1`), and the worker uses only a
passing one, so it never acts on the rows those lines produce.

## Routes

- Ignored: the clause's scope is always empty, and it can be deleted. Verify
  the deletion against a landing commit whose message carries both lines and
  against one whose message carries only `Coretide-Baseline`.
- Honored: the clause reaches only rows the worker never acts on. Replacing
  it needs path-specific evidence, so that a declared Coretide landing-set path
  missing from `landing.reviewed` without a recorded no-change decision still
  blocks.
