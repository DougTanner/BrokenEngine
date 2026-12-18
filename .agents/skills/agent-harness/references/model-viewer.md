# ModelViewer Capture

Read only for ModelViewer scenarios. Owns one-call use of
`../scripts/Invoke-ModelViewerCapture.ps1`, which starts the ModelViewer Debug
executable hidden in agent mode on its `$AgentPort` loopback port, polls
`status` until initial streaming finishes, optionally enters autonomous flight,
captures one or more PNGs over loopback JSON, and closes via `quit` with
exact-PID fallback; the script owns that sequence, port, result codes, and
timeouts.

## Capture

ModelViewer has no help or dry-run mode and ignores unknown arguments; run it
only through `Invoke-ModelViewerCapture.ps1` (window behavior:
[ModelViewer application contracts](../../../../Projects/ModelViewer/AGENTS.md#application-contracts)).

No harness claim, launch script, process check, or release applies: it binds
`$AgentPort` (clear of game harness ports) without a harness lock, and shares
the Sandbox client's native mutex under
[Engine single-instance policy](../../../../Engine/Source/AGENTS.md#crash-reporting),
so run ModelViewer and game client criteria sequentially, never concurrently.

Run from the worktree root with a fresh UTC-stamped `Temp` app-data path:

```powershell
pwsh -NoProfile -NonInteractive -File .agents/skills/agent-harness/scripts/Invoke-ModelViewerCapture.ps1 -RepositoryRoot '<absolute adopted worktree>' -AppDataDirectory '<absolute adopted worktree>\Temp\ModelViewerCapture-<UTC stamp>'
```

For array parameters (`-Views`, `-AnimationTimes`, `-AnimationFractions`), use
foreground `-Command`:

```powershell
pwsh -NoProfile -NonInteractive -Command "& '.agents/skills/agent-harness/scripts/Invoke-ModelViewerCapture.ps1' -RepositoryRoot '<worktree>' -AppDataDirectory '<appData>' -Views 'top-down','side'"
```

- `-DataDirectory '<path>'`: forward `--data-directory` without reading or
  writing `ModelViewerDataDirectory.txt`; missing path fails fast
  (`capture.failed`).
- `-ModelPath '<exact packed scene path>'`: select scene before rendering; case
  and separators are significant, not a source path
  ([ModelViewer application contracts](../../../../Projects/ModelViewer/AGENTS.md#application-contracts)).
- `-Views <list>`: orbit presets (`top-down`, `three-quarter`, `side`, `front`),
  defaulting per `$captureViews`; rejected with `-Flight`.
- `-OutputDirectory '<absolute path>'`: write PNGs here (created if needed)
  instead of `<AppDataDirectory>\Screenshots`.
- `-Animation '<name or 0-based index>'` with optional mutually exclusive
  `-AnimationTimes <seconds...>` or `-AnimationFractions <fractions...>` (range:
  `$AnimationFractions`, omitted-sample default: `$animationSamples`): pose
  skinned clips paused (exact name resolves before index).
- `-Flight`: send `flight` (`enabled: true`), wait `$FlightSeconds` (extending
  timeout), and capture with `view: null`.
- Pass no log or configuration argument: always runs the Debug executable and
  writes `ModelViewer.log` in `-AppDataDirectory`.
- Run synchronously in the foreground in-turn with the host's maximum timeout
  (such as 600000 ms). Never use `Start-Job`, a trailing `&`, or a host
  background parameter (`run_in_background`), and never end a delegated turn
  while running.
- On host timeout, re-invoke in the foreground with a new stamped app-data path
  (reusing the old one fails as `internal.error`). If backgrounded by the host,
  wait in-turn without stopping it (stopping leaks the viewer); polled
  still-running calls (such as Codex `exec_command`) stay in-turn.

Prints one compact `broken-engine-model-viewer-capture/v3` JSON object:
`status`, `code`, `message`, `pid`, `exitCode`, `dataDirectory`, `modelPath`,
`captures` (`{path, width, height, sha256, view, camera, animation,
animationIndex, animationTime, animationDuration}`, `camera`: `{right, up,
toEye}`), `windowVisible`, `logFile`, and `crashReports` (this run's crash
reports in the fresh app-data directory).

- Classify by `code`, never `status`. `ok` means every capture finished and the
  viewer closed via `quit`.
- Classify other codes under [`../SKILL.md`](../SKILL.md) `## Handoff`:
  `capture.executable-missing` and `internal.error` are setup limitations
  (`BLOCKED`); `capture.mutex-held` leaves each ModelViewer criterion `BLOCKED`
  with one `Residuals` row citing `message` and no `HARNESS-F` finding;
  `capture.failed`, `capture.timeout`, `process.unexpected-exit`, and
  `close.forced` are observed failures, except an explicitly expected
  `capture.failed` rejection passes when `windowVisible` is `false`,
  `crashReports` is empty, and (when `pid` is non-null) `exitCode` is `0`.
- Non-null `pid` with nonzero `exitCode` or any `crashReports` entry is an
  observed failure regardless of `code`, including `ok` and `internal.error`.
- Report each observed failure as a `HARNESS-F` finding citing `exitCode` and
  `crashReports`.
- `windowVisible` must be `false`; `true` is an observed failure (never show the
  viewer to the human sharing the PC).
- When `logFile` is non-null, search it for `DEBUG_BREAK at` under
  [`worker.md`](worker.md) step 42.
- Settle pixel assertions via a script under `Temp` per [`worker.md`](worker.md)
  `## Rules`, never loading the PNG into context. Water animation follows
  wall-clock time since launch (unpinned by `Invoke-ModelViewerCapture.ps1`), so
  before/after comparisons follow that section's before/after pixel baseline
  rule.
