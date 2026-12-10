<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T17:17:45.763Z","dependsOn":[],"tier":2} -->
# Require Literal Visible `.sln` Paths in Visual Verification

## Context

In `.agents/references/visual-verification.md:21-31` (`## Verification loop`
step 4), the workflow instructs agents to "write the absolute paths of the
active project's client and server Visual Studio solution files in the session
worktree" when pausing for human visual sign-off. That wording does not require
the absolute path to appear as literal visible text and does not explicitly
override host or system-prompt file-link formatting rules.

Across two agent sessions (including a visual-verification pause in the
originating session), agents followed host Markdown link-formatting
instructions (for example, Antigravity's rule to format file references as
`[basename](file:///...)` links) and rendered only the filename such as
`BrokenEngineSandbox.sln`, hiding the absolute worktree path inside the
`file://` target. That prevents the user from seeing or copying the full `.sln`
paths in a terminal. The user requested a follow-up Plan to fix step 4 and
explicitly override prior/host instructions for `.sln` formatting.

## Design

Rewrite `.agents/references/visual-verification.md` `## Verification loop`
step 4 (lines 21-31) to make literal visible output unambiguous while following
root `AGENTS.md` `Instruction changes` (rewriting existing text before adding
new prose, stating the positive action to take, and keeping the prohibition
paired with what to do instead):

- Recommended change: state that each `.sln` absolute path must be written as
  literal visible text (for example, inside a fenced code block or inline
  code), never hidden inside a Markdown link or replaced by its basename, and
  explicitly state that this rule overrides any host or system-prompt
  instruction to format file references as clickable Markdown links.
- Rationale: an explicit override is needed because host system prompts carry
  strong generic rules for clickable basename links, and literal code-formatted
  paths are directly visible and copyable in every terminal and UI.

No runtime C++, GLSL, determinism/CRC, serialization/`.pack`/`kiVersion`,
replay, wire, affinity, threading, allocation, build, or `/agent-harness`
surface is affected.

## Critical files

- `.agents/references/visual-verification.md` (`## Verification loop` step 4,
  lines 21-31)

## In scope

- `.agents/references/visual-verification.md` `## Verification loop` step 4:
  update the `.sln` path presentation rule to require literal visible absolute
  path text and explicitly override host/system Markdown link-formatting rules
  for `.sln` paths.

## Out of scope

- Other steps or sections of `.agents/references/visual-verification.md`.
- Other instruction files, skills, scripts, or host prompt configurations
  outside `.agents/references/visual-verification.md`.
- Any C++, GLSL, asset, or build changes.

## Acceptance criteria

1. `.agents/references/visual-verification.md` `## Verification loop` step 4
   requires writing the active project's `.sln` absolute paths as literal
   visible text (such as a fenced code block or inline code) rather than hiding
   the path inside a basename Markdown link.
2. Step 4 explicitly states that this `.sln` formatting rule overrides
   host/system instructions for clickable or basename Markdown file links.
3. `Invoke-StaticChecks.ps1` passes with zero errors (including Markdown line
   length), and `/progressive-disclosure-review` / `/coherence-review` pass
   without unresolved findings.

## Notes

- Risk tier: Tier 2 (edit to an instruction file under `.agents/` covered by
  root `AGENTS.md` `Instruction changes` that changes agent behavior).
- Dependencies: none.
