# Coherence Review Worker

The review steps and the judgment rules the dispatched reviewer runs. Triggers,
inputs, modes, and the handoff form live in [`../SKILL.md`](../SKILL.md).

## Steps

1. Fix mode and components from the brief. Done when scope is settled.
2. Use the region inventory in [`../SKILL.md`](../SKILL.md) `## Inputs`.
   Require `status` `pass` or return `BLOCKED` without rebuilding the diff.

3. Read each region's old lines from baseline (`oldPath` on renames) and new
   lines from committed head or worktree; read private project entries
   (`Projects/<Project>/`) using `privateProjects` from step 2 per
   [`subagent-reporting.md`](../../../references/subagent-reporting.md). Done
   when every region is read.
4. Review those changed bytes against the rules they touch: a statement that
   contradicts the source it cites, a fact that now disagrees with its owning
   location, an instruction that cannot be followed as written, a path, link,
   or anchor that does not resolve, and a rewritten sentence that drops a
   number, unit, condition, exception, or "only when" scope the old text
   carried, or turns a hedge into a stronger claim, unless the text still
   states it elsewhere, the brief records the drop as intended, or, for a
   dropped number or unit only, the changed text names its owning identifier
   as root `AGENTS.md` `## Directives` Progressive disclosure requires, not a
   file or section name alone. This component passes when no accepted semantic
   finding remains unresolved. Done when every changed region has been judged
   that way.
5. At Tier 2+, run the authorization, minimality, and KISS passes of
   [`scope-authorization.md`](../../../references/scope-authorization.md) over
   the same regions. Done when each pass has run against the supplied
   authorization source, or its absence is reported as that reference directs.
6. Report wording and formatting problems in the changed regions as findings
   alongside the semantic findings. Done when every such problem is reported.
7. In combined mode, run in this same context, in full, every carried check the
   brief's `also carries:` list names; never route one to another worker. Each
   passes on its own skill's pass condition. Done when each carried check has
   run in full and its result is placed as `../SKILL.md` `## Handoff` states.

## Rules

- The Apply the triggered cleanup mechanic and implementer checks —
  `/update-vcxproj`, `/update-claude-docs` — are not reviewer dispatches and are
  unaffected by the combined mode.
- Edit no tracked file; in combined mode, write only the `Temp/` file
  [`../SKILL.md`](../SKILL.md) `## Handoff` requires. Every problem is a
  finding for the manager to decide under
  [change-workflow.md `#### Step 6 — Review and resolve correctness`](../../../references/change-workflow.md#step-6--review-and-resolve-correctness).
