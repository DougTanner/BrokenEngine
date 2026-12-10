<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T01:03:23.258Z","dependsOn":[],"tier":2} -->
# Stream Finalize Patch-ID Pipeline Without MemoryStream Buffering

## Context

`Invoke-FinalizeRawPatchIdPipeline` in
`.agents/scripts/FinalizeWorkflowCommon.psm1:519-574` computes a rebase-stable
`git patch-id --verbatim` over exact `git diff` bytes by first buffering the
entire diff stream into an in-memory `.NET` `System.IO.MemoryStream`
(`$diff.StandardOutput.BaseStream.CopyTo($patch)` at line 529) and only then
starting `git patch-id --verbatim` and copying `$patch` into its standard input
(lines 533-539).

On large binary landings — observed during a full Gaea 2 island re-export
modifying 503 binary files — the `git diff-tree --binary` output exceeds
`MemoryStream`'s 2 GB (`Int32.MaxValue`) capacity and throws:

`Exception calling "CopyTo" with "1" argument(s): "Stream was too long."`

`Show-FinalizeApprovalReview.ps1:226-230` calls `Get-FinalizeReviewIdentity`,
which reaches `Get-FinalizePatchId` -> `Get-FinalizeRawPatchId` ->
`Invoke-FinalizeRawPatchIdPipeline`. When `CopyTo` throws,
`Show-FinalizeApprovalReview.ps1` catches the exception and fails with
`status: error` and `code: input.invalid`, blocking landing approval review and
finalization. The same `MemoryStream` limit also affects
`Invoke-FinalizeVerifiedRebase`
(`.agents/scripts/FinalizeWorkflowCommon.psm1:826,838`).

This defect is pre-existing in `.agents/scripts/FinalizeWorkflowCommon.psm1` and
outside the active island re-export change.

## Design

- Recommend refactoring `Invoke-FinalizeRawPatchIdPipeline`
  (`.agents/scripts/FinalizeWorkflowCommon.psm1:519-574`) to eliminate the
  `[IO.MemoryStream]` buffer and stream raw bytes directly from
  `$diff.StandardOutput.BaseStream` into `$identify.StandardInput.BaseStream`:
  - Start both `git diff`/`diff-tree` and `git patch-id --verbatim` processes
    concurrently, with async readers attached to `$diff.StandardError`,
    `$identify.StandardOutput`, and `$identify.StandardError` before pumping
    bytes, so neither child process can deadlock on full stdout/stderr pipes.
  - Copy bytes directly from `$diff.StandardOutput.BaseStream` to
    `$identify.StandardInput.BaseStream` (for example with `CopyTo` or a
    fixed-size byte buffer loop), then flush and close `$identify.StandardInput`
    so `git patch-id` sees EOF and completes cleanly.
  - Handle early `git patch-id` termination (broken pipe on stdin write) and
    `git diff` failure exit codes deterministically: await both processes and
    their async readers, check `$SuccessExitCodes` for `$diff` and exit code `0`
    for `$identify`, and keep the `finally` cleanup killing and disposing both
    processes safely on any error path.
  - Preserve exact raw-byte transport with no text decoding, preserving the
    identical `git patch-id --verbatim` output and `(empty)` handling for all
    existing diffs.
- Audit all other `MemoryStream` and `CopyTo` sites in
  `.agents/scripts/FinalizeWorkflowCommon.psm1` — specifically
  `Get-FinalizeGitBlobBytes` (lines 597-621), which currently reads only
  modified `Documents/Plans/*.md` blobs via lines 709-711 — and confirm whether
  any other helper can receive large binary streams or needs a streaming guard.

## Critical files

- `.agents/scripts/FinalizeWorkflowCommon.psm1`

## In scope

- `Invoke-FinalizeRawPatchIdPipeline` in
  `.agents/scripts/FinalizeWorkflowCommon.psm1` (lines 519-574).
- Auditing `Get-FinalizeGitBlobBytes` (lines 597-621) and any other
  `MemoryStream` or `CopyTo` sites in
  `.agents/scripts/FinalizeWorkflowCommon.psm1` for large-binary assumptions.

## Out of scope

- Changes to `git patch-id --verbatim` semantics, `-U3` / `-U0` `merge=union`
  splitting, or `Get-FinalizeReviewIdentity` plan-header comparison format.
- Changes to `Show-FinalizeApprovalReview.ps1`, landing lock coordination, or
  unrelated scripts under `.agents/scripts/`.
- C++, shader, or game/engine runtime files.

## Acceptance criteria

- `Invoke-FinalizeRawPatchIdPipeline` no longer allocates or buffers the diff
  stream in a `MemoryStream`; bytes stream directly from `git diff`/`diff-tree`
  stdout to `git patch-id --verbatim` stdin with concurrent async readers on
  stdout/stderr.
- For an ordinary commit, `Get-FinalizePatchId` and `Get-FinalizeReviewIdentity`
  return the exact same patch-id string as before the change.
- Streaming a synthetic diff stream exceeding 2 GB (`Int32.MaxValue` bytes)
  through the pipeline (or an equivalent verification harness invoking
  `Invoke-FinalizeRawPatchIdPipeline` with a > 2 GB stream) completes without
  throwing `Stream was too long.` and produces a valid patch-id.
- Error paths (non-zero `git diff` exit outside `$SuccessExitCodes`, non-zero
  `git patch-id` exit, or early `git patch-id` termination) throw a clear error
  without deadlocking or leaking child processes.
- `Invoke-StaticChecks.ps1` passes on the changed files.

## Notes

- Risk tier: Tier 2 (scoped tool behavior change in
  `.agents/scripts/FinalizeWorkflowCommon.psm1`, with no change to
  determinism/CRC, wire/serialization formats, landing lock coordination, or
  C++/shader code).
- No C++ build, shader build, or live `/agent-harness` run is required.
