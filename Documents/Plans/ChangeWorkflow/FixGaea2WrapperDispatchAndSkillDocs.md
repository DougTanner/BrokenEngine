<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-02T01:05:12.250Z","dependsOn":[]} -->
# Fix Gaea2 wrapper ConstrainedLanguage dispatch and skill docs

## Context

Review of the `gaea2-*` skill wrappers, skill instructions, shared wrapper
contract, and sibling Gaea2 follow-up Plans surfaced one script defect and
several instruction, progressive-disclosure, and locator gaps:

1. **ConstrainedLanguage argument drop in PowerShell wrappers**:
   `.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Save.ps1:86` and
   `.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Load.ps1:81` pass child
   arguments through indexed `GAEA2_PY_ARG_<i>` environment variables and read
   them in the child `pwsh -Command` string via
   `[Environment]::GetEnvironmentVariable('GAEA2_PY_ARG_' + $i)` (and
   `[string[]]::new($c)`). Under PowerShell `ConstrainedLanguage` mode, the
   child rejects `[Environment]::GetEnvironmentVariable` as a restricted method
   invocation and passes empty arguments. On a missing `.md` path,
   `Invoke-Gaea2Save.ps1` exits `2` with `input.invalid` instead of
   `markdown.missing`.
2. **`gaea2-diagnose/SKILL.md` workflow and duplication gaps**:
   - `## Purpose` (`:19-23`), `## When to use` (`:25-35`), and Step 7
     (`:136-138`) contain unintended wording rewrites that should be reconciled
     with the skill's intended boundaries.
   - Step 4 (`:104`) routes plain-text Swarm logs directly to the headless
     Swarm table without confirming the log matches the reported build, even
     though `decode_gaea_err.py:48-65` (`find_latest_log`) picks the newest
     Swarm log by modification time and Step 3 (`:84-91`) checks relevance only
     for decoded exceptions.
   - Step 6 (`:128`) directs editing `Temp/<basename>.md` whenever a verified
     fix is editable in Markdown (which includes Mermaid topology changes such
     as wiring a missing required input), contradicting `## When to use`
     (`:31-33`), which routes structural graph changes to `gaea2-modify`.
   - `### Common error patterns` (`:161`) requires `--enum NodeType.Property`
     even on non-node JSON paths supported by Step 4 (`:101-102`), whereas
     `inspect_samples.py:87-101` (`cmd_enum`) inspects only top-level
     properties of matching nodes.
   - Progressive-disclosure duplication: `:162` repeats Step 4's (`:101-102`)
     non-node sample comparison; `:76-77` restates that `--blob` emits no
     `# Log:` marker even though `decode_gaea_err.py:116-125` owns marker
     emission and `:89-90` handles log-mode marker lookup.
3. **`gaea2-load/SKILL.md` quoting, syntax, routing, and duplication gaps**:
   - Step 2 (`:41-46`) uses a single-quoted `-InputPath '<input.terrain>'`
     template without documenting how to escape straight or Unicode smart
     apostrophes (such as `Ridge's Edge.terrain`), which fails PowerShell
     parsing before the wrapper runs.
   - Step 6 (`:69-72`) gives slash-command syntax (`/gaea2-modify`,
     `/gaea2-save`, `/gaea2-diagnose`) instead of client-portable explicit
     skill syntax (Codex uses `$` or the skill picker).
   - `## Rules` (`:82-86`) sends all structural changes back to editing the
     source `.terrain` and reloading, even though `gaea2-modify` supports
     topology edits (adding, removing, moving, and rewiring nodes).
   - Progressive-disclosure duplication: Step 2 (`:33-39`) repeats the
     pre-load overwrite check and either-file condition across two sentences.
4. **`gaea2-modify/SKILL.md` validation, rewire, and handoff gaps**:
   - Step 4 (`:65-74`) unconditionally directs resolving `duplicate-node-id` on
     any edited node only when the baseline is not truncated. With a truncated
     baseline, editing the first duplicate heading can appear complete even
     though `validate_markdown.py:135-136` keeps the first heading while
     `save_terrain.py:142` overwrites with the last heading; conversely,
     unconditionally editing another node to clear a pre-existing duplicate
     exceeds the rule to ask the user before editing unrelated nodes.
   - `#### Rewire` (`:145-150`) verifies only the destination port against
     `.passthrough.json`. Because `validate_markdown.py:320-331` (`CHECKS`) has
     no source-port check and `save_terrain.py:370-377` writes the supplied
     `FromPort` with `IsValid: True` whenever `to_port` matches, a nonexistent
     source port passes validation silently.
   - `#### Rewire` (`:148-150`) invokes `### New node port-catalogue message`
     (`:163-168`), which states `"I added <Type> as node n<NEW_ID>..."`,
     falsely claiming this session added the node when rewiring to an existing
     node that lacks a sidecar entry.
5. **`gaea2-save/SKILL.md` overwrite, sidecar, waiver, diff, and doc gaps**:
   - Step 1 (`:29-31`) prompts to confirm overwrite for every existing default
     sibling `.terrain`, blocking disposable sibling exports instead of
     scoping overwrite confirmation and pre-overwrite capture to
     `original_file`.
   - Step 1 (`:29-31`) requires reading `original_file` from
     `.passthrough.json` when overwriting without `--output`, but if the
     sidecar is missing, the workflow cannot reach Step 3's (`:63`)
     `passthrough.missing` recovery branch.
   - Step 2 (`:44-48`) says `"both files"` without naming the Markdown file
     and `.passthrough.json` sidecar, which can be misread as input and output
     and allow a `-AllowValidationEntries` waiver to survive a sidecar edit.
   - Step 6 (`:77-85`) ends with `"Done when taken, reported unavailable, or
     not needed"`, dropping the requirement that remaining differences match
     the user's edits before completing.
   - Progressive-disclosure issues: Step 1 (`:30`) duplicates default
     `$outputPath` derivation owned by `Invoke-Gaea2Save.ps1:170-177`; Step 5
     (`:73-75`) points `truncated: true` at `### Failure modes` instead of
     `wrapper-contract.md` `## Save wrapper contract` (`:64-65`, referencing
     `$script:MaximumWarnings` / `$script:MaximumOutputCharacters` in
     `Invoke-Gaea2Save.ps1:145-147`).
6. **`gaea2-shared/references/wrapper-contract.md` duplication**:
   - `## Save wrapper contract` (`:73-75`) repeats entry inspection,
     blocked-code handling, and truncation reporting already owned by
     `## Markdown validator gating` (`:112-122`).
   - `## No inline reconstruction` (`:86-87`) restates the bare-name `Temp/`
     and `.md` defaults owned by `$resolved` in `Invoke-Gaea2Save.ps1:159-168`.
7. **Sibling follow-up Plan accuracy and stale locators**:
   - `Documents/Plans/ChangeWorkflow/FixGaea2ModifyScalarQuotingGuidance.md`
     (`:23-26`, `:51-71`, `:108-117`) proposes exact-value scalar verification
     without accounting for `load_terrain.py:66-77` (`fmt_scalar`) and
     `save_terrain.py:30-32` (`parse_scalar`), where quoted `"nan"`, `"inf"`,
     and `"-inf"` decode to `float` rather than `str`.
   - Line-number locators shifted in three sibling follow-up Plans:
     `PreserveFullGaea2ValidatorEnvelope.md` (cites `Invoke-Gaea2Save.ps1`
     `:79-108`, `:151`, `:180-197`; current lines are `:108-137`, `:180`,
     `:213-226`), `AlignGaea2SidecarPathDerivation.md` (cites
     `Invoke-Gaea2Save.ps1:152` and `Invoke-Gaea2Load.ps1:134-143`; current
     lines are `:180` and `:163-169`), and
     `FixGaea2ModifyScalarQuotingGuidance.md` (cites `gaea2-modify/SKILL.md`
     Step 5 at `:70-73` and edit subsections at `:82-90`, `:97-99`, `:147-150`,
     `:152-154`; current lines are `:77-85`, `:89-97`, `:104-106`, `:152-155`,
     `:157-159`).

## Design

Recommendation: fix the ConstrainedLanguage wrapper dispatch first, then apply
targeted prose updates across the four `gaea2-*` skills, `wrapper-contract.md`,
and any still-open sibling Gaea2 follow-up Plans:

1. **Wrapper dispatch (`Invoke-Gaea2Save.ps1:86`, `Invoke-Gaea2Load.ps1:81`)**:
   replace `[string[]]::new($c)` and `[Environment]::GetEnvironmentVariable(...)`
   in `$dispatch` with ConstrainedLanguage-safe PowerShell provider lookups
   (such as `$a = @(); for ($i = 0; $i -lt $c; $i++) { $a += (Get-Item
   -LiteralPath "Env:GAEA2_PY_ARG_$i").Value }`), preserving exact argument
   values without creating command-line quoting issues.
2. **`gaea2-diagnose/SKILL.md`**:
   - Reconcile `## Purpose`, `## When to use`, and Step 7 with the intended
     diagnostic scope.
   - Require confirming that a plain-text Swarm log and its error correspond to
     the reported build before applying a headless Swarm row.
   - Limit Step 6's direct Markdown edits to property fixes and route Mermaid
     topology changes to `gaea2-modify`.
   - Scope the enum row's `--enum NodeType.Property` query to top-level node
     properties and direct non-node paths to inspect the corresponding object
     in a known-good `.terrain`.
   - Remove the two duplications: keep evidence extraction in Step 4 and the
     comparison action in the `missing required member` row (`:162`); keep the
     standalone `--blob` stop action (`:74-77`) and log-mode `# Log:` lookup
     (`:89-90`) without restating `decode_gaea_err.py`'s marker ownership.
3. **`gaea2-load/SKILL.md`**:
   - Document apostrophe escaping (straight and Unicode smart quotes) or `$env:`
     argument passing for `-InputPath` in Step 2, matching the overwrite check.
   - Replace slash commands in Step 6 with client-portable explicit skill
     invocation wording.
   - Narrow `## Rules` (`:82-86`) so only changes requiring edits to
     `.passthrough.json` data (such as ports, modifiers, or `$type`) route back
     to source `.terrain` editing and reload.
   - Consolidate Step 2's (`:33-39`) pre-load either-file check into a single
     statement referencing `load_terrain.py`'s `md_path`/`pt_path` derivation
     and pair preservation.
4. **`gaea2-modify/SKILL.md`**:
   - In Step 4 (`:65-74`), require a unique definition for every edited node
     regardless of whether the baseline was truncated, and ask the user which
     definition to retain when resolving a pre-existing `duplicate-node-id`
     would require editing another node.
   - In `#### Rewire` (`:145-150`), verify both endpoints against
     `.passthrough.json` port catalogues: a matching output port (`Type`
     containing `Out`) on the source node as well as an input port on the
     target node.
   - Update `#### Rewire` (`:148-150`) and `### New node port-catalogue message`
     (`:163-168`) so a missing port catalogue on a rewired node reports the
     affected node without claiming this session added it.
5. **`gaea2-save/SKILL.md`**:
   - In Step 1 (`:29-31`), route a missing `.passthrough.json` to
     `### Failure modes` recovery before attempting to resolve `original_file`;
     reference `Invoke-Gaea2Save.ps1`'s default `$outputPath` derivation
     without restating it, and scope overwrite confirmation and pre-overwrite
     capture to `original_file` rather than blocking disposable sibling
     exports.
   - In Step 2 (`:44-48`), explicitly name the Markdown file and its
     `.passthrough.json` sidecar as the pair whose content identities must
     match the unwaived run before passing `-AllowValidationEntries`.
   - In Step 5 (`:73-75`), point `truncated: true` to `wrapper-contract.md`
     `## Save wrapper contract` for cap mechanics while keeping user reporting
     in Step 5.
   - In Step 6 (`:77-85`), require that remaining non-noise differences match
     the user's intended edits before reporting done.
6. **`gaea2-shared/references/wrapper-contract.md`**:
   - In `## Save wrapper contract` (`:73-75`), identify the nested `validation`
     envelope and delegate entry inspection, blocked-code handling, and
     truncation reporting to `## Markdown validator gating`.
   - In `## No inline reconstruction` (`:86-87`), reference `Invoke-Gaea2Save.ps1`'s
     `$resolved` input path derivation instead of restating bare-name `Temp/`
     and `.md` defaults.
7. **Sibling follow-up Plans** (for any of the three Plans still present when
   this Plan executes):
   - Update `FixGaea2ModifyScalarQuotingGuidance.md` to account for the
     reserved `"nan"`, `"inf"`, and `"-inf"` tokens that `parse_scalar`
     (`save_terrain.py:30-32`) decodes as `float`.
   - Refresh shifted line-number locators in
     `PreserveFullGaea2ValidatorEnvelope.md`,
     `AlignGaea2SidecarPathDerivation.md`, and
     `FixGaea2ModifyScalarQuotingGuidance.md`.

Rationale: replacing the `.NET` static method call in the child dispatch string
eliminates the ConstrainedLanguage failure at its source in both wrappers with
minimal code, while consolidating all remaining skill-doc, contract, and Plan
corrections keeps the `gaea2-*` skill suite self-consistent and compliant with
progressive-disclosure and client-portability rules.

## Critical files

- `.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Save.ps1` (`Invoke-Gaea2PythonScript` `:60-106`, `$dispatch` `:86`)
- `.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Load.ps1` (`Invoke-Gaea2PythonScript` `:55-101`, `$dispatch` `:81`)
- `.agents/skills/gaea2-shared/references/wrapper-contract.md` (`## Save wrapper contract` `:58-77`, `## No inline reconstruction` `:79-93`)
- `.agents/skills/gaea2-diagnose/SKILL.md` (`## Purpose`, `## When to use`, `## Steps` steps 3–7, `### Common error patterns`)
- `.agents/skills/gaea2-load/SKILL.md` (`## Steps` steps 2 and 6, `## Rules`)
- `.agents/skills/gaea2-modify/SKILL.md` (`## Steps` step 4, `#### Rewire`, `### New node port-catalogue message`)
- `.agents/skills/gaea2-save/SKILL.md` (`## Steps` steps 1, 2, 5, and 6)
- `Documents/Plans/ChangeWorkflow/FixGaea2ModifyScalarQuotingGuidance.md`
- `Documents/Plans/ChangeWorkflow/PreserveFullGaea2ValidatorEnvelope.md`
- `Documents/Plans/ChangeWorkflow/AlignGaea2SidecarPathDerivation.md`

## In scope

- `.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Save.ps1` (`:86`) and
  `.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Load.ps1` (`:81`): replace
  `[Environment]::GetEnvironmentVariable` and `[string[]]::new` in `$dispatch`
  with ConstrainedLanguage-safe `Env:` provider lookups.
- `.agents/skills/gaea2-diagnose/SKILL.md`: reconcile `## Purpose`,
  `## When to use`, and Step 7; add plain-text Swarm log relevance confirmation;
  limit Step 6 direct edits to properties; scope `--enum NodeType.Property` to
  top-level node properties; remove Step 4 / table and `--blob` marker
  duplications.
- `.agents/skills/gaea2-load/SKILL.md`: document apostrophe escaping / `$env:`
  passing in Step 2; use client-portable explicit skill syntax in Step 6;
  narrow `## Rules` reload routing to `.passthrough.json` edits; consolidate
  Step 2's overwrite check.
- `.agents/skills/gaea2-modify/SKILL.md`: require unique node definitions for
  edited nodes regardless of baseline truncation and ask before editing
  unrelated duplicate nodes; verify source output ports in `#### Rewire`;
  remove the false "I added" claim when rewiring to an existing node missing a
  port catalogue.
- `.agents/skills/gaea2-save/SKILL.md`: route missing sidecars before resolving
  `original_file`; scope overwrite confirmation to `original_file`; reference
  `Invoke-Gaea2Save.ps1` default `$outputPath`; name Markdown and sidecar
  explicitly for Step 2 waiver identity checks; point Step 5 truncation at
  `wrapper-contract.md`; restore Step 6's diff verdict requirement.
- `.agents/skills/gaea2-shared/references/wrapper-contract.md`: delegate
  validator gating from `## Save wrapper contract` to
  `## Markdown validator gating`, and reference `$resolved` in
  `Invoke-Gaea2Save.ps1` from `## No inline reconstruction`.
- `Documents/Plans/ChangeWorkflow/{FixGaea2ModifyScalarQuotingGuidance.md,PreserveFullGaea2ValidatorEnvelope.md,AlignGaea2SidecarPathDerivation.md}`:
  account for reserved `"nan"`/`"inf"`/`"-inf"` float tokens in the scalar Plan
  and refresh stale line-number locators in whichever of these Plans still
  exist.

## Out of scope

- `.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Python.ps1`,
  `load_terrain.py`, `save_terrain.py`, `validate_markdown.py`,
  `decode_gaea_err.py`, and `inspect_samples.py`
- JSON envelope schema changes (`broken-engine-gaea2-python/v1`,
  `broken-engine-gaea2-load/v2`, `broken-engine-gaea2-save/v2`,
  `broken-engine-gaea2-markdown/v1`)
- Implementing the changes owned by the three sibling follow-up Plans
  themselves (this Plan only updates their prose/locators)

## Acceptance criteria

- Running `Invoke-Gaea2Save.ps1` on a missing `.md` path (and probing the child
  `$dispatch` snippet under `ConstrainedLanguage` mode) passes all arguments
  intact and returns exit `2` with `code: "markdown.missing"` (not
  `input.invalid`). `Invoke-Gaea2Load.ps1` uses the same ConstrainedLanguage-safe
  dispatch and passes arguments intact.
- `Validate-Skill.ps1` returns `VALID` on `gaea2-diagnose`, `gaea2-load`,
  `gaea2-modify`, and `gaea2-save`.
- `WorktreeCli plan validate --lint-only` validates any edited sibling Plan
  files with zero diagnostics.
- `Invoke-StaticChecks.ps1` passes with zero errors (including `line-length`
  and instruction-size checks).

## Notes

- Change Workflow tier: Tier 2 — scoped behavior (changes runtime PowerShell
  wrapper dispatch in `Invoke-Gaea2Save.ps1` and `Invoke-Gaea2Load.ps1` within
  one skill-script subsystem, plus skill/reference documentation and sibling
  Plan prose; no determinism/CRC, wire/protocol, serialization/data-layout,
  save/replay, threading, trust-boundary, build/bootstrap, or cross-subsystem
  integration exposure).
- If any of the three sibling follow-up Plans
  (`FixGaea2ModifyScalarQuotingGuidance.md`,
  `PreserveFullGaea2ValidatorEnvelope.md`, `AlignGaea2SidecarPathDerivation.md`)
  has already been completed and deleted before this Plan runs, skip the
  locator/prose update for that completed Plan.
- No C++, shader, build, or live `/agent-harness` exposure; verification is
  settled by PowerShell ConstrainedLanguage dispatch probes,
  `Validate-Skill.ps1`, `WorktreeCli plan validate`, and
  `Invoke-StaticChecks.ps1`.
