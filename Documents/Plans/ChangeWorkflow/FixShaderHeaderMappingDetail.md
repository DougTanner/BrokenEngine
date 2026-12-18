<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-18T22:29:19.213Z","dependsOn":[],"tier":1} -->
# Fix Shader-Tree Header Mapping Detail

## Context

In `.agents/skills/update-vcxproj/scripts/Resolve-VcxprojMembership.ps1`, the
`mapping.shader-tree-header-conditional` branch in `Resolve-PathMapping`
(lines 207-217) sets `detail` at line 215 (emitted as `mappingDetail` at
line 469) to:

```powershell
'C++ consumption decides ClInclude in both projects versus a client-only None item.'
```

Running `Resolve-VcxprojMembership.ps1` on
`Projects/BrokenEngineSandbox/Data/Shaders/ShaderLayouts.h` and
`Engine/Data/Shaders/ShaderLayoutsBase.h` reproduces that exact `mappingDetail`
string alongside `mapping: "conditional"`,
`mappingCode: "mapping.shader-tree-header-conditional"`, `projects: []`, and
`itemType: null`.

That wording contradicts both the governing authority and the rest of the
skill:

- `Projects/BrokenEngineSandbox/Platforms/VisualStudio2026/AGENTS.md`
  `## vcxproj File Inclusion Rules` (lines 148-154) specifies that shared
  engine dual-language layout headers under `Engine/Data/Shaders/` are
  `<ClInclude>` items in every consuming project, and that the game project's
  `Data/Shaders/ShaderLayouts.h` wrapper is a deliberate client-only
  `<ClInclude>` exception despite having no `BT_CLIENT` guard.
- The branch's own comment at line 206 (`scoped game affinity if C++ consumed,
  otherwise client`), `.agents/skills/update-vcxproj/references/worker.md`
  (lines 59-63), and
  `.agents/skills/update-vcxproj/scripts/Update-EngineVcxprojItem.ps1`
  (lines 516-531) already support `Client`, `Server`, or `Both` for
  C++-consumed `<ClInclude>` shader headers versus `None` for GLSL-only
  client-only `<None>` items.

Because `projects` is empty and `itemType` is `null`, the worker still consults
scoped authority, so the wrong wording has not forced invalid edits, but it
misstates the conditional question and risks misleading an `/update-vcxproj`
worker into adding a client-only C++-consumed shader header such as
`ShaderLayouts.h` to the server project.

Originating gap: pre-existing out-of-scope residual reported by
`/external-skill-creator` and `/adversarial-review` during `/update-vcxproj`
script verification.

## Design

Recommended design (author's recommendation; the claiming session may revise
it):

1. In `.agents/skills/update-vcxproj/scripts/Resolve-VcxprojMembership.ps1`
   (`Resolve-PathMapping`, line 215), update the
   `mapping.shader-tree-header-conditional` `detail` string so it no longer
   claims C++ consumption always maps to both projects — for example:

   ```powershell
   'C++ consumption decides ClInclude in consuming project(s) per scoped authority (client, server, or both) versus a client-only None item.'
   ```

   Keep the string within `$script:MaximumTextLength` so `Get-ReportedText`
   (lines 89-99) does not truncate it.
2. Leave `mapping`, `code`, `projects`, `itemType`, `filter`, JSON schema
   version, exit codes, and all other branches unchanged.

Exposure: single diagnostic string update in one Change Workflow PowerShell
script. No C++, GLSL, build target, determinism/CRC, serialization, replay,
wire, affinity, threading, allocation, or live-verification exposure; no script
caller parses `mappingDetail` (`Update-EngineVcxprojItem.ps1:516` switches only
on `mapping|mappingCode`).

## Critical files

- `.agents/skills/update-vcxproj/scripts/Resolve-VcxprojMembership.ps1` —
  `Resolve-PathMapping` `mapping.shader-tree-header-conditional` branch
  (lines 206-217)
- `Projects/BrokenEngineSandbox/Platforms/VisualStudio2026/AGENTS.md` —
  `## vcxproj File Inclusion Rules` (lines 148-154, governing authority,
  reference only)
- `.agents/skills/update-vcxproj/scripts/Update-EngineVcxprojItem.ps1` —
  `mapping.shader-tree-header-conditional` consumer (lines 516-531, reference
  only)

## In scope

- Updating the `detail` string in the `mapping.shader-tree-header-conditional`
  branch of `Resolve-PathMapping` in
  `.agents/skills/update-vcxproj/scripts/Resolve-VcxprojMembership.ps1`
  (line 215) to match the scoped-authority consuming-project rule.

## Out of scope

- Changing `mapping`, `code`, `projects`, `itemType`, `filter`, or control flow
  in `Resolve-VcxprojMembership.ps1`.
- Changing `Update-EngineVcxprojItem.ps1`, `Invoke-VcxprojPairCheck.ps1`,
  `.agents/skills/update-vcxproj/SKILL.md`,
  `.agents/skills/update-vcxproj/references/worker.md`, or any `.vcxproj`,
  `.vcxproj.filters`, or `AGENTS.md` file.

## Acceptance criteria

1. Running the resolver on both shader headers:

   ```powershell
   pwsh -NoProfile -NonInteractive -File .agents/skills/update-vcxproj/scripts/Resolve-VcxprojMembership.ps1 Projects/BrokenEngineSandbox/Data/Shaders/ShaderLayouts.h Engine/Data/Shaders/ShaderLayoutsBase.h
   ```

   exits `0` and returns `mapping: "conditional"`,
   `mappingCode: "mapping.shader-tree-header-conditional"`, `projects: []`,
   `itemType: null`, unchanged `filter` values, and an untruncated
   `mappingDetail` (length within `$script:MaximumTextLength`) stating that
   C++-consumed shader headers follow scoped consuming-project membership
   rather than unconditionally both projects.
2. Running skill validation:

   ```powershell
   pwsh -NoProfile -NonInteractive -File .agents/skills/external-skill-creator/scripts/Validate-Skill.ps1 -Path .agents/skills/update-vcxproj
   ```

   exits `0` with `VALID`.

## Notes

- Tier 1 (`.agents/references/risk-tiers.md`): local behavior-preserving
  diagnostic wording fix in one skill script aligning `mappingDetail` with the
  already-authoritative scoped rule, with no schema, control-flow, signature,
  or invariant change.
