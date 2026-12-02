# Lens Reviewer Handoff

The rows a lens reviewer returns in the shared handoff form of
[`subagent-handoff.md`](../../../references/subagent-handoff.md) `## Handoffs`,
which [`../SKILL.md`](../SKILL.md) step 9 requires.

## Rows

- A `Findings` row's severity follows `subagent-handoff.md` `## Severity`; its
  claim names the category and the symbol or contract; its evidence holds the
  repository-observed fact with any controlling authority citation, then
  `Impact` (concrete architectural or invariant consequence), `Correction`
  (smallest structural correction or investigation needed), and
  `Confidence: HIGH | MEDIUM | LOW`.
- Lens D alone adds its four evidence parts after the fact: `Interface surface`
  (caller/verification knowledge), `Deletion` (where complexity goes), `Seam`
  (actual variants or controlling invariant), and `Locality/leverage`
  (concrete payoff).
- Each External Claim Verification Request step 10 requires is one `Residuals`
  row.

## Overflow

A native reviewer overflows by `subagent-handoff.md` `## Handoffs`. A bridged
reviewer follows [`codex-bridge.md`](../../../references/codex-bridge.md)
`## Rules`; when its rows would reach the shared cap, it returns the rows it
completed, a partially covered file's included, plus one `Residuals` row naming
the first unfinished `path:line` in manifest order.
