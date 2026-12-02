# Skill Skeleton

The consumption shapes and body order every `.agents/skills/` skill follows,
and the checklist a reviewer applies to it. Frontmatter and package mechanics
belong to `/external-skill-creator` validation mode; layering and size
thresholds belong to `/progressive-disclosure-review`.

## Consumption shapes

Choose a shape by who consumes the workflow. The presence of
`references/worker.md` is the mechanical discriminator; host `context` and
`agent` metadata do not select a shape. Their paired-field rule belongs to the
[`frontmatter-schema.md` Fields](../skills/external-skill-creator/references/frontmatter-schema.md#fields).

- A main-session skill has no `references/worker.md`. Its complete workflow is
  consumed by the invoking session, which may delegate work. Put every ordered
  section in `SKILL.md`; apply [`type-main-session.md`](type-main-session.md).
- A subagent skill has `references/worker.md`. Its `SKILL.md` is the public
  dispatcher contract, and its worker reads the public file plus the private
  executor procedure. Split the ordered sections as described below; apply
  [`type-subagent.md`](type-subagent.md).

## Section order

1. `Purpose` (`SKILL.md`) — what the skill produces, in at most 240
   characters, counted with leading indentation removed and each line break as
   one character.
2. `When to use` (`SKILL.md`) — triggers only.
3. `Inputs` (`SKILL.md`) — which task-brief fields from
   [`subagent-reporting.md`](subagent-reporting.md) the skill consumes.
4. `Steps` — numbered, one imperative each, each ending on a checkable
   done-condition, no paragraph or list item over 320 characters, counted as
   in item 1.
5. `Handoff` (`SKILL.md`) — the skill's extension fields, fixed shared values,
   and narrowed row forms as plain lines, or as a row-form fence holding no
   shared field name; it never re-renders the shared form from
   [`subagent-handoff.md`](subagent-handoff.md), `## Handoffs`. Applying
   [`subagent-reporting.md`](subagent-reporting.md)'s 'What main does with each
   field' table, mandate inline only what the table gives main an action for,
   and no more text than that action needs, however short the excess is;
   `subagent-handoff.md`'s `## Handoffs` field rules still govern the return. An
   extension field's own line counts when main acts on it as it acts on the
   field it extends; text main must present or ask verbatim also counts;
   everything else is cited as path plus selector.
   A field that judges each item of a supplied list carries a `<n>/<total>`
   count line, `<n>` named for what it counts, closed by the field's own
   passing word (`passed`, `traced`, `settled`), followed only by the items
   that did not pass, each citing where its settling evidence lives as a path
   plus selector or as the handoff row that holds it, never restating it.
   The `Handoff` of a skill an inbound workflow requirement has a worker run
   inside that worker's own task, rather than as a separate dispatch, as
   evidence for that task also carries a run-as-evidence sentence addressed to
   that worker: the skill's decisive field plus a citation of the
   run-as-evidence rule in `subagent-handoff.md` `## Handoffs`.
6. `Rules` — judgment no step owns, as bullets.
7. `References` (`SKILL.md`) — each linked file owning one topic.

Omit a section the skill has no content for; never reorder.

## Section placement

Every section of a main-session skill belongs in `SKILL.md`.

For a subagent skill, `Purpose`, `When to use`, `Inputs`, `Handoff`, and
`References` belong in `SKILL.md`; `Steps` and `Rules` belong in
`references/worker.md`. Text the dispatcher must present or ask verbatim belongs
in a `Handoff` subsection — or, when `change-workflow.md` holds the dispatch
recipe, in a linked main-owned `.agents/references/` reference (in
`Get-TranscriptProjection.ps1`'s `$script:MainOwnedReferenceDocs`) holding
post-return comparison and presentation.

`SKILL.md` links `references/worker.md` from `References` as its worker-entry
line, which opens with the private marker so a session that only dispatches
never loads the private steps into its context:

```
- [`references/worker.md`](references/worker.md) — private: read it only if you are the session executing this skill. <what it holds>.
```

`SKILL.md` on its own — or `change-workflow.md` plus that linked reference —
must suffice for main to dispatch the worker and to present or ask anything
verbatim; missing text main must deliver verbatim is the failure this rule
prevents. Text main reads to decide whether or how to dispatch — triggers,
inputs, verbatim presentations and questions — is public even when it would
otherwise fall under `Steps` or `Rules`. The role a dispatch of the worker uses
is named in `SKILL.md`, in backticks, one per mode when modes use different
roles; [`change-workflow.md`](change-workflow.md) `### Delegation roles` owns
the rule.

Each other reference is linked from `references/worker.md` when only the
executor reads it, or from `SKILL.md` when the dispatcher reads it. A
main-session skill links every needed reference from `SKILL.md`.

## Shared vocabulary

Status and severity words are the ones the shared handoff form in
`subagent-handoff.md` lists; the severity words are defined in its
`## Severity`. Introduce no other status or severity term.

## Reviewer checklist

- Every action the previous body required is present exactly once across the
  files the selected consumption shape permits.
- Worker-reference presence, section placement, and host metadata follow
  `## Consumption shapes` and `## Section placement`.
- A subagent `SKILL.md` links `references/worker.md` with the private marker
  line from `## Section placement`; a main-session package has no worker file.
- `## Handoff` follows `## Section order` item 5, its run-as-evidence sentence
  included.
- Size and layering pass `/progressive-disclosure-review`.
