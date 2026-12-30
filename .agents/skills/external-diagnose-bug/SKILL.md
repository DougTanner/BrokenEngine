---
name: external-diagnose-bug
description: >-
  Find and prove the root cause of a bug or performance regression before a fix
  exists or after one fails its retest. Use when the user says "diagnose" or
  "debug this", or reports something misbehaving, desyncing, mismatched CRC, or
  slow, or when a fix fails its Change Workflow retest. Diagnosis only — never
  fixes, commits, or lands.
allowed-tools: [Read, Grep, Glob, Edit, Write, PowerShell]
---

# Diagnose Bug

## Purpose

Take a bug from "something is broken" to a root cause proven by evidence,
stopping at the handoff; `/resolve-findings` and the Change Workflow own the
fix.

Adapted from an external MIT-licensed skill; see [LICENSE](LICENSE).

## When to use

- The user says "diagnose" or "debug this".
- The user reports something misbehaving, desyncing, mismatched CRC, or slow.
- A fix fails its retest at the Change Workflow Review and resolve correctness
  step.

## Inputs

Dispatch one `implementer` per `../../references/subagent-reporting.md`
`## Task brief` with symptom, expected behavior, reproduction scope, baseline
when present, cited readable logs/captures/command outputs, and optional
probe-build targets/configs ([`/compile`](../compile/SKILL.md) `## Inputs`). On
standalone briefs, omit user-proposed fixes and unverified cause theories. A
Review and resolve correctness dispatch also names that origin, cites the
failed-retest output, tags the fix's stated root cause as an unproven
hypothesis, and passes any printed diagnosis trigger count. Name any missing
input needed to reproduce.

## Handoff

Return [`subagent-handoff.md`](../../references/subagent-handoff.md)
`## Handoffs`, extended below. Confine the handoff and any `Temp/` note to those
fields, leaving edit prescriptions and caller audits to downstream steps:

- `Root cause` — one sentence with `file:line` (keyed per key on multi-key
  diagnosis rows).
- `Proposed acceptance check` (omit on diagnosis rows) — the check that settles
  the signal (e.g. inspection, `/compile`, or a profiling baseline); a harness
  scenario or replay determinism check only where root `AGENTS.md` Live
  verification allows a launch.
- `Instrumentation removed` — `yes` with the marker searched, or `none added`.
- `Wrap-up options` (diagnosis row, including `BLOCKED`) — per key or sub-part,
  [`change-workflow.md`](../../references/change-workflow.md) Review and resolve
  correctness options (naming missing evidence when unassessable), or `none`.

Record each retained probe once, never repeating it across rows or fields:

- `Decisive checks` — standalone: one inline `Reproducing signal:` row (exact
  command or inspection and red result), other retained one-line probe verdicts,
  and `Ruled out:` rows (one per hypothesis, citing its owning row or `Evidence`
  selector without repeating outputs). Diagnosis rows: omit `Ruled out:` and
  pair any needed non-round focused rerun instruction with its observed red
  result once (keyed per key).
- `Evidence` — keep causal proof beyond `Reproducing signal:` and bulk per-run
  probe logs file-backed per `subagent-handoff.md` `## Handoffs`, stating what
  each proves. On diagnosis rows, put missing evidence/blocker here when blocked
  before reproduction; on multi-key rows, emit one keyed row per key (proof
  selector or missing evidence/blocker).

Use `Residuals` only for `references/worker.md` step 19; on diagnosis rows, a
missing input, environment, or verification step blocking reproduction, a
focused rerun, or call-site verification; or outside them, an unproven branch or
missing environment/input.

`Changed files` is `none` (no tracked edits remain at handoff).

Use `PASS` only when the root cause (or every assigned key on a diagnosis row)
is proven; otherwise `BLOCKED`, naming the missing evidence, input, or
environment (replacing any user prompt on every dispatch).

## References

- [`references/worker.md`](references/worker.md) — private: read it only if you
  are the session executing this skill. The numbered diagnosis steps and rules.
