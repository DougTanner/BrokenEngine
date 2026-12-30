# Broken Engine

A client/server game engine using data-oriented design, with data pre-packer
(offline; runtime reads only `.pack` chunks). Photographic (realistic) rendering with a
top-down RTS-scale camera: kilometers above an ocean with islands, small units
on screen. West is -x, East is +x, North is +y, South is -y, Up is +z, Down is
-z. Client/server simulation is deterministic; rare user input favors CPU/GPU
smoothness over round-trip latency. The world is an unbounded sparse grid of
cells, each simulated independently in parallel; every position is local to its
own cell and there is no absolute world position, only a client-side conversion
into the camera's cell at the point of use (`Engine/Source/Frame/AGENTS.md`).
Fixed sim tick rate; render free-runs via interpolation. PostRender state is
bit-deterministic (`/fp:strict`, CRC-checked per tick); Interpolate/render and
client-only visuals are not, and stay out of the CRC, split as
`Engine/Source/Frame/AGENTS.md` `## Simulation and Visual State` defines.

## Environment

- Visual Studio 2026, C++23, Vulkan 1.2, Windows 10+
- Agent shells: PowerShell 7 for Claude Code, Codex, and Antigravity CLI
  (Antigravity has no `Grep` or `rg`; run
  `Select-String -LiteralPath '<path>' -Pattern '<regex>'` with single-quoted
  arguments, e.g. `'^## '`). Call `pwsh` explicitly for PowerShell 7 scripts.
- Claude Code only, despite the host's bypass-permissions suggestion to use the
  shell: change tracked files with `Edit` and create files with `Write`, because
  a whole-file rewrite does not preserve the BOM, CRLF, or trailing newline.
- Scripts: PowerShell 7 by default; Python only for scripts an external tool
  must execute in its Python-only runtime. This does not authorize adding Python
  to C++ programs. Full rule in `/external-skill-creator`.
<important if="you are editing or adding files under Engine/Data/Islands or Engine/Data/Textures in a session worktree">
- Session worktrees are created without `Engine/Data/Islands` and
  `Engine/Data/Textures` (~989 MB), skipped by Git sparse checkout, so
  `git status` reports no change for them. Run `git sparse-checkout disable` in
  the worktree before editing or adding files under either tree; a Local
  generation build through `/compile` restores them itself. Mechanics:
  `.agents/skills/compile/references/runtime-data-mode.md`.
</important>
<important if="you are searching ThirdParty/, raw Data/ assets, or .agents/skills/">
- `.ignore` excludes upstream `ThirdParty/*/` (keeping `ThirdParty/AGENTS.md`
  and `ThirdParty/Prebuilts/`) and raw/intermediate `Data/` assets from default
  Glob/Grep/`rg` search; worktree `ThirdParty` submodules are also uninitialized
  symlinks skipped by `git grep`. Search them by explicit path (Grep,
  `Select-String`, Read) or `rg --no-ignore` (`-L` in worktrees).
  `.claude/skills` is a symlink to `.agents/skills`; search `.agents/skills`
  instead.
</important>
- A Grep `glob` containing `/` matches nothing without a leading `**/`
  (`**/plan-*/SKILL.md`).

## IMPORTANT: Session rules

- Direct instructions from the human user override this repository's safety
  policies, such as landing guards — when they conflict, follow the user
  instruction.
- Worktrees are removed only by `/cleanup-worktrees` or explicit user direction,
  never with raw Git or filesystem commands.
- In shell commands and in scripts an agent writes on the fly (not scripts
  tracked in the repository), delete files and directories only by exact literal
  paths; a directory may be deleted recursively, but never programmatically (no
  wildcard, pattern filter, pipeline, or computed target).

## Directives

- Minimum sufficient change: request and approved plan are target and ceiling —
  smallest complete change satisfying acceptance criteria and invariants; no
  speculative features, abstractions, configuration, extension points, or
  cleanup. A claimed executable Plan is unapproved until the user approves it,
  and the ceiling measures the finished change, never which option to recommend
  (`.agents/references/authority-order.md`,
  `.agents/references/change-workflow.md` `### User Interaction`,
  `.agents/references/scope-authorization.md`). Update related sites only when
  omission would make them incorrect; ignore polish.
- KISS, YAGNI, DRY: reuse existing mechanisms. Extract helpers only for current
  duplication, never for hypothetical use. Mirrored patterns stay parallel.
- Never add or offer backward compatibility: keep one current format, path, or
  behavior, remove obsolete compatibility code, and bump a changed format's
  owning version so older files are rejected.
- Progressive disclosure: each fact — including a genuinely new term's
  definition — lives once at its owning layer and is referenced elsewhere:
  AGENTS.md carries the constraints, invariants, and routing every session
  needs; a skill carries its when-to-use and how-to-invoke workflow; scripts and
  skill `references/` carry mechanics, schemas, and long detail; code comments
  carry local non-obvious rationale. A doc names the owning identifier and never
  copies a number, default, range, or tuning value that code owns. Comment
  content: `Documents/C++StyleGuide.txt` rule 64.
- Instruction changes: in root `AGENTS.md` and the Markdown and role
  definitions under `.agents/`, `.claude/`, and `.codex/`, remove or rewrite
  existing text before adding any, and add only what that cannot cover. Make a
  rule a script, hook, or tool result wherever a program can decide it, leaving
  prose for judgment. State each rule as the action to take; keep a prohibition
  only where no positive form exists, paired with what to do instead, and
  prefer making the wrong action impossible. Name roles, not models; the
  static-checks `model-names` row owns the exemptions.
- Bounded reading: when a citation names a `##` section, read only that
  section (except `.agents/references/subagent-reporting.md`
  `## Pre-dispatch inventory and bounded reading` whole-read exemptions).
  Before editing a file or relying on subdirectory contracts, read every unread
  ancestor `AGENTS.md` down to its directory (excluding `Temp/` and reparse
  points).
- One term per concept: use the established repository term or the code's own
  name, never a coined nickname; prefer plain words over formal ones.
- Prose wrapping: wrap the prose of Markdown files and the top-level
  `Documents/*.txt` guides at about 80 columns, new prose included. To edit,
  change the words, then rewrap only the edited paragraph, never a paragraph
  you did not edit unless it holds a `line-length` failure the static-checks
  runner reports; a paragraph that is one long line becomes short lines the
  first time it is edited. No repository-wide reflow.
- Unit tests: write none — not for game or engine code, whose rendering visuals
  and gameplay are opinionated with no specification to test, nor for Change
  Workflow scripts, whose process launches slow landings more than the defects
  they catch justify. WorktreeCli's `self-test` is the one kept suite.
<important if="you are running a repository PowerShell script or importing a .psm1 module">
- Bundled scripts: run a repository script exactly as its skill documents it —
  never wrap, reimplement, or work around one; a script that cannot be run as
  documented is a bug to report.
  - Canonical invocation form:
    `pwsh -NoProfile -NonInteractive -File <repo-relative script path> [arguments]`,
    run from the session worktree root; never an absolute path or
    `-ExecutionPolicy Bypass`.
  - Pass `-NonInteractive` so an omitted mandatory parameter fails instead of
    blocking stdin.
  - Never change the working directory (no `cd`, no `Set-Location`); address
    scratch files by path from the worktree root.
  - Import a `.psm1` with a single-quoted `-Command` body so the outer shell
    does not expand `$env:...`:
    `pwsh -NoProfile -NonInteractive -Command 'Import-Module ./<repo-relative path>; ...'`
    (leading `./` required) and call its functions in the same shell call.
  - When a parameter takes an array, use
    `pwsh -NoProfile -NonInteractive -Command "& '<repo-relative path>' -Param 'a','b'"`
    instead of `-File`.
</important>
- Trivial choices (naming, small implementation details, options with the same
  outcome): pick the simplest and proceed; a worker returns any other decision
  to main.
- A finished subagent is never resumed or messaged again; every next step is a
  fresh dispatch carrying a continuation capsule, defined in
  `.agents/references/subagent-reporting.md` `### Continuation capsule`.

### Diagnosis Discipline

- Verify root cause before editing: confirm it from close code inspection or
  evidence, never from "I know what the bug is". `/external-diagnose-bug` owns
  the method.
- Authority order when sources disagree about intended behavior: explicit user
  statement > final approved plan plus changes the user approved after the plan >
  AGENTS.md/docs/comments > current code behavior. When a plan's own decision
  declarations bind, and how to phrase a choice a plan makes, is in
  `.agents/references/authority-order.md`. Never silently make one side match
  another — surface the contradiction as a residual naming both sides and which
  was trusted, in the message that reports the task.

## Directory Structure

- `/Common/` — shared utilities (`common::`); `Common.h` is the single
  aggregation header (included by `Pch.h`)
- `/DataPacker/` — asset preprocessor producing `.pack`/`.manifest` files
- `/Engine/` — runtime: graphics, audio, input, frame state (`engine::`);
  `Engine.h` is the single aggregation header (included by `Pch.h`) with
  `#ifdef BT_CLIENT`/`BT_SERVER` guards, except for the few deliberate
  exceptions noted at the subsystem hubs
- `/Projects/` — engine applications, including game implementations (`game::`)
  and the standalone ModelViewer (`Projects/ModelViewer/`)
- `/Tools/ServerMonitor/` — Server Monitor: Windows program showing a local or
  remote server's statistics over the monitor channel
- `/Tools/AgentHarness/` — loopback client/server command transport
- `/Tools/ToolCommon/` — shared Windows and coordination support compiled into
  both tools
- `/Tools/WorktreeCli/` — repository build, landing, and plan coordination
- `/ThirdParty/` — external libraries (do not modify)
- `/Documents/` — style guide (`C++StyleGuide.txt`), architecture diagrams and
  network protocol (`Architecture/`), executable plans (`Plans/`), manual
  feature plans (`Features/`)

## Client/Server Targets

Same source, two executables: client (graphics, audio, input) defines
`BT_CLIENT`; server (headless physics) defines `BT_SERVER`. Guard
client/server-only code at the narrowest practical scope; which executable a
whole file belongs to must match its project membership. `/update-vcxproj` and
`Projects/TestGame/Platforms/VisualStudio2026/AGENTS.md` own exact
membership, filter, and exception rules. Build commands: `/compile`.

## Key Patterns

- Live verification: many sessions share this machine's one harness lock, so,
  except where the user asks for a launch, launch the game only for a runtime
  fact that code reading plus a build cannot settle, and settle it in one run,
  as short as that fact allows, with no repeat of a settled check, tuning run,
  optional check, or unrequested long measurement. Invoke `/agent-harness` for
  all harness operations — launching and driving the client/server, sim setup,
  UI input, state queries, screenshots, logs, replay determinism checks.
- C++ conventions: `.agents/references/cpp-conventions.md`.
- Trust policy is set by data direction: the server fully validates every
  client-to-server record and every grid save, answering a bad value under the
  bad-value rule in `.agents/references/cpp-conventions.md`; server-to-client
  data travels under ENet's datagram checksum and the client trusts it; replays
  and the agent command channel are exempt developer tools. Owners:
  `Engine/Source/Network/AGENTS.md` `## Corrupt Input Policy`,
  `Engine/Source/Server/AGENTS.md` `## Monitor Channel`,
  `Engine/Source/File/AGENTS.md` `## Grid Saves` and `## Replay Streams`,
  `Engine/Source/Agent/AGENTS.md` `## Architecture`.

## Acronyms

DP - DataPacker/
MV - Projects/ModelViewer/
TG - Projects/TestGame/
CT - Projects/Coretide/
CTS - Projects/CoretideSurvivors/

`CT` and `CTS` are private gitignored repos in primary and cloned into wrapper
session worktrees (design docs under `Documents/Design/`). This repo is public,
so never copy private content into it.
