<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-08T22:38:13.188Z","dependsOn":[],"tier":2} -->
# Harden Codex Bridge Failure Handling, Fallback Brief Order, and Stdout Framing

## Context

Audited workflow incidents in `.agents/references/codex-bridge.md` and
`.agents/scripts/Invoke-Codex.ps1` show four defects in current source:

1. **Deterministic content-filter refusals trigger retries and session-wide
   fallback**: `.agents/references/codex-bridge.md:129-139` retries every
   non-quota `failed` run twice and then switches the entire session to native
   `reviewer` fallback. Deterministic OpenAI content-filter/policy refusals on
   one brief fail identically on retry and do not indicate a broken Codex
   session, yet currently waste retries and disable Codex for the rest of the
   session.
2. **Unspecified retry wait mechanism**:
   `.agents/references/codex-bridge.md:133-135` instructs callers to wait 10
   seconds before the first retry and 60 seconds before the second "using a
   timer" without naming a host-independent mechanism. When foreground sleep
   is blocked or unavailable, callers skip the last retry.
3. **Ambiguous native-reviewer fallback brief join order**:
   `.agents/references/codex-bridge.md:136-138` tells callers to join the
   launch's prompt and shared files "as `Invoke-Codex.ps1` `.NOTES` joins
   them" without stating the order directly, causing callers to join `<prompt>`
   before `<shared>` instead of `<shared>`, blank line, then `<prompt>`.
4. **Missing trailing newline between paired `-Wait` outputs**:
   `.agents/scripts/Invoke-Codex.ps1:580` (`Format-CodexStdout`) and `:935`
   (`Wait-Run`) preserve the absence of a trailing newline when `$done.outFile`
   lacks one and write directly to `[Console]::Out.Write(...)`. When paired
   `-Wait` runs execute in sequence, the first run's final verdict line runs
   directly into the second run's opening JSON receipt with no newline
   separator.

## Design

Recommended approach:

- In `.agents/references/codex-bridge.md` `## Rules` (`:121-141`):
  - Classify deterministic OpenAI content-filter/policy refusals as a
    single-run non-retryable fallback to native `reviewer` for that brief
    alone, without triggering session-wide fallback.
  - State the fallback join order explicitly (`<shared>`, blank line, then
    `<prompt>`) so callers do not have to cross-reference `Invoke-Codex.ps1`
    `.NOTES` to avoid inverting the order.
  - Replace "using a timer" with the launcher's `-DelaySeconds` parameter for
    the 10-second and 60-second retry waits.
- In `.agents/scripts/Invoke-Codex.ps1`:
  - Add an optional `-DelaySeconds` parameter (default `0`, non-negative) that
    sleeps inside the launcher before launching Codex, so retry backoff runs
    reliably without host-side `Start-Sleep`. Document it in `.NOTES`.
  - In `Wait-Run` (`:935`, or `Format-CodexStdout` at `:580`), ensure the
    emitted stdout ends with a newline (`\n`) so any subsequent receipt or
    verdict starts on a fresh line.

## Critical files

- `.agents/references/codex-bridge.md`
- `.agents/scripts/Invoke-Codex.ps1`

## In scope

- `.agents/references/codex-bridge.md`: `## Rules` (`:121-141`) for
  content-filter classification, `-DelaySeconds` retry wait usage, and explicit
  fallback brief join order.
- `.agents/scripts/Invoke-Codex.ps1`: `-DelaySeconds` parameter and `.NOTES`
  documentation; trailing-newline framing in `Format-CodexStdout` (`:580`)
  and/or `Wait-Run` (`:935`).

## Out of scope

- Changing Codex sandbox permissions, model routing tables (`-ListRoutes`), or
  quota-check logic.
- Adding unit tests or modifying non-bridge workflow scripts.

## Risk tier and invariants

Tier 2 — scoped tool behavior and instruction-prose behavior change
(`.agents/references/risk-tiers.md`). No C++ determinism/CRC, wire,
serialization, save/replay, threading, trust-boundary, or build/bootstrap
surfaces are touched.

Invariants to preserve:

- Existing `-Wait` and launch invocation signatures remain compatible when
  `-DelaySeconds` is omitted (defaults to `0`).
- Verification of launcher changes follows `.agents/references/codex-bridge.md`
  `## Rules` stub `codex` verification without calling the live Codex CLI.

## Acceptance criteria

- `.agents/references/codex-bridge.md` `## Rules` classifies content-filter
  refusals as single-run non-retryable native `reviewer` fallback without
  disabling Codex for the rest of the session, specifies `-DelaySeconds` for
  retry waits, and states the `<shared>`-then-`<prompt>` join order inline.
- Under stub `codex` verification, `Invoke-Codex.ps1` accepts `-DelaySeconds`
  and honors the delay before launch, and rejects negative values cleanly.
- Under stub `codex` verification where the stub output lacks a trailing
  newline, paired `-Wait` calls emit a newline after the first run's final
  verdict line so the second run's JSON receipt begins on column 0 of a new
  line.
- `Invoke-StaticChecks.ps1` passes all triggered rows on the edited tree.

## Notes

- Consolidated from four audited workflow-incident keys (5 rows total)
  targeting `codex-bridge.md` and `Invoke-Codex.ps1`.
