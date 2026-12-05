<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-04T13:13:34.313Z","dependsOn":[]} -->
# Add `/external-show-me` Visual Explanation Skill

## Context

Explaining complex Broken Engine concepts — SOA `Collection<T>` layouts, Frame
phases (`PostRender` vs. `Interpolate`), `BT_CLIENT`/`BT_SERVER` boundaries,
Vulkan render-pass dependencies, cell-local coordinate transforms, and Tier-3
design or option comparisons — in plain text alone can be dense for a
non-expert user (`.agents/references/change-workflow.md` `### User Interaction`).

Upstream HumanLayer open-source `show-me` skill (MIT License, Copyright (c)
2026 HumanLayer) provides a zero-dependency visual-explanation skill.
`visual-pr` from the same repository is skipped because Broken Engine lands
directly onto primary via `/finalize-changes` rather than GitHub pull requests.

## Design

### 1. New skill package at `.agents/skills/external-show-me/`

Use the main-session consumption shape (`.agents/references/skill-skeleton.md`
`## Consumption shapes` and `.agents/references/type-main-session.md`): no
`references/worker.md`. Create three files:

1. **`.agents/skills/external-show-me/LICENSE`**
   - Standard MIT License text carrying `Copyright (c) 2026 HumanLayer`,
     following the repository template in
     `.agents/skills/external-grill-plan/LICENSE`.

2. **`.agents/skills/external-show-me/agents/openai.yaml`**
   - Conforms to
     `.agents/skills/external-skill-creator/references/frontmatter-schema.md`
     `## Codex companion file`:
     - `interface.display_name`: `"External Show Me"`
     - `interface.short_description`:
       `"Explain flows and comparisons with inline or HTML visuals"` (57 chars,
       within the 25–64 character contract)
     - `interface.default_prompt`:
       `"Use $external-show-me to explain this flow or comparison visually."`
     - `policy.allow_implicit_invocation`: `true`

3. **`.agents/skills/external-show-me/SKILL.md`**
   - Frontmatter conforming to `frontmatter-schema.md`:
     - `name: external-show-me`
     - `description` (`>-`, <= 1,024 chars): states explicit `/external-show-me`
       invocation plus guarded auto-triggering for explicit visual explanation
       requests ("show me", "diagram", "visualize", "how does X flow") and
       high-complexity 2D comparisons/trade-offs (Tier-3
       `/external-grill-plan`, `/external-design-interface`, multi-option
       `/plan-alternatives`); explicitly excludes routine Tier-1/2 turns,
       subagents, standing confirmation, and rendered engine visual sign-off.
     - `allowed-tools: [Read, Write, PowerShell]`
     - Omit `disable-model-invocation` so guarded auto-triggering works in
       Claude Code alongside `allow_implicit_invocation: true` in Codex.
   - Ordered body sections per `.agents/references/skill-skeleton.md`
     `## Section order`:
     - **`## Purpose`** (<= 240 chars): Explain complex Broken Engine
       architecture, flows, or option comparisons using the smallest clear
       visual — an inline terminal diagram or a self-contained browser HTML
       artifact — alongside plain-language prose. Include MIT attribution
       (`Adapted from an external MIT-licensed skill; see [LICENSE](LICENSE).`).
     - **`## When to use`**:
       - Explicit `/external-show-me` invocation or user visual requests ("show
         me", "diagram", "visualize", "how does X flow/work").
       - Inline visual (auto-allowed in main): explaining multi-step flows,
         ownership, or structurally different options without opening a
         browser.
       - HTML artifact (guarded auto-trigger in main only):
         high-complexity 2D, spatial, or side-by-side comparisons where
         terminal text is insufficient — Tier-3 `/external-grill-plan`
         trade-offs, `/external-design-interface` comparisons, or
         `/plan-alternatives` with 3+ structurally distinct mechanisms.
       - Exclusions: never inside subagents; never under standing confirmation
         (`/finalize-changes` `### Landing confirmation`); never for routine
         Tier-1/2 updates, single-file fixes, or status/landing reports unless
         explicitly requested; never for rendered engine visual sign-off
         (`.agents/references/visual-verification.md`).
     - **`## Steps`** (numbered imperatives, each <= 320 chars with a checkable
       done-condition):
       1. Verify main-session execution, absence of standing confirmation, and
          conceptual (not rendered-engine) scope.
       2. Select the smallest visual: an inline visual in terminal-native form
          (pseudocode, call tree, shallow file tree, structural `diff` sketch,
          compact ASCII/box flow diagram — preferred over raw Mermaid because
          CLI hosts render plain text) or an HTML artifact (self-contained
          HTML+SVG) when 2D/side-by-side layout materially clarifies the
          point.
       3. Author visuals in plain, non-expert language focused on outcomes,
          ownership, data/control flow, and trade-offs using Broken Engine
          domain framing (SOA `Collection<T>`, `PostRender`/`Interpolate`
          phases, `BT_CLIENT`/`BT_SERVER` boundaries, Vulkan passes, cell-local
          coordinates), omitting unrelated details.
       4. For an HTML artifact, write one self-contained HTML+SVG file
          (inline CSS and SVG, zero external CDN or runtime dependencies,
          focused layout) to gitignored `Temp/show-me-<slug>.html`,
          overwriting the same file on follow-ups for the same topic.
       5. For an HTML artifact, launch the file in the default browser via
          `pwsh -NoProfile -NonInteractive -Command "Start-Process 'Temp/show-me-<slug>.html'"`
          from the worktree root without changing directory (matching
          `.agents/references/visual-verification.md`).
       6. Deliver the chat response so it stands completely on its own per
          `.agents/references/change-workflow.md` `### User Interaction`,
          placing inline visuals next to the prose they support or citing the
          opened `Temp/show-me-<slug>.html` path as supplemental.
     - **`## Rules`**:
       - Supplemental only: HTML artifacts never replace required inline chat
         text for questions, options, pros/cons, or recommendations.
       - Max one HTML file per topic: overwrite `Temp/show-me-<slug>.html` on
         revisions instead of opening duplicate tabs.
       - Hard-blocked in subagents and under standing confirmation.
       - Offline and self-contained: no external CDN URLs, Node/npm, build
         step, or local server.
       - Boundary with `.agents/references/visual-verification.md`:
         `/external-show-me` covers conceptual diagrams only; engine rendering
         sign-off opens Visual Studio `.sln` files per `visual-verification.md`.
     - **`## References`**:
       - Link `../../references/change-workflow.md` and
         `../../references/visual-verification.md` as relative Markdown links.

### 2. Routing pointer in `.agents/references/change-workflow.md`

In `.agents/references/change-workflow.md` `### User Interaction` (after the
`Explain fully when asked` bullet at lines 94–95), add one 1–2 line bullet
routing complex explanations and structurally different option comparisons to
`/external-show-me` for inline visuals or (when 2D layout materially helps and
not under standing confirmation) a supplemental HTML artifact. Keep the visual
catalog and browser-launch mechanics exclusively in `SKILL.md` (progressive
disclosure), and keep part 1 of `change-workflow.md` within the part limit
`.agents/scripts/Write-SessionWorkflowContext.ps1` owns
(`$script:MaximumPartCharacters`).

## Critical files

- `.agents/skills/external-show-me/SKILL.md` (new)
- `.agents/skills/external-show-me/LICENSE` (new)
- `.agents/skills/external-show-me/agents/openai.yaml` (new)
- `.agents/references/change-workflow.md` (`### User Interaction`)

## In scope

- Create `.agents/skills/external-show-me/SKILL.md`,
  `.agents/skills/external-show-me/LICENSE`, and
  `.agents/skills/external-show-me/agents/openai.yaml` implementing the
  inline-visual and HTML-artifact explanation workflow, Broken Engine
  framing, Windows `Start-Process` launch into gitignored
  `Temp/show-me-<slug>.html`, and all guardrails above.
- Add a 1–2 line routing pointer bullet in
  `.agents/references/change-workflow.md` `### User Interaction`.

## Out of scope

- Adapting `visual-pr`, GitHub PR tooling, or `.humanlayer/` artifact syntax.
- Modifying `.agents/references/visual-verification.md`, `/finalize-changes`,
  `/external-grill-plan`, `/external-design-interface`, or `/plan-alternatives`.
- Adding scripts, Node/npm dependencies, or external CDN references.
- Changing any C++, GLSL, or build/scheduler scripts.

## Risk tier and invariants

- **Risk tier**: Tier 1 — documentation, skill package, and instruction prose
  (`.agents/references/risk-tiers.md`).
- **Invariants**:
  - Skill package passes `Validate-Skill.ps1` (`frontmatter-schema.md`,
    `SECTION001`, `BODY002`, `agents/openai.yaml`).
  - `change-workflow.md` keeps exactly 4 `session-context-part` markers and
    every part stays at or under `$script:MaximumPartCharacters`
    (`session-context` check).
  - Rendered chat messages remain self-contained per `change-workflow.md`
    `### User Interaction`; HTML artifacts are strictly supplemental and never
    launched in subagents or under standing confirmation.

## Acceptance criteria

1. `.agents/skills/external-show-me/SKILL.md`, `LICENSE`, and
   `agents/openai.yaml` exist and match the design above, with `SKILL.md`
   following `skill-skeleton.md` main-session order and prose wrapped at ~80
   columns.
2. `.agents/references/change-workflow.md` `### User Interaction` contains the
   1–2 line routing pointer to `/external-show-me` with no duplicated visual
   catalog.
3. `pwsh -NoProfile -NonInteractive -File .agents/skills/external-skill-creator/scripts/Validate-Skill.ps1 -Path .agents/skills/external-show-me`
   exits `0` with `VALID`.
4. `pwsh -NoProfile -NonInteractive -File .agents/scripts/Invoke-StaticChecks.ps1 -RepositoryRoot '<worktree root>' -Baseline <baseline SHA> -IncludeUntracked`
   exits `0` with `validate-skill`, `session-context`, `markdown-links`,
   `line-length`, `file-hygiene`, and `model-names` passing.
5. Change Workflow triggered `/external-skill-creator` validation and
   `/progressive-disclosure-review` pass with no unresolved findings.
