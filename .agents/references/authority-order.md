# Authority order for plan decisions

The authority order itself, and the rule that a contradiction is surfaced as a
residual instead of silently resolved, are in root
[AGENTS.md](../../AGENTS.md) `### Diagnosis Discipline`.

Plans are agent-authored, so wherever a plan is consumed — preparation,
alternatives exploration, review, and plan authoring — a plan-internal decision
binds only when the user's own words choose it: the user's message itself, or a
card or brief quoting it. Approving a presentation or picking an option chooses
every decision its text stated, including accepted recommendations. Cards, and
briefs not citing a snapshot or grill `Decision detail file` embodying those
decisions (e.g., Step 2 `/prepare-change` redrafts), quote both the reply and
presented text; briefs citing such a file omit the presented text
([`subagent-reporting.md`](subagent-reporting.md) `## Task brief`). Unstated
details, unquoted card or brief claims, and unquoted plan prose bind nothing
(including for reviewers); main enforces recorded user choices when deciding
findings ([`change-workflow.md`](change-workflow.md) `### Delegation roles`). A
plan's `## In scope` and `## Out of scope` boundaries and its execution card's
`Interfaces and invariants` are plan-internal decisions that bind on these same
terms, except as the ceiling a finished change is measured against, which
[`scope-authorization.md`](scope-authorization.md) governs. Hard binding
language such as "decided" or "not an option" is reserved for such user-chosen
decisions.
