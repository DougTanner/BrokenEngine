<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-25T00:08:42.422Z","dependsOn":[],"tier":1} -->
# Deduplicate and tighten water-foam AGENTS.md contracts

## Context

Review rounds of the visible-area water-foam change produced five Medium
separable documentation deferrals across four engine `AGENTS.md` files, with no
unmet runtime acceptance criteria:

Round 2 `/progressive-disclosure-review` (`PD001`, `PD002`, `PD003`):

- `PD001` — `Engine/Data/Shaders/Water/AGENTS.md:126-129` (`## Retained Foam`)
  names the C++ compute pipelines (`kPipelineWaterFoamA`, `kPipelineWaterFoamB`)
  and narrates indirect dispatch over the active target while the other
  dispatches zero work. That contract is already owned by
  `Engine/Source/Graphics/Managers/AGENTS.md:158-162`
  (`### CommandBufferManager`, backed by
  `CommandBufferRecordMain::RecordWaterFoam` in
  `Engine/Source/Graphics/Managers/CommandBufferRecordMain.cpp:520-539`) for
  pipeline recording and transitions, and by
  `Engine/Source/Graphics/Render/AGENTS.md:180-182` (`## Precision and History`,
  plus `CommandBufferRecordMain.cpp:529`) for active-vs-zero indirect dispatch
  counts.
- `PD002` — `Engine/Source/Graphics/Managers/AGENTS.md:312-316`
  (`### TextureManager`) restates that
  `TextureManager::WaterExtraAreaDetailTextureSize` scales with `gExtraArea`
  and anchors to `WaterFullDetail` so texel spacing stays monitor-independent.
  Parent `Engine/Source/Graphics/AGENTS.md:205-207` and `:248-256`
  (`## World and Camera Contracts`), alongside
  `Engine/Source/Graphics/Managers/TextureManager.cpp:59-65`, already own
  `gExtraArea` target scaling and `WaterFullDetail` monitor-independent
  anchoring for `WaterExtraAreaDetailTextureSize`.
- `PD003` — `Engine/Source/Graphics/Render/AGENTS.md:226-228`
  (`## Area Roles`) repeats the ownership parenthetical
  "`PopulateWaterFoam` in `WaterFoamUniforms.cpp` owns the latch, live texel
  spacing, and ping-pong dispatch publication", which the same file already
  states in `## Precision and History` (`:180-182`).

Round 6 coherence and adversarial review at reviewed revision
`edd4a3a934d0363b1fc798809b7576a6d2500c59` (`COH001`/`ADV001`, `ADV002`):

- `COH001` / `ADV001` — `Engine/Source/Graphics/AGENTS.md:207-211`
  (`## World and Camera Contracts`) states that at `gExtraArea == 1.0`, a
  settled shadow, lighting, or water-foam area spans the raw footprint along
  the limiting axis and values below `1.0` leave the view's edges outside the
  area. In `Engine/Source/Graphics/Render/WaterFoamUniforms.cpp:14-16,73-86`
  (`PopulateWaterFoam`, `kfWaterFoamLadderRatio`,
  `kfWaterFoamLadderShrinkHysteresis`, `TightestWaterFoamLadderRung`,
  `WaterFoamLadderFraming`, matching
  `Engine/Source/Graphics/Render/AGENTS.md:224-232` `## Area Roles`), water
  foam latches `fCoveredFraming` (`RenderFraming() * mfTexelCoverageRatio`)
  onto a static geometric framing ladder with shrink hysteresis and passes
  `gExtraArea.mfCurrent` with `fLatchedFraming` into
  `ComputeWorldSizedTexelArea` (`Engine/Source/Graphics/Render/Render.h:80`).
  Because `fLatchedFraming >= fCoveredFraming`, at `gExtraArea == 1.0` water
  foam spans the latched rung rather than the raw footprint, and values below
  `1.0` still cover the view's edges whenever
  `gExtraArea * fLatchedFraming >= fCoveredFraming`.
- `ADV002` — `Engine/Source/Graphics/Managers/AGENTS.md:316-320`
  (`### TextureManager`, line 319) states that the setting changes
  `### CommandBufferManager` lists replace the water-foam texture pair under
  the drained Graphics lifecycle. However, `### CommandBufferManager`
  (`Engine/Source/Graphics/Managers/AGENTS.md:154-157`) also lists changes to
  Graphics Water Foam (`gWaterFoamSystemEnabled`) and water quality
  (`gWaterLevel`), which `Graphics::Refresh`
  (`Engine/Source/Graphics/Graphics.cpp:706-707`) polls with
  `DestroyType::kCommandBuffers` only and no
  `DestroyFlags::kWaterFoamTextures`, leaving the pair intact. Only
  `gWaterFoamTextureMultiplier` (`Graphics.cpp:713`) and `gExtraArea`
  (`Graphics.cpp:738`) set `DestroyFlags::kWaterFoamTextures`
  (`Graphics.cpp:785`) to replace the pair alongside screen-dependent target
  recreations.

**Root cause.** Water-foam documentation updates restated facts owned by other
`AGENTS.md` files or sections instead of pointing to their single owner
(`PD001`–`PD003`, violating root `AGENTS.md` progressive disclosure), and
over-generalized two contract sentences by grouping water foam with sibling
shadow/lighting settled-area bounds (`COH001`/`ADV001`) and with
command-buffer-only setting changes (`ADV002`).

## Design

Recommended: tighten each of the four `AGENTS.md` passages to state only its
own layer's accurate facts and point concisely to the existing owners, removing
no non-duplicated accurate contracts:

1. `Engine/Data/Shaders/Water/AGENTS.md` (`## Retained Foam`, lines 126-129):
   replace the sentence naming `kPipelineWaterFoamA`/`kPipelineWaterFoamB` and
   narrating active-vs-zero indirect dispatch with a brief pointer to
   `Engine/Source/Graphics/Managers/AGENTS.md` (`### CommandBufferManager`,
   already linked as `../../../Source/Graphics/Managers/AGENTS.md`) and
   `Engine/Source/Graphics/Render/AGENTS.md` (`## Precision and History`,
   already linked as `../../../Source/Graphics/Render/AGENTS.md`). Preserve the
   rest of the bullet covering shader-side reprojection, reset behavior,
   exponential integration, zero active quads (`ClearWaterMain`), and fragment
   presentation ownership.
2. `Engine/Source/Graphics/Managers/AGENTS.md` (`### TextureManager`, lines
   312-324): keep `RenderTargetTextures::CreateWaterFoamTextures`,
   `TextureManager::WaterExtraAreaDetailTextureSize`, and the
   `gWaterFoamTextureMultiplier` sizing input, and replace the restated
   `gExtraArea` and `WaterFullDetail` monitor-independence clause with a
   pointer to `../AGENTS.md` (`## World and Camera Contracts`) (`PD002`). In
   the next sentence of the same paragraph (`ADV002`), narrow "the setting
   changes `### CommandBufferManager` lists" to the
   `DestroyFlags::kWaterFoamTextures` setting changes
   `### CommandBufferManager` lists so Graphics Water Foam and water quality
   command-buffer-only toggles are excluded. Preserve the rest of the paragraph
   covering fixed allocation on pan/zoom, screen-dependent target recreations,
   `gbWaterFoamReset`, and residency while inactive.
3. `Engine/Source/Graphics/Render/AGENTS.md` (`## Area Roles`, lines 226-228):
   remove the repeated `PopulateWaterFoam` ownership parenthetical (or replace
   it with a brief pointer to `## Precision and History`), keeping the
   `ComputeWorldSizedTexelArea`, `RenderFraming() * mfTexelCoverageRatio`,
   `gExtraArea`, `RetainedAreaBasis`, and `TemporalAreaLatch` area-role facts.
4. `Engine/Source/Graphics/AGENTS.md` (`## World and Camera Contracts`, lines
   205-211): keep the sentence stating that `gExtraArea` scales the shadow,
   object-shadow, lighting, and water-foam areas and their textures together so
   texel size does not depend on it, restrict the following `1.0` raw-footprint
   and `< 1.0` view-edge sentence to shadow and lighting, and note concisely
   that water foam scales its latched ladder framing per `Render/AGENTS.md`
   `## Area Roles` (naming no numeric ladder constants).

Rewrap only the edited paragraphs at about 80 columns per root `AGENTS.md`.

## Critical files

- `Engine/Data/Shaders/Water/AGENTS.md`
- `Engine/Source/Graphics/AGENTS.md`
- `Engine/Source/Graphics/Managers/AGENTS.md`
- `Engine/Source/Graphics/Render/AGENTS.md`

## In scope

- `Engine/Data/Shaders/Water/AGENTS.md`: the second bullet of
  `## Retained Foam` (`:126-129`).
- `Engine/Source/Graphics/AGENTS.md`: the `gExtraArea` settled-area wording in
  the texel-reference bullet of `## World and Camera Contracts` (`:205-211`).
- `Engine/Source/Graphics/Managers/AGENTS.md`: the water-foam paragraph under
  `### TextureManager` (`:312-324`).
- `Engine/Source/Graphics/Render/AGENTS.md`: the water-foam sentence under
  `## Area Roles` (`:224-232`).

## Out of scope

- Any edit to C++ source files, GLSL shaders, or other bullets, sections, and
  paragraphs of the four targeted `AGENTS.md` files.
- Rewriting or relocating non-water-foam documentation or changing any runtime,
  shader, or build behavior.

## Risks and invariants

Tier 1 — mechanical documentation update: edits four subsystem `AGENTS.md`
files to remove duplicated water-foam prose in favor of pointers to existing
owners and align two water-foam contract sentences with unchanged C++ behavior,
with no code, shader, build, determinism/CRC, serialization/`.pack`/`kiVersion`,
replay, wire, affinity, threading, allocation, or live-verification exposure.

- Preserve every non-duplicated accurate contract in the edited paragraphs and
  every existing Markdown link target (`#commandbuffermanager`,
  `#precision-and-history`, `../AGENTS.md`, `Render/AGENTS.md`).
- Confirm at execution time that the cited owner sections
  (`Engine/Source/Graphics/Managers/AGENTS.md` `### CommandBufferManager`,
  `Engine/Source/Graphics/AGENTS.md` `## World and Camera Contracts`, and
  `Engine/Source/Graphics/Render/AGENTS.md` `## Precision and History` and
  `## Area Roles`) and cited C++ sites (`WaterFoamUniforms.cpp`
  `PopulateWaterFoam` and `Graphics.cpp` `Graphics::Refresh`) still match the
  described behavior before editing, and do not copy numeric ladder constants
  into `AGENTS.md`.

## Acceptance criteria

- `Engine/Data/Shaders/Water/AGENTS.md` (`## Retained Foam`) no longer names
  `kPipelineWaterFoamA`/`kPipelineWaterFoamB` or restates active-vs-zero
  indirect dispatch counts, pointing instead to `CommandBufferManager` and
  `Render` `## Precision and History`.
- `Engine/Source/Graphics/Managers/AGENTS.md` (`### TextureManager`) retains
  `gWaterFoamTextureMultiplier`, replaces the restated `gExtraArea` /
  `WaterFullDetail` monitor-independence clause with a pointer to
  `../AGENTS.md`, and narrows texture-pair replacement to the
  `DestroyFlags::kWaterFoamTextures` setting changes listed in
  `### CommandBufferManager` (excluding command-buffer-only Graphics Water Foam
  and water quality changes).
- `Engine/Source/Graphics/Render/AGENTS.md` (`## Area Roles`) no longer repeats
  the `PopulateWaterFoam` ownership parenthetical already owned by
  `## Precision and History`.
- `Engine/Source/Graphics/AGENTS.md` (`## World and Camera Contracts`)
  restricts the `gExtraArea == 1.0` raw-footprint and `< 1.0` view-edge
  statement to shadow and lighting and notes that water foam scales its latched
  ladder framing per `Render/AGENTS.md` `## Area Roles`.
- Only the four targeted `AGENTS.md` files are modified; no build or
  `/agent-harness` run is required.
- `Invoke-StaticChecks.ps1` passes on the edited files, including link and
  prose line-length checks.

## Notes

- Originating gaps: accepted separable documentation deferrals from the
  visible-area water-foam change — Round 2 `/progressive-disclosure-review`
  (`PD001`, `PD002`, `PD003`) and Round 6 coherence and adversarial review at
  reviewed revision `edd4a3a934d0363b1fc798809b7576a6d2500c59`
  (`COH001`/`ADV001`, `ADV002`), all with no unmet acceptance criteria.
- Line numbers in the four `AGENTS.md` files and their referenced C++ files may
  shift before execution; the section headings (`## Retained Foam`,
  `### TextureManager`, `## Area Roles`, `### CommandBufferManager`,
  `## Precision and History`, `## World and Camera Contracts`) and named
  symbols are the anchors.
