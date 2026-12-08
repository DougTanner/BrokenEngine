<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-08T22:37:47.735Z","dependsOn":[],"tier":2} -->
# Fix Agent-Harness Run Isolation, DEBUG_BREAK Criterion, and Pause Lag Contracts

## Context

Three verified gaps in `.agents/skills/agent-harness/references/` caused
avoidable harness reruns, false passes, and blocked verification runs:

1. **Shared `Temp/AppData` across sequential runs**
   (`.agents/skills/agent-harness/references/launch.md:64-66`):
   `launch.md` sets `$AppDataRoot = Join-Path $TempDir 'AppData'` as a static
   path even though it mints `$RunStamp` on the very next line (`:66`) to keep
   `processCheckStatePath` fresh per run. Recorded incident (2026-12-01,
   `agy/c3f12a11-fe2f-4a2c-981e-7391065a89d7`): sequential
   `Invoke-HarnessLaunch.ps1 -Role server -KeepAlive` runs reused `Temp/AppData`
   containing a prior run's invalid saved missile, causing the relaunched server
   to exit at tick 3 before AC-1 ran and requiring an extra runner dispatch.
2. **Unconditional advisory-only `DEBUG_BREAK` rule**
   (`.agents/skills/agent-harness/references/worker.md:703-704`):
   Step 42 states that a `DEBUG_BREAK at` log match "is a note for main and
   never changes a criterion result, `Status`, or a retry." Recorded incident
   (2026-12-05, `agy/8dbf6d4f-684d-478a-9344-4fab3e30b220`): a run with an
   explicit zero-break acceptance criterion reported 1/1 passed despite 9 client
   `BufferManager` `DEBUG_BREAK` matches, forcing both Round-4 reviewers to flag
   the unmet criterion.
3. **Undocumented launch-to-launch client pause lag**
   (`.agents/skills/agent-harness/references/command-reference.md:473-475`):
   `pause_at_tick` states that a connected client follows the pause at its own
   tick, "which trails the server's," without noting that the tick offset varies
   across launches. Recorded incident (2026-12-06,
   `claude/9ee39260-9b87-48ef-aae4-8b844637dbe4`): with server pause target 900,
   the client hit `kPaused` at tick 895 on one launch and 896 on another; an
   execution card asserting an exact client tick blocked a 1,220-second runner
   run and required planner rework.

## Design

The author recommends three targeted edits to the owning reference files:

1. **Per-run AppData directory (`launch.md:64-72`)**: move `$RunStamp` above
   `$AppDataRoot` and define
   `$AppDataRoot = Join-Path $TempDir "AppData-$RunStamp"` so every fresh run
   starts with an isolated AppData root (while a within-run relaunch that wants
   to test save persistence still reuses that run's recorded `appDataRoot` from
   `$LaunchPaths`).
2. **Explicit zero-break criterion exemption (`worker.md:700-705`)**: keep the
   advisory-only default for ordinary criteria, and add an explicit exemption
   when an approved acceptance criterion requires zero `DEBUG_BREAK` / `ASSERT`
   hits (in which case a match fails that criterion and sets `Status`
   accordingly).
3. **Variable client pause lag (`command-reference.md:473-475`)**: state that
   the client's paused tick trails the server target by a small offset that can
   vary between launches (for example, by a tick or more depending on network
   and frame timing), so acceptance checks must not assert a fixed client tick
   from a server `pause_at_tick` target alone.

Rationale: each fix lives at the exact owning reference rule, removes a
documented source of harness flakiness or false passes, and adds no new scripts
or parameters.

## Critical files

- `.agents/skills/agent-harness/references/launch.md`
- `.agents/skills/agent-harness/references/worker.md`
- `.agents/skills/agent-harness/references/command-reference.md`

## In scope

- Updating the launch path setup snippet in
  `.agents/skills/agent-harness/references/launch.md:56-79` to stamp
  `$AppDataRoot` with `$RunStamp`.
- Updating step 42 in `.agents/skills/agent-harness/references/worker.md:695-705`
  to exempt explicit zero-break/zero-assert acceptance criteria from the
  advisory-only `DEBUG_BREAK` rule.
- Updating `pause_at_tick` in
  `.agents/skills/agent-harness/references/command-reference.md:463-475` to note
  that client pause lag varies between launches.

## Out of scope

- Changing `Invoke-HarnessLaunch.ps1` or any C++ harness or engine code.
- Changing `SKILL.md` or other skills' references unless a broken cross-reference
  requires updating.

## Risk tier and invariants

- **Tier 2** (instruction changes under `.agents/skills/agent-harness/` that
  change agent verification behavior).
- Preserves single-client lock semantics and within-run relaunch reuse of the
  recorded `appDataRoot`.
- Preserves progressive disclosure and 80-column Markdown wrapping.

## Acceptance criteria

- `launch.md` mints `$RunStamp` before `$AppDataRoot` and constructs
  `AppData-$RunStamp` under `$TempDir`.
- `worker.md` step 42 keeps `DEBUG_BREAK` matches advisory by default while
  failing an explicit zero-break/zero-assert criterion when a match occurs.
- `command-reference.md` `pause_at_tick` states that the client's trailing
  paused tick offset varies across launches.
- The static-checks runner, invoked per `.agents/references/change-workflow.md`
  (Run targeted pre-review checks), passes every triggered row (including
  `validate-skill` and `line-length`).

## Notes

- Check whether any other paragraph in `launch.md` hardcodes `Temp/AppData` and
  align it if found.
