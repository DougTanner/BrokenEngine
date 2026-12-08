<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-08T22:33:57.861Z","dependsOn":[],"tier":1} -->
# Split Oversized ModelViewerApplication.cpp

## Context

`Projects/ModelViewer/Source/ModelViewerApplication.cpp` measures 17,289
`bt-token-v1` (1,530 lines) via `.agents/scripts/Measure-Tokens.ps1`, well above
the 10,000 `bt-token-v1` C++ size threshold. It combines application lifecycle
and rendering (`ModelViewerApplication::ModelViewerApplication`, `SelectModel`,
`GenerateIslands`, `UpdateFlight`, `RenderModel`, `Render`, and engine hooks),
source metadata authoring and hardpoint picking (`FindExecutableCheckout`,
`GetAlignedPreviewBounds`, `ValidateModelAlignment`, `LoadModelMetadata`,
`UpdateModelOutline`, `SaveModelMetadata`, `ForEachRestPosition`,
`PreparePreview`, `PickHardpoint` at lines 143-395 and 485-657; ~5,471 tokens),
lighting preset and comparison helpers (`:71-80`, `:396-483`), and the 509-line
`ModelViewerApplication::RenderUi()` (`:953-1461`; ~5,953 tokens).

Splitting only `RenderUi()` leaves `ModelViewerApplication.cpp` around 11,336
`bt-token-v1` (still over 10,000), so two cohesive sibling translation units are
needed to bring every file comfortably below threshold.

## Design

Recommended approach (author's recommendation): extract two cohesive
`ModelViewerApplication` member-definition translation units under
`Projects/ModelViewer/Source/`, keeping `ModelViewerApplication.h` as the sole
class declaration and changing no runtime behavior or public interface:

1. Create `Projects/ModelViewer/Source/ModelViewerMetadata.cpp` containing the
   source metadata authoring, outline preview, rest-pose traversal, preview
   preparation, and hardpoint picking definitions currently at lines 143-395 and
   485-657 (`FindExecutableCheckout`,
   `ModelViewerApplication::GetAlignedPreviewBounds`,
   `ModelViewerApplication::ValidateModelAlignment`,
   `ModelViewerApplication::LoadModelMetadata`,
   `ModelViewerApplication::UpdateModelOutline`,
   `ModelViewerApplication::SaveModelMetadata`,
   `ModelViewerApplication::ForEachRestPosition`,
   `ModelViewerApplication::PreparePreview`, and
   `ModelViewerApplication::PickHardpoint`), plus any file-local helpers they
   exclusively call.
2. Create `Projects/ModelViewer/Source/ModelViewerUi.cpp` containing
   `ModelViewerApplication::RenderUi()` (lines 953-1461) and, if needed to avoid
   duplicating the lighting descriptor table or preset metadata between
   `RenderUi()` and the lighting preset methods, either move the lighting
   preset/comparison definitions (`LightingPreset`, `kLightingPresetPaths`,
   `GetLightingDefaults`, `UpdateDefaultComparison`, `ApplyLightingValues`,
   `SaveLightingPreset`, `SelectLightingPreset`, `ResetLightingPreset`, lines
   71-80 and 396-483) into `ModelViewerUi.cpp` or share the descriptor table in
   a small viewer-private header. Keeping the single ordered descriptor table
   intact preserves `Projects/ModelViewer/AGENTS.md` `## Application contracts`.
3. Retain application construction, catalog/flight/island management,
   `CreateGraphicsResources`, `RenderModel`, `Render`, and the engine entry
   hooks (`RenderFrameMain`, `CreateUiScreens`, `RenderUiScreens`,
   `DestroyUiScreens`, tweak extensions) in `ModelViewerApplication.cpp`.
4. Add the new `.cpp` files (and any viewer-private header) to
   `Projects/ModelViewer/Platforms/VisualStudio2026/ModelViewer.vcxproj` and
   `ModelViewer.vcxproj.filters` via `/update-vcxproj`.

Expected post-split sizes: `ModelViewerApplication.cpp` ~5,900 `bt-token-v1`,
`ModelViewerUi.cpp` ~6,000 `bt-token-v1`, `ModelViewerMetadata.cpp` ~5,500
`bt-token-v1`.

## Critical files

- `Projects/ModelViewer/Source/ModelViewerApplication.cpp`
- `Projects/ModelViewer/Source/ModelViewerApplication.h`
- `Projects/ModelViewer/Source/ModelViewerMetadata.cpp` (new)
- `Projects/ModelViewer/Source/ModelViewerUi.cpp` (new)
- `Projects/ModelViewer/Platforms/VisualStudio2026/ModelViewer.vcxproj`
- `Projects/ModelViewer/Platforms/VisualStudio2026/ModelViewer.vcxproj.filters`

## In scope

- Moving `ModelViewerApplication` metadata/picking and UI member definitions
  (and lighting descriptor/preset helpers if co-located with `RenderUi()`) out
  of `Projects/ModelViewer/Source/ModelViewerApplication.cpp` into new sibling
  `.cpp` files under `Projects/ModelViewer/Source/`.
- Updating `ModelViewer.vcxproj` and `ModelViewer.vcxproj.filters` for the added
  files.
- Updating `Projects/ModelViewer/AGENTS.md` only if any documented filename or
  ownership reference changes.

## Out of scope

- Any change to ModelViewer UI layout, lighting preset format
  (`LightingPreset::kiVersion`), `.model.json` sidecar format, picking math,
  flight physics, camera contracts, or rendering behavior.
- Changes to `Engine/`, `Common/`, `DataPacker/`, or `BrokenEngineSandbox`.

## Acceptance criteria

- `Projects/ModelViewer/Source/ModelViewerApplication.cpp` and every newly
  created `.cpp` file measure below 10,000 `bt-token-v1` via
  `.agents/scripts/Measure-Tokens.ps1`.
- `ModelViewer` builds cleanly in Debug and Release (`x64`) through `/compile`.
- `Invoke-VcxprojPairCheck.ps1` and `Invoke-StaticChecks.ps1` pass.
- No behavioral, UI, preset, or sidecar changes are introduced (verified by diff
  review).

## Notes

- Risk tier: Tier 1 — mechanical, local behavior-preserving translation-unit
  split within `Projects/ModelViewer/` with no public signature, serialization,
  CRC, or invariant changes (`.agents/references/risk-tiers.md`).
- Invariants to preserve: `LightingPreset` layout/version (`kiVersion = 5`,
  84-byte `static_assert`), single ordered lighting descriptor table, and
  explicit project/filter membership (`Projects/ModelViewer/AGENTS.md`).
