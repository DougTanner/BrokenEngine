<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-04T13:13:43.635Z","dependsOn":["Documents/Plans/ChangeWorkflow/CleanUpWorkflowCitationsAndDenseProse.md"],"tier":1} -->
# Add Conditional `<important if="...">` Blocks in Instruction Prose

## Context

Root `AGENTS.md`, `.agents/references/change-workflow.md`, and multi-mode
skills currently present rarely triggered, task-specific rules (such as sparse
checkout restoration, bundled PowerShell invocation syntax, race evaluation,
landing-summary footers, and standing-confirmation exceptions) as flat bullets
or paragraphs alongside universal context.

Wrapping narrow, concrete, task-specific rules in `<important if="condition">`
XML blocks — while keeping 90%+ universal context bare — increases adherence on
conditional rules without adding new prose rules or extra tool calls.

## Design

Wrap only the specific narrow-condition regions listed below in balanced
`<important if="...">` / `</important>` XML tags. Rewrite or tighten existing
wording in place where helpful per `AGENTS.md` `Instruction changes` so net
token growth stays minimal; add no new workflow or coding rules.

### Wrapping constraints

- Keep universal context bare (at least 90% of root `AGENTS.md` stays
  unwrapped).
- Use narrow, concrete trigger conditions in `if="..."`; never wrap broad
  triggers such as "when editing code" or "when running a workflow".
- Never enclose a Markdown heading (`## `, `### `, `#### `) or a
  `<!-- session-context-part: ... -->` marker inside an `<important>` block so
  heading lookups, `Validate-Skill.ps1` `SECTION001`, and
  `Write-SessionWorkflowContext.ps1` remain unaffected.
- Keep every opening and closing tag balanced, single-line, and wrapped per
  `AGENTS.md` `Prose wrapping` (~80 columns, strictly under `line-length`'s
  500-character limit).
- In `.agents/references/change-workflow.md`, verify that all four parts stay
  at or under the part limit `.agents/scripts/Write-SessionWorkflowContext.ps1`
  owns (`$script:MaximumPartCharacters`); if adding tags pushes any part close
  to or over the limit, tighten surrounding phrasing in the wrapped region
  without dropping any rule.

### Exact target regions

1. **`AGENTS.md`**:
   - `## Environment` — sparse-checkout bullet (`Engine/Data/Islands` and
     `Engine/Data/Textures`, lines 32–37): wrap with
     `<important if="you are editing or adding files under Engine/Data/Islands or Engine/Data/Textures in a session worktree">`.
   - `## Environment` — `.ignore` / submodule / `.agents/skills` search bullet
     (lines 38–45): wrap with
     `<important if="you are searching ThirdParty/, raw Data/ assets, or .agents/skills/">`.
   - `## Directives` — `Bundled scripts:` bullet (lines 109–125): wrap with
     `<important if="you are running a repository PowerShell script or importing a .psm1 module">`.
   - Leave all other sections and bullets bare.

2. **`.agents/references/change-workflow.md`**:
   - `### User Interaction` — `Footer:` bullet (lines 115–133): wrap with
     `<important if="you are presenting a /finalize-changes landing summary or post-landing message">`.
   - `### Resolving Ambiguity` — `Races:` and unreachable-race bullets (lines
     146–156): wrap with
     `<important if="you are evaluating a race condition or a hand-edited file edge case">`.
   - `#### Step 6 — Review and resolve correctness` — live
     `runner /agent-harness` hold paragraph (lines 408–417): wrap with
     `<important if="a post-edit runner /agent-harness dispatch is live">`.
   - Leave all other sections, step lists, and markers bare.

3. **`.agents/skills/compile/SKILL.md`**:
   - `## Inputs` — agent-harness scenario bullet (lines 62–71): wrap with
     `<important if="the approved plan or acceptance table includes an /agent-harness scenario">`.
   - `## Inputs` — Gaea (`-AllowGaeaExport`), PREfast, and clang-tidy
     authorization bullets (lines 72–82): wrap with
     `<important if="a build uses -AllowGaeaExport, PREfast, or -ClangTidy">`.
   - `## Handoff` — inline run-as-evidence paragraph (lines 126–133): wrap with
     `<important if="a non-builder dispatch runs /compile inline under the ## Purpose exception">`.

4. **`.agents/skills/finalize-changes/SKILL.md`**:
   - `### Landing confirmation` — standing-confirmation paragraph (lines
     198–212): wrap with
     `<important if="landing runs under standing confirmation or standalone Plan rejection">`.
   - `### Post-confirmation stops` — post-confirmation stop-conditions paragraph
     (lines 248–264): wrap with
     `<important if="a failure, conflict, or non-PASS row occurs after landing confirmation">`.
   - `### Post-landing AgentTools promotion` — body paragraph (lines 268–277,
     leaving the `###` heading outside): wrap with
     `<important if="the landed diff triggers references/agenttools.md">`.

## Critical files

- `AGENTS.md`
- `.agents/references/change-workflow.md`
- `.agents/skills/compile/SKILL.md`
- `.agents/skills/finalize-changes/SKILL.md`

## In scope

- Wrap the exact 12 narrow-condition regions enumerated in `## Design` across
  `AGENTS.md`, `.agents/references/change-workflow.md`,
  `.agents/skills/compile/SKILL.md`, and
  `.agents/skills/finalize-changes/SKILL.md` in balanced
  `<important if="...">...</important>` blocks.
- Tighten prose inside those wrapped regions only where needed to preserve
  80-column wrapping and keep `change-workflow.md` parts within the
  `session-context` limit (`$script:MaximumPartCharacters`).

## Out of scope

- Sweeping other `.agents/skills/` packages, `.agents/references/` files, or
  subdirectory `AGENTS.md` files.
- Adding new workflow rules, changing rule semantics, or altering script logic
  in `Invoke-StaticChecks.ps1`, `Validate-Skill.ps1`, or
  `Write-SessionWorkflowContext.ps1`.
- Wrapping broad triggers or enclosing Markdown headings or
  `session-context-part` markers.

## Risk tier and invariants

- **Risk tier**: Tier 1 — documentation and instruction prose
  (`.agents/references/risk-tiers.md`).
- **Invariants**:
  - Every existing rule's meaning is preserved unchanged.
  - All `<important if="...">` / `</important>` tags are balanced and enclose
    no Markdown headings or `session-context-part` markers.
  - `change-workflow.md` keeps 4 `session-context-part` markers and each part
    stays at or under `$script:MaximumPartCharacters`.
  - `compile/SKILL.md` and `finalize-changes/SKILL.md` stay valid under
    `Validate-Skill.ps1` (`SECTION001`, `BODY002`, `HANDOFF001`, `VOCAB001`).

## Acceptance criteria

1. All 12 named regions across `AGENTS.md`,
   `.agents/references/change-workflow.md`, `.agents/skills/compile/SKILL.md`,
   and `.agents/skills/finalize-changes/SKILL.md` are wrapped in balanced
   `<important if="...">...</important>` blocks with narrow conditions, while
   universal context remains bare and no heading or `session-context-part`
   marker is enclosed.
2. `pwsh -NoProfile -NonInteractive -File .agents/scripts/Invoke-StaticChecks.ps1 -RepositoryRoot '<worktree root>' -Baseline <baseline SHA> -IncludeUntracked`
   exits `0` with `validate-skill`, `session-context`, `markdown-links`,
   `line-length`, `file-hygiene`, and `model-names` passing, and
   `instruction-size` confirming minimal net token delta.
3. Change Workflow triggered `/progressive-disclosure-review` and
   `/external-skill-creator` validation pass with no unresolved findings.
